#pragma once
// Para onde o jogador esta olhando, entre as coisas que o modelo conhece: "aquele", "ali", "pega isso". So contas, sem o jogo: testado por fora.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace aponta
{
	struct P
	{
		float x{ 0 }, y{ 0 }, z{ 0 };
	};
	inline P Menos(const P& a, const P& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
	inline float Vezes(const P& a, const P& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	inline float Mede(const P& a) { return std::sqrt(Vezes(a, a)); }

	struct Raio
	{
		P de, rumo;         // rumo de tamanho 1
		float ate{ 0 };     // ate onde a vista vai
		bool bateu{ false };
		P Ponto() const { return { de.x + rumo.x * ate, de.y + rumo.y * ate, de.z + rumo.z * ate }; }
	};
	struct Coisa
	{
		P meio;
		float raio{ 0 };
	};

	constexpr float FOLGA = 0.06F;  // uns 3,5 graus alem da borda: ninguem mira no milimetro para falar de algo

	// A coisa em que o olhar passa, ou -1. O que esta atras do ponto onde a vista bate nao conta.
	inline int Qual(const Raio& a_r, const std::vector<Coisa>& a_c)
	{
		int melhor = -1;
		float menor = 0;
		for (std::size_t i = 0; i < a_c.size(); ++i) {
			const auto v = Menos(a_c[i].meio, a_r.de);
			const float longe = Vezes(v, a_r.rumo), r = std::clamp(a_c[i].raio, 5.0F, 150.0F);
			if (longe < 10 || longe - r > a_r.ate + 50) {
				continue;
			}
			const float fora = Mede(Menos(v, { a_r.rumo.x * longe, a_r.rumo.y * longe, a_r.rumo.z * longe }));
			if ((fora - r * 0.7F) / longe > FOLGA) {
				continue;
			}
			const float nota = fora / longe;  // o mais no centro da vista
			if (melhor < 0 || nota < menor) {
				melhor = static_cast<int>(i);
				menor = nota;
			}
		}
		return melhor;
	}

	// As mais perto do ponto olhado, fora a escolhida: { qual, a que distancia }.
	inline std::vector<std::pair<int, float>> Vizinhas(const P& a_p, const std::vector<Coisa>& a_c, int a_menos, std::size_t a_max, float a_longe)
	{
		std::vector<std::pair<int, float>> v;
		for (std::size_t i = 0; i < a_c.size(); ++i) {
			const float d = Mede(Menos(a_c[i].meio, a_p));
			if (static_cast<int>(i) != a_menos && d < a_longe) {
				v.emplace_back(static_cast<int>(i), d);
			}
		}
		std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
		v.resize(std::min(v.size(), a_max));
		return v;
	}

	// O que vai ao modelo. a_n = numero na lista (0 = nada numerado ali); a_em = nome do que esta la sem numero; a_antes = o que olhava ao comecar a falar.
	struct Dito
	{
		bool perto{ true };  // falso: o olhar vai longe, sem bater em nada
		bool nele{ false }, escondido{ false };
		int n{ 0 }, antes{ 0 };
		std::string em, ponto, rumo;
		std::vector<std::pair<int, float>> vizinhas;  // { numero, metros }
	};
	inline std::string Texto(const Dito& a_d)
	{
		std::string s = " The player is looking ";
		if (a_d.nele) {
			s += "at you";
		} else if (a_d.n) {
			s += "at " + std::to_string(a_d.n) + (a_d.em.empty() ? "" : " (" + a_d.em + ")");
		} else if (a_d.escondido) {
			s += "at someone you cannot see from where you are";
		} else if (!a_d.perto) {
			s += "far away, to the " + a_d.rumo;
		} else {
			s += a_d.em.empty() ? "at a spot with nothing from the list on it" : "at something that is not on the list: " + a_d.em;
		}
		s += a_d.ponto.empty() || a_d.nele || a_d.escondido || !a_d.perto ? "" : ", at" + a_d.ponto;
		if (a_d.perto && !a_d.nele && !a_d.escondido && !a_d.vizinhas.empty()) {
			s += "; closest to that spot:";
			for (std::size_t i = 0; i < a_d.vizinhas.size(); ++i) {
				char b[48];
				std::snprintf(b, sizeof(b), "%s %d (%.1f m)", i ? "," : "", a_d.vizinhas[i].first, static_cast<double>(a_d.vizinhas[i].second));
				s += b;
			}
		}
		s += ".";
		if (a_d.antes && a_d.antes != a_d.n) {
			s += " When they began to speak they were looking at " + std::to_string(a_d.antes) + ".";
		}
		return s + " Words like \"that one\", \"this\" or \"over there\" usually mean what they are looking at.";
	}
}
