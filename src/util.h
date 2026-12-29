#pragma once
// Pecas sem o jogo: volume e pausas da voz, o que cada um ouviu, tecla do MCM. Testadas por fora em teste.cpp.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "comum/pecas.h"

namespace util
{
	inline void Volume(Wav& a_w, float a_v)
	{
		for (auto& s : a_w.amostras) {
			s = static_cast<std::int16_t>(std::clamp(static_cast<float>(s) * a_v, -32768.0F, 32767.0F));
		}
	}

	// Pausas: o modelo de voz para o dobro do tempo que o ator para. So o silencio encolhe; a voz passa como veio.
	// a_p = quanto fica do que passa de 0,15 s (1 = tudo). Tambem tira o estalo que o modelo as vezes deixa nos ultimos 46 ms.
	inline void Pausas(Wav& a_w, float a_p)
	{
		auto& x = a_w.amostras;
		const std::size_t q = a_w.taxa / 100;  // blocos de 10 ms
		if (!q || x.size() < q * 30) {
			return;
		}
		const auto forca = [&](std::size_t de, std::size_t ate) {
			double s = 0;
			for (std::size_t i = de; i < ate; ++i) {
				s += static_cast<double>(x[i]) * x[i];
			}
			return std::sqrt(s / static_cast<double>(ate - de));
		};
		std::vector<double> f;
		for (std::size_t i = 0; i + q <= x.size(); i += q) {
			f.push_back(forca(i, i + q));
		}
		auto o = f;
		std::sort(o.begin(), o.end());
		const double chao = o[o.size() * 95 / 100] * 0.025;  // 32 dB abaixo da voz
		const std::size_t cauda = a_w.taxa * 46 / 1000, fim = x.size() - cauda, antes = fim - 2 * cauda;
		if (const double a = forca(antes, fim); a < chao && forca(fim, x.size()) > 3 * a) {
			x.resize(fim);
			f.resize(x.size() / q);
		}
		if (a_p >= 1) {
			return;
		}
		const std::size_t curta = 15 * q;
		std::vector<std::int16_t> s;
		s.reserve(x.size());
		std::size_t feito = 0;
		for (std::size_t i = 0; i < f.size();) {
			std::size_t j = i;
			while (j < f.size() && f[j] < chao) {
				++j;
			}
			const std::size_t n = (j - i) * q;
			if (n > curta) {
				const auto fica = curta + static_cast<std::size_t>(static_cast<float>(n - curta) * (std::max)(a_p, 0.0F));
				// Corta no meio do silencio e emenda em 10 ms.
				const std::size_t a = i * q + fica / 2, b = a + (n - fica);
				if (b > a) {
					s.insert(s.end(), x.begin() + static_cast<std::ptrdiff_t>(feito), x.begin() + static_cast<std::ptrdiff_t>(a));
					for (std::size_t k = 0; k < q; ++k) {
						const float g = static_cast<float>(k) / static_cast<float>(q);
						s.push_back(static_cast<std::int16_t>(static_cast<float>(x[a + k]) * (1 - g) + static_cast<float>(x[b + k]) * g));
					}
					feito = b + q;
				}
			}
			i = (std::max)(j, i + 1);
		}
		s.insert(s.end(), x.begin() + static_cast<std::ptrdiff_t>(feito), x.end());
		x = std::move(s);
	}

	// ------------------------------------------------------------ memoria no save: "partida\ncodsworth=12\n"
	inline bool LeSave(const std::string& a_t, std::string& a_partida, std::map<std::string, std::uint32_t>& a_lembra)
	{
		std::istringstream f(a_t);
		if (!std::getline(f, a_partida) || !NomeCerto(a_partida)) {
			return false;
		}
		for (std::string l; std::getline(f, l);) {
			const auto i = l.find('=');
			if (i == std::string::npos || !NomeCerto(std::string_view(l).substr(0, i))) {
				return false;
			}
			a_lembra[l.substr(0, i)] = static_cast<std::uint32_t>(std::strtoul(l.c_str() + i + 1, nullptr, 10));
		}
		return true;
	}

	// As falas do jogo que um companion ouviu desde a ultima conversa. Vao junto com a proxima linha do jogador e so saem
	// daqui quando o programa confirma que guardou. O save leva tudo, entao cada save tem as suas.
	// Como o proprio jogo guarda: mes de 1 a 12 e ano sem os 2000.
	inline std::string Data(float a_ano, float a_mes, float a_dia)
	{
		constexpr const char* meses[]{ "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
		return std::string(meses[(static_cast<int>(a_mes) % 12 + 11) % 12]) + " " + std::to_string(static_cast<int>(a_dia)) + ", " + std::to_string(2000 + static_cast<int>(a_ano));
	}
	// A hora cheia: ninguem anda por ai dizendo os minutos.
	inline std::string Hora(float a_h)
	{
		const int h = std::max(0, static_cast<int>(a_h)) % 24;
		return std::to_string(h % 12 ? h % 12 : 12) + (h < 12 ? " AM" : " PM");
	}

	struct Ouvido
	{
		std::vector<std::string> novas, enviadas;
		std::string quando;  // o que a ultima linha entre parenteses disse

		static void Apara(std::vector<std::string>& a_v, std::size_t a_linhas = 60, std::size_t a_letras = 6000)
		{
			std::size_t n = 0, i = a_v.size();
			while (i > 0 && a_v.size() - i < a_linhas && n + a_v[i - 1].size() <= a_letras) {
				n += a_v[--i].size() + 1;
			}
			a_v.erase(a_v.begin(), a_v.begin() + static_cast<std::ptrdiff_t>(i));
		}
		// Quando e onde so entram ao mudar.
		bool Poe(const std::string& a_nome, std::string a_texto, const std::string& a_quando)
		{
			for (auto& c : a_texto) {
				c = static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
			}
			auto l = a_nome + ": " + a_texto.substr(0, 400);
			if (std::find(novas.end() - static_cast<std::ptrdiff_t>(std::min<std::size_t>(novas.size(), 20)), novas.end(), l) != novas.end()) {
				return false;  // o mesmo figurante repetindo a mesma frase
			}
			if (novas.empty() || quando != a_quando) {
				novas.push_back("(" + a_quando + ")");
				quando = a_quando;
			}
			novas.push_back(std::move(l));
			Apara(novas);
			return true;
		}
		// Algo que aconteceu, e nao uma fala. Uma vez por conversa ja basta.
		bool Anota(const std::string& a_t, const std::string& a_quando)
		{
			const auto ja = [&](const std::string& l) { return l.find(a_t) != l.npos; };
			if (std::any_of(novas.begin(), novas.end(), ja)) {
				return false;
			}
			novas.push_back("(" + a_quando + ". " + a_t + ")");
			quando.clear();  // a proxima fala diz de novo onde estavam
			Apara(novas);
			return true;
		}
		// Sem dar por enviado: para um comentario, que nao vira troca na memoria.
		std::vector<std::string> Olha() const
		{
			auto v = enviadas;
			v.insert(v.end(), novas.begin(), novas.end());
			Apara(v, 20, 2000);
			return v;
		}
		const std::vector<std::string>& Envia()
		{
			enviadas.insert(enviadas.end(), novas.begin(), novas.end());
			novas.clear();
			Apara(enviadas);
			return enviadas;
		}
	};

	inline std::string EscreveOuvido(const std::map<std::string, Ouvido>& a_o)
	{
		std::string s;
		for (const auto& [quem, o] : a_o) {
			s += "\x02" + quem + "\n";
			for (const auto* v : { &o.enviadas, &o.novas }) {
				for (const auto& l : *v) {
					s += l + "\n";
				}
			}
		}
		return s;
	}

	inline std::map<std::string, Ouvido> LeOuvido(const std::string& a_t)
	{
		std::map<std::string, Ouvido> r;
		std::istringstream f(a_t);
		Ouvido* o = nullptr;
		for (std::string l; std::getline(f, l);) {
			if (l.starts_with('\x02')) {
				o = NomeCerto(std::string_view(l).substr(1)) ? &r[l.substr(1)] : nullptr;
			} else if (o && !l.empty()) {
				o->novas.push_back(l.substr(0, 500));
			}
		}
		for (auto& [quem, v] : r) {
			Ouvido::Apara(v.novas);
		}
		return r;
	}

	// Nome da pasta da partida: o do personagem, para a pessoa se achar, e um numero ao acaso.
	inline std::string NomeDaPartida(std::string_view a_jogador, std::uint32_t a_n)
	{
		std::string s;
		for (const char c : a_jogador.substr(0, 40)) {
			const char d = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
			if ((d >= 'a' && d <= 'z') || (d >= '0' && d <= '9')) {
				s += d;
			}
		}
		char b[12];
		std::snprintf(b, sizeof(b), "%08x", a_n);
		return (s.empty() ? "player" : s) + "-" + b;
	}

	// Tecla escolhida no MCM (MCM\Settings\Keybinds.json). nullopt = o jogador nao escolheu nenhuma.
	inline std::optional<int> Tecla(const std::string& a_json, const std::string& a_mod, const std::string& a_id)
	{
		static const std::regex objeto(R"(\{[^{}]*\})");
		static const std::regex codigo(R"re("keycode"\s*:\s*(\d{1,4}))re");
		const std::regex mod("\"modName\"\\s*:\\s*\"" + a_mod + "\"");
		const std::regex id("\"id\"\\s*:\\s*\"" + a_id + "\"");
		for (std::sregex_iterator i(a_json.begin(), a_json.end(), objeto), fim; i != fim; ++i) {
			const auto o = i->str();
			std::smatch m;
			if (std::regex_search(o, mod) && std::regex_search(o, id) && std::regex_search(o, m, codigo)) {
				const int k = std::stoi(m[1]);
				if (k > 0 && k < 256) {
					return k;
				}
				constexpr int mouse[]{ 0x01, 0x02, 0x04, 0x05, 0x06 };  // o MCM usa 256+ para os botoes do mouse
				if (k >= 256 && k < 261) {
					return mouse[k - 256];
				}
			}
		}
		return std::nullopt;
	}

	// So o formato comum aceita temperatura; os modelos da OpenAI e da Anthropic a recusam.
	inline bool AceitaTemperatura(int a_servico, std::string a_endereco)
	{
		if (a_servico != 4) {
			return a_servico < 6;
		}
		a_endereco.resize(std::min(a_endereco.size(), a_endereco.find_first_of("?#")));
		while (a_endereco.ends_with('/')) {
			a_endereco.pop_back();
		}
		return !a_endereco.ends_with("/responses") && !a_endereco.ends_with("/messages") && !a_endereco.starts_with("https://api.openai.com/");
	}
}
