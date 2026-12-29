#pragma once
// Um companion e uma pasta de texto em F4SE\Plugins\FullAICompanions\companions\<id>\: companion.ini e profile.txt.
// Lido pelo plugin (quem e no jogo) e pelo programa (perfil). Sem o jogo aqui dentro: testado em teste.cpp.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include <Windows.h>

#include "comum/pecas.h"
#include "tranca.h"

struct Companion
{
	std::string id;         // nome da pasta
	std::string nome;       // como aparece nas mensagens
	std::string heardAs;    // heardAs=: how speech recognition tends to hear the name, each after a slash
	std::string arquivo;    // plugin que traz o personagem, por exemplo Fallout4.esm
	std::uint32_t ref{ 0 }; // numero da referencia dentro desse plugin
	std::string ele, ela;   // como chama o jogador; vazio = o perfil decide
	std::string presenteArquivo;       // de onde vem a lista do que ele da ao jogador de tempos em tempos...
	std::uint32_t presente{ 0 };       // ...e o numero dela; 0 = nao da nada
	bool fala{ true };                 // speech=no: um animal. Sem voz e sem legenda; responde so com gestos e ordens
	int fechaduras{ -1 }, terminais{ -1 };  // locks= e terminals=: -1 = o que o jogo permitir, 0 = nao sabe, 1 a 4 = ate que nivel
	std::vector<std::uint32_t> ficam;  // falas do jogo que anunciam algo de verdade: nunca trocadas

	static bool IdCerto(std::string_view a_id) { return util::IdCerto(a_id); }

	// Vazio = certo; senao, o motivo em ingles, para o registro de quem esta fazendo um companion.
	static std::string Le(const std::filesystem::path& a_pasta, Companion& a_c)
	{
		const auto ini = (a_pasta / "companion.ini").wstring();
		const auto le = [&](const wchar_t* k) {
			wchar_t b[1024]{};
			GetPrivateProfileStringW(L"Companion", k, L"", b, 1024, ini.c_str());
			std::string s;
			for (const wchar_t* p = b; *p; ++p) {
				s += *p < 0x80 ? static_cast<char>(*p) : '?';
			}
			return s;
		};
		std::error_code ec;
		for (const wchar_t c : a_pasta.filename().wstring()) {
			a_c.id += c < 0x80 ? static_cast<char>(c) : '?';
		}
		if (!IdCerto(a_c.id)) {
			return "folder name must use only a-z, 0-9, - and _";
		}
		if (!std::filesystem::exists(ini, ec)) {
			return "companion.ini is missing";
		}
		if (!std::filesystem::exists(a_pasta / "profile.txt", ec)) {
			return "profile.txt is missing";
		}
		a_c.nome = le(L"name");
		a_c.arquivo = le(L"plugin");
		for (std::istringstream f(le(L"heardAs")); std::getline(f, a_c.heardAs, '\0');) {
			std::erase(a_c.heardAs, '/');
			std::replace(a_c.heardAs.begin(), a_c.heardAs.end(), ',', '/');
			a_c.heardAs.insert(0, 1, '/');
		}
		a_c.ele = le(L"addressMale");
		a_c.ela = le(L"addressFemale");
		a_c.fala = le(L"speech") != "no";
		for (const auto& [chave, onde] : { std::pair{ L"locks", &a_c.fechaduras }, std::pair{ L"terminals", &a_c.terminais } }) {
			const auto n = tranca::Le(le(chave));
			if (!n) {
				return "locks and terminals take game, no, novice, advanced, expert or master";
			}
			*onde = *n;
		}
		const auto ficam = le(L"keepLines");
		for (const char* p = ficam.c_str(); *p;) {
			char* f = nullptr;
			if (const auto n = static_cast<std::uint32_t>(std::strtoul(p, &f, 16)); f != p && n) {
				a_c.ficam.push_back(n);
			}
			p = f != p ? f : p + 1;
		}
		const auto presente = le(L"gift");
		if (const auto b = presente.find('|'); b != presente.npos) {
			a_c.presenteArquivo = presente.substr(0, b);
			a_c.presente = static_cast<std::uint32_t>(std::strtoul(presente.c_str() + b + 1, nullptr, 16));
		}
		const auto r = le(L"reference");
		char* fim = nullptr;
		a_c.ref = static_cast<std::uint32_t>(std::strtoul(r.c_str(), &fim, 16));
		if (a_c.nome.empty() || a_c.arquivo.empty()) {
			return "name and plugin are required";
		}
		if (r.empty() || *fim || !a_c.ref) {
			return "reference must be a hexadecimal form ID, for example 01CA7D";
		}
		return {};
	}

	static std::vector<std::filesystem::path> Pastas(const std::filesystem::path& a_raiz)
	{
		std::vector<std::filesystem::path> r;
		std::error_code ec;
		for (const auto& d : std::filesystem::directory_iterator(a_raiz, ec)) {
			if (d.is_directory(ec)) {
				r.push_back(d.path());
			}
		}
		std::sort(r.begin(), r.end());
		return r;
	}
};
