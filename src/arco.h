#pragma once
// O arco de uma granada e o nome de um item como o modelo o escreveu. Sem o jogo: testado em teste.cpp.
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace arco
{
	// O mesmo calculo que o jogo faz para os inimigos (CombatUtilities::FindAngleOfProjectile). a_alto: por cima de um muro. Vazio = longe demais.
	inline std::optional<float> Angulo(float a_longe, float a_sobe, float a_vel, float a_peso, bool a_alto)
	{
		if (a_longe < 1 || a_vel <= 0 || a_peso <= 0) {
			return std::nullopt;
		}
		const float v2 = a_vel * a_vel, gx = a_longe * a_peso, d = v2 * v2 - (a_sobe * 2 * v2 + gx * a_longe) * a_peso;
		if (d <= 0) {
			return std::nullopt;
		}
		return std::atan((v2 + (a_alto ? 1.0F : -1.0F) * std::sqrt(d)) / gx);
	}
	inline float Altura(float a_longe, float a_angulo, float a_vel, float a_peso)
	{
		const float c = std::cos(a_angulo) * a_vel;
		return a_longe * std::tan(a_angulo) - a_peso * a_longe * a_longe / (2 * c * c);
	}

	inline std::string Simples(std::string_view a_t)
	{
		std::string s;
		for (const char c : a_t) {
			const auto l = static_cast<unsigned char>(c);
			if (l >= 0x80 || (l >= '0' && l <= '9') || (l >= 'a' && l <= 'z')) {
				s += c;
			} else if (l >= 'A' && l <= 'Z') {
				s += static_cast<char>(l + 32);
			} else if (!s.empty() && s.back() != ' ') {
				s += ' ';
			}
		}
		while (!s.empty() && s.back() == ' ') {
			s.pop_back();
		}
		return s;
	}
	// Qual da lista ele quis dizer: igual; depois um dentro do outro, em palavras inteiras ("Stimpaks", "one Stimpak"). -1 = nenhum.
	inline int Qual(const std::vector<std::string>& a_nomes, std::string_view a_dito)
	{
		const auto d = Simples(a_dito);
		if (d.empty()) {
			return -1;
		}
		const auto dentro = [](const std::string& a_g, const std::string& a_p) {
			const auto i = a_g.find(a_p);
			return i != a_g.npos && (i == 0 || a_g[i - 1] == ' ') && (i + a_p.size() == a_g.size() || a_g[i + a_p.size()] == ' ' || a_g[i + a_p.size()] == 's');
		};
		int melhor = -1;
		std::size_t letras = 0;
		for (std::size_t i = 0; i < a_nomes.size(); ++i) {
			const auto n = Simples(a_nomes[i]);
			if (n == d) {
				return static_cast<int>(i);
			}
			if (!n.empty() && (dentro(d, n) || (d.size() > 2 && dentro(n, d))) && n.size() > letras) {
				melhor = static_cast<int>(i);
				letras = n.size();
			}
		}
		return melhor;
	}
}
