#pragma once
// O nome das musicas do radio. O jogo nao guarda titulos: eles estao no nome do arquivo de som, dentro do plugin que traz a
// musica (o do jogo ou o de um mod). Sem nada do jogo aqui, para poder testar por fora.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace musica
{
	inline std::string Baixo(std::string_view a_t)
	{
		std::string s(a_t);
		std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(c < 0x80 ? std::tolower(c) : c); });
		return s;
	}

	// "MUS_Radio_Diamond_SkeeterDavis_TheEndOfTheWorld" -> "Skeeter Davis, The End Of The World".
	// "-" = nao e musica (bipes, estatica, efeitos). Vazio = musica sem nome.
	inline std::string Titulo(std::string_view a_arquivo)
	{
		auto t = a_arquivo.substr(a_arquivo.find_last_of("\\/") + 1);
		t = t.substr(0, t.find_last_of('.'));
		std::vector<std::string> p;
		for (std::size_t i = 0; i <= t.size();) {
			const auto f = (std::min)(t.find('_', i), t.size());
			if (f > i) {
				p.emplace_back(t.substr(i, f - i));
			}
			i = f + 1;
		}
		if (p.empty()) {
			return "-";
		}
		for (const auto* x : { "ui", "qst", "voc", "npc", "amb", "obj", "wpn", "drs", "fx", "itm", "xxx" }) {
			if (Baixo(p[0]) == x) {
				return "-";
			}
		}
		if (Baixo(p[0]) == "mus") {
			// Nomes de pasta do proprio jogo, que nao fazem parte do titulo.
			std::erase_if(p, [](const std::string& a) {
				const auto b = Baixo(a);
				for (const auto* x : { "mus", "radio", "diamond", "institute", "patriotic", "minutemen", "easycitydowns", "rabbit", "mono", "lp", "test" }) {
					if (b == x) {
						return true;
					}
				}
				return b.size() == 1 || b.starts_with("test0") || std::all_of(b.begin(), b.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
			});
			if (!p.empty() && Baixo(p[0]) == "jingle") {
				return "-";
			}
		}
		std::string s;
		for (const auto& a : p) {
			s += s.empty() ? "" : ", ";
			for (std::size_t i = 0; i < a.size(); ++i) {
				const auto e = [&](std::size_t k, auto f) { return k < a.size() && f(static_cast<unsigned char>(a[k])) != 0; };
				const auto maiuscula = [](unsigned char c) { return c < 0x80 && std::isupper(c); };
				const auto minuscula = [](unsigned char c) { return c < 0x80 && std::islower(c); };
				const auto numero = [](unsigned char c) { return c < 0x80 && std::isdigit(c); };
				if (i && e(i, maiuscula) && (e(i - 1, minuscula) || e(i - 1, numero) || (e(i - 1, maiuscula) && e(i + 1, minuscula)))) {
					s += ' ';
				}
				s += static_cast<unsigned char>(a[i]) < 0x20 ? ' ' : a[i];
			}
		}
		return s.substr(0, 90);
	}

	// (plugin de origem, numero do som nele) -> titulo, para todos os sons que este plugin traz ou muda.
	using Nomes = std::map<std::pair<std::string, std::uint32_t>, std::string>;
	inline void Le(const std::filesystem::path& a_plugin, Nomes& a_v)
	{
		std::ifstream f(a_plugin, std::ios::binary);
		const auto u32 = [](const char* p) { std::uint32_t v; std::memcpy(&v, p, 4); return v; };
		// Campos de um registro: 4 letras, 2 bytes de tamanho, dados.
		const auto campo = [](const std::string& a_b, std::string_view a_nome, auto a_faz) {
			for (std::size_t i = 0; i + 6 <= a_b.size();) {
				std::uint16_t n;
				std::memcpy(&n, a_b.data() + i + 4, 2);
				if (i + 6 + n > a_b.size()) {
					return;
				}
				if (a_b.compare(i, 4, a_nome) == 0 && !a_faz(std::string(a_b.data() + i + 6, strnlen(a_b.data() + i + 6, n)))) {
					return;
				}
				i += 6 + n;
			}
		};
		char c[24];
		if (!f.read(c, 24) || std::memcmp(c, "TES4", 4) != 0 || u32(c + 4) > (1U << 24)) {
			return;
		}
		std::string b(u32(c + 4), '\0');
		f.read(b.data(), static_cast<std::streamsize>(b.size()));
		std::vector<std::string> mestres;
		campo(b, "MAST", [&](std::string m) { mestres.push_back(Baixo(m)); return true; });
		mestres.push_back(Baixo(a_plugin.filename().string()));
		while (f.read(c, 24) && std::memcmp(c, "GRUP", 4) == 0 && u32(c + 4) >= 24) {
			const auto n = u32(c + 4) - 24;
			if (std::memcmp(c + 8, "SNDR", 4) != 0) {
				f.seekg(n, std::ios::cur);
				continue;
			}
			std::string g(n, '\0');
			if (n > (1U << 27) || !f.read(g.data(), n)) {
				return;
			}
			for (std::size_t i = 0; i + 24 <= g.size();) {
				const auto tam = u32(g.data() + i + 4), id = u32(g.data() + i + 12);
				if (tam > g.size() - i - 24) {
					return;
				}
				if (g.compare(i, 4, "SNDR") == 0 && !(u32(g.data() + i + 8) & 0x40000)) {
					campo(g.substr(i + 24, tam), "ANAM", [&](std::string a) {
						a_v[{ mestres[std::min<std::size_t>(id >> 24, mestres.size() - 1)], id & 0xFFFFFF }] = Titulo(a);
						return false;
					});
				}
				i += 24 + tam;
			}
			return;
		}
	}
}
