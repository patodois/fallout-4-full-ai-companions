#pragma once
// Por onde o jogador e o companion passaram ha pouco. So numeros, sem nada do jogo aqui: teste.cpp prova sozinho.
// A cada tantos segundos guarda x, y e z dos dois; na hora da fala vira uma linha, em metros a partir de onde o jogador esta agora.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

class Rastro
{
public:
	struct Ponto
	{
		float x{ 0 }, y{ 0 }, z{ 0 };
	};
	static constexpr std::size_t MAXIMO = 10;
	static constexpr float METRO = 70.0F;

	void Esquece() { tem = 0; }
	// Uma troca de lugar (porta, viagem rapida) apaga o rastro: os numeros de um mapa nao valem no outro.
	void Anota(const Ponto& a_j, const Ponto& a_c, std::uintptr_t a_lugar, float a_cada)
	{
		if (a_lugar != lugar || (tem && Mede(a_j, j[(prox + MAXIMO - 1) % MAXIMO]) > 25.0F * METRO * std::max(a_cada, 1.0F))) {
			tem = 0;
		}
		lugar = a_lugar;
		j[prox] = a_j;
		c[prox] = a_c;
		prox = (prox + 1) % MAXIMO;
		tem = std::min(tem + 1, MAXIMO);
	}

	std::string Texto(const Ponto& a_j, const Ponto& a_c, std::uintptr_t a_lugar, std::size_t a_quantas, float a_cada) const
	{
		const auto n = std::min(tem, std::min(a_quantas, MAXIMO));
		if (n < 2 || a_lugar != lugar || Mede(a_j, j[(prox + MAXIMO - 1) % MAXIMO]) > 25.0F * METRO * std::max(a_cada, 1.0F)) {
			return {};
		}
		std::string sj, sc;
		float andouJ = 0, andouC = 0;
		for (std::size_t i = 0; i < n; ++i) {
			const auto k = (prox + MAXIMO - n + i) % MAXIMO;
			sj += Par(j[k], a_j);
			sc += Par(c[k], a_j);
			andouJ = std::max(andouJ, Mede(j[k], a_j));
			andouC = std::max(andouC, Mede(c[k], a_c));
		}
		char b[200];
		if (andouJ < METRO && andouC < METRO) {
			std::snprintf(b, sizeof(b), " For the last %.0f seconds neither of you has moved.", static_cast<double>(static_cast<float>(n) * a_cada));
			return b;
		}
		std::snprintf(b, sizeof(b), " Recent movement: positions every %g seconds, oldest first, as (east, north, up) in meters from where the player is now.", static_cast<double>(a_cada));
		// E em palavras, pelo ultimo trecho: so com os numeros, o modelo errava o rumo (prova-rastro.py).
		const auto u = (prox + MAXIMO - std::min<std::size_t>(n, 2)) % MAXIMO;
		const float t = a_cada * static_cast<float>(std::min<std::size_t>(n, 2));
		return b + (" Player:" + sj) + ", now (0,0,0). You:" + sc + ", now" + Par(a_c, a_j) + ". So the player is " + Andar(j[u], a_j, t) + ", and you are " + Andar(c[u], a_c, t) + ".";
	}

	static const char* Rumo(float a_x, float a_y)
	{
		constexpr const char* R[]{ "north", "northeast", "east", "southeast", "south", "southwest", "west", "northwest" };
		return R[static_cast<std::size_t>(std::lround(std::atan2(a_x, a_y) / 0.785398F) + 8) % 8];
	}
	static std::string Andar(const Ponto& a, const Ponto& b, float a_t)
	{
		const float x = b.x - a.x, y = b.y - a.y, z = b.z - a.z, chao = std::hypot(x, y);
		const float v = std::hypot(chao, z) / METRO / std::max(a_t, 0.1F);
		if (v < 0.25F) {
			return "standing still";
		}
		const char* sobe = std::abs(z) < METRO || std::abs(z) < chao * 0.15F ? "" : z > 0 ? ", going up" : ", going down";
		if (chao < METRO * 0.5F) {
			return z > 0 ? "going straight up" : "going straight down";
		}
		return std::string(v < 2.2F ? "walking " : v < 5.8F ? "running " : "sprinting ") + Rumo(x, y) + sobe;
	}
	static std::string Par(const Ponto& a, const Ponto& o)
	{
		char b[64];
		const auto m = [](float v) { return static_cast<int>(std::lround(v / METRO)); };
		std::snprintf(b, sizeof(b), " (%d,%d,%d)", m(a.x - o.x), m(a.y - o.y), m(a.z - o.z));
		return b;
	}

private:
	static float Mede(const Ponto& a, const Ponto& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }
	std::array<Ponto, MAXIMO> j{}, c{};
	std::size_t prox{ 0 }, tem{ 0 };
	std::uintptr_t lugar{ 0 };
};
