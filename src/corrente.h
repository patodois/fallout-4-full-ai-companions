#pragma once
// Uma fala que comeca a tocar enquanto o resto ainda esta sendo feito. So contas, sem o jogo: testado em teste.cpp.
// O jogo abre um arquivo com o comeco da voz e silencio ate o fim; o resto entra na memoria do som, sempre a frente do que ja tocou.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>

namespace corrente
{
	// util::Pausas com o som chegando aos pedacos: o silencio longo encolhe, a voz passa como veio, o estalo do fim sai.
	class Pausas
	{
	public:
		Pausas(std::uint32_t a_taxa, float a_fica) :
			q(std::max<std::size_t>(1, a_taxa / 100)), fica(std::clamp(a_fica, 0.0F, 1.0F)) {}

		std::vector<std::int16_t> Mais(const std::vector<std::int16_t>& a_x, bool a_fim)
		{
			x.insert(x.end(), a_x.begin(), a_x.end());
			std::vector<std::int16_t> s;
			if (a_fim) {
				Estalo();
			}
			// O fim espera um pouco: so com o que vem depois se sabe se e estalo.
			const std::size_t ate = a_fim ? x.size() : x.size() > CAUDA * q ? x.size() - CAUDA * q : 0;
			for (; lido + q <= ate; lido += q) {
				const double f = Forca(lido, lido + q);
				forcas.insert(std::upper_bound(forcas.begin(), forcas.end(), f), f);
				if (f < Chao()) {
					++mudos;
					if (mudos <= COMECO) {  // isto fica sempre
						s.insert(s.end(), x.begin() + Em(lido), x.begin() + Em(lido + q));
					}
					continue;
				}
				Silencio(s, lido);
				s.insert(s.end(), x.begin() + Em(lido), x.begin() + Em(lido + q));
			}
			if (a_fim) {
				Silencio(s, lido);
				s.insert(s.end(), x.begin() + Em(lido), x.end());
				lido = x.size();
			}
			return s;
		}

	private:
		static constexpr std::size_t CURTA = 15, COMECO = 7, CAUDA = 14;  // em blocos de 10 ms
		std::size_t q;
		float fica;
		std::vector<std::int16_t> x;
		std::vector<double> forcas;  // em ordem
		std::size_t lido{ 0 }, mudos{ 0 };

		static std::ptrdiff_t Em(std::size_t a_i) { return static_cast<std::ptrdiff_t>(a_i); }
		double Forca(std::size_t a_de, std::size_t a_ate) const
		{
			double s = 0;
			for (std::size_t i = a_de; i < a_ate; ++i) {
				s += static_cast<double>(x[i]) * x[i];
			}
			return a_ate > a_de ? std::sqrt(s / static_cast<double>(a_ate - a_de)) : 0.0;
		}
		// 32 dB abaixo da voz. Antes de ouvir voz, vale o volume em que o programa entrega todas.
		double Chao() const { return (std::max)(7200.0, forcas[forcas.size() * 95 / 100]) * 0.025; }
		// O que ficou por dizer do silencio que terminou em a_ate, com emenda de 10 ms.
		void Silencio(std::vector<std::int16_t>& a_s, std::size_t a_ate)
		{
			if (mudos > COMECO) {
				const std::size_t todo = mudos * q, curta = CURTA * q;
				const auto deve = todo <= curta ? todo : curta + static_cast<std::size_t>(static_cast<float>(todo - curta) * fica);
				const auto resta = deve - COMECO * q;
				const auto de = a_ate - resta, corte = a_ate - (mudos - COMECO) * q;
				for (std::size_t k = 0; k < resta; ++k) {
					const float g = de == corte || k >= q ? 1.0F : static_cast<float>(k) / static_cast<float>(q);
					a_s.push_back(static_cast<std::int16_t>(static_cast<float>(x[corte + (std::min)(k, resta - 1)]) * (1 - g) + static_cast<float>(x[de + k]) * g));
				}
			}
			mudos = 0;
		}
		void Estalo()
		{
			const std::size_t cauda = q * 46 / 10;
			if (x.size() < lido + 3 * cauda) {
				return;
			}
			const std::size_t fim = x.size() - cauda, antes = fim - 2 * cauda;
			if (const double a = Forca(antes, fim); !forcas.empty() && a < Chao() && Forca(fim, x.size()) > 3 * a) {
				x.resize(fim);
			}
		}
	};

	// Uma frase: quem escuta o programa poe, o fio do som do jogo tira.
	struct Fala
	{
		std::mutex trava;                 // guarda tudo que nao e atomico
		std::uint32_t taxa{ 0 };
		std::vector<std::int16_t> som;    // o que ja chegou, pronto para tocar
		std::uint64_t desde{ 0 };         // quando chegou o primeiro pedaco
		std::size_t lido{ 0 };            // quanto de som ja esta na memoria do jogo
		std::size_t escrito{ 0 };         // onde entra o proximo
		std::size_t cabe{ 0 };            // quantas amostras tem o arquivo que o jogo abriu
		std::size_t faltou{ 0 };          // silencio que a demora pos no meio
		int vezes{ 0 };
		bool apagou{ false };
		std::atomic<bool> fim{ false };   // chegou tudo
		std::atomic<bool> viva{ false };  // o jogo esta tocando e a memoria e a que se espera
		std::atomic<bool> naoDa{ false }; // o jogo abriu de outro jeito: nada a completar
		std::atomic<std::uint32_t> cursor{ 0 }, id{ 0xFFFFFFFF };

		// No fio do som. a_m tem a_cabe amostras; a_tocou = a que esta saindo agora.
		void Enche(std::int16_t* a_m, std::size_t a_cabe, std::size_t a_tocou)
		{
			cursor = static_cast<std::uint32_t>(a_tocou);
			const std::size_t folga = taxa * 6 / 100, rampa = taxa / 200;
			auto resta = som.size() - lido;
			const bool atrasou = a_tocou + folga > escrito;
			if (!resta || escrito >= a_cabe) {
				if (escrito >= a_cabe) {
					lido = som.size();
				} else if (!fim && !apagou && atrasou && escrito > a_tocou + folga / 3 && escrito >= rampa) {  // vai faltar som: some de leve, sem estalo
					for (std::size_t k = 0; k < rampa; ++k) {
						auto& v = a_m[escrito - rampa + k];
						v = static_cast<std::int16_t>(v * static_cast<int>(rampa - k) / static_cast<int>(rampa));
					}
					apagou = true;
				}
				return;
			}
			if (atrasou) {
				if (!fim && resta < taxa * 4 / 10) {
					return;  // junta um pouco antes de voltar, para nao gaguejar
				}
				const auto novo = a_tocou + folga;
				faltou += novo - escrito;
				++vezes;
				escrito = novo;
				apagou = true;
			}
			if (escrito >= a_cabe) {
				lido = som.size();
				return;
			}
			resta = (std::min)(resta, a_cabe - escrito);
			std::memcpy(a_m + escrito, som.data() + lido, resta * sizeof(std::int16_t));
			if (apagou) {
				for (std::size_t k = 0; k < (std::min)(rampa, resta); ++k) {
					a_m[escrito + k] = static_cast<std::int16_t>(a_m[escrito + k] * static_cast<int>(k) / static_cast<int>(rampa));
				}
				apagou = false;
			}
			lido += resta;
			escrito += resta;
		}
		bool Acabou() const { return fim && lido == som.size() && cursor >= escrito; }
		float Segundos() const { return taxa ? static_cast<float>(som.size()) / static_cast<float>(taxa) : 0.0F; }
	};

	// O ritmo medido nas falas anteriores.
	struct Ritmo
	{
		float porLetra{ 0.06F };  // segundos de fala por letra
		float demora{ 1.0F };     // segundos para fazer um segundo de fala
		void Aprende(std::size_t a_letras, float a_segundos, float a_resto, float a_levou)
		{
			if (a_letras >= 10 && a_segundos > 0.5F) {
				porLetra += (std::clamp(a_segundos / static_cast<float>(a_letras), 0.02F, 0.2F) - porLetra) * 0.3F;
			}
			if (a_resto > 1.0F) {
				demora += (std::clamp(a_levou / a_resto, 0.1F, 4.0F) - demora) * 0.4F;
			}
		}
		float Total(std::size_t a_letras) const { return (std::max)(1.0F, static_cast<float>(a_letras) * porLetra); }
		// Quanto ter na mao para comecar e nao faltar no meio. a_tem = segundos ja prontos.
		bool Pode(std::size_t a_letras, float a_tem) const
		{
			const float resto = (std::max)(0.0F, Total(a_letras) - a_tem);
			return a_tem >= 0.6F + (std::max)(0.0F, demora * 1.1F - 1.0F) * resto;
		}
	};
	// O tamanho do arquivo que o jogo abre: sobra para a fala mais lenta que o programa manda.
	inline std::size_t Cabe(std::size_t a_letras, std::uint32_t a_taxa) { return (std::min)(a_letras / 5 + 6, std::size_t(41)) * a_taxa; }
}
