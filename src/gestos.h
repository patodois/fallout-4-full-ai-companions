#pragma once
// Le os conjuntos de gestos (gestures/*.txt). So texto: nada do jogo aqui, para poder ser testado fora dele.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <istream>
#include <string>
#include <vector>

namespace gestos
{
	struct Peca  // um idle do jogo, e quanto esperar antes do seguinte
	{
		std::uint32_t numero{ 0 };
		std::string arquivo;
		float espera{ 0.0F };
	};
	struct Gesto
	{
		std::string nome;
		std::vector<Peca> pecas;
	};
	struct Conjunto
	{
		std::string nome, corpo;   // corpo = pedaco do caminho do esqueleto, em minusculas
		std::vector<Peca> racas;
		std::vector<Gesto> gestos;
	};

	inline std::string Limpo(std::string a_s)
	{
		const auto a = a_s.find_first_not_of(" \t\r"), b = a_s.find_last_not_of(" \t\r");
		a_s = a == a_s.npos ? "" : a_s.substr(a, b - a + 1);
		std::transform(a_s.begin(), a_s.end(), a_s.begin(), [](char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
		return a_s;
	}
	inline bool NomeCerto(const std::string& a_n)
	{
		return !a_n.empty() && a_n.size() <= 24 && std::all_of(a_n.begin(), a_n.end(), [](char c) { return (c >= 'a' && c <= 'z') || c == ' '; });
	}

	// "1428E3@Fallout4.esm:4 0CAC77@Fallout4.esm". Nomes de plugin podem ter espacos: o numero e que marca o comeco de cada um.
	inline std::vector<Peca> Pecas(const std::string& a_t)
	{
		std::vector<Peca> r;
		std::size_t i = 0;
		while (i < a_t.size()) {
			const auto arroba = a_t.find('@', i);
			if (arroba == a_t.npos) {
				break;
			}
			const auto proximo = a_t.find('@', arroba + 1);
			auto fim = proximo == a_t.npos ? a_t.size() : a_t.rfind(' ', proximo);
			fim = fim == a_t.npos || fim < arroba ? a_t.size() : fim;
			Peca p;
			p.numero = static_cast<std::uint32_t>(std::strtoul(Limpo(a_t.substr(i, arroba - i)).c_str(), nullptr, 16));
			p.arquivo = Limpo(a_t.substr(arroba + 1, fim - arroba - 1));
			if (const auto d = p.arquivo.rfind(':'); d != p.arquivo.npos) {
				p.espera = std::clamp(static_cast<float>(std::atof(p.arquivo.c_str() + d + 1)), 0.0F, 15.0F);
				p.arquivo.resize(d);
			}
			if (p.numero && !p.arquivo.empty()) {
				r.push_back(p);
			}
			i = fim + (fim < a_t.size());
		}
		return r;
	}

	inline void Le(std::istream& a_f, std::vector<Conjunto>& a_todos)
	{
		std::string l;
		Conjunto* c = nullptr;
		while (std::getline(a_f, l)) {
			l = Limpo(l);
			if (l.empty() || l[0] == ';') {
				continue;
			}
			if (l[0] == '[') {
				const auto n = l.substr(1, l.find(']') - 1);
				// O mesmo nome em outro arquivo acrescenta ao conjunto.
				const auto i = std::find_if(a_todos.begin(), a_todos.end(), [&](const Conjunto& x) { return x.nome == n; });
				c = i != a_todos.end() ? &*i : &a_todos.emplace_back();
				c->nome = n;
				continue;
			}
			const auto igual = l.find('=');
			if (!c || igual == l.npos) {
				continue;
			}
			const auto k = Limpo(l.substr(0, igual)), v = Limpo(l.substr(igual + 1));
			if (k == "race") {
				const auto p = Pecas(v);
				c->racas.insert(c->racas.end(), p.begin(), p.end());
			} else if (k == "body") {
				c->corpo = v;
			} else if (auto p = Pecas(v); NomeCerto(k) && !p.empty()) {
				const auto g = std::find_if(c->gestos.begin(), c->gestos.end(), [&](const Gesto& x) { return x.nome == k; });
				if (g != c->gestos.end()) {
					g->pecas = std::move(p);
				} else if (c->gestos.size() < 60) {
					c->gestos.push_back({ k, std::move(p) });
				}
			}
		}
	}
}
