#pragma once
// Gestos e expressoes: cada raca tem o seu conjunto, lido de gestures/*.txt. O modelo so recebe o que aquele corpo tem.
// Tudo no fio principal, menos Lista().
#include "gestos.h"
#include "mundo.h"

#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>

class Corpo
{
public:
	static inline std::function<std::uint32_t(std::uint32_t, const std::string&)> forma;  // numero e plugin -> numero nesta ordem de mods

	static void Carrega(const std::filesystem::path& a_pasta)
	{
		std::error_code ec;
		std::vector<std::filesystem::path> v;
		for (const auto& e : std::filesystem::directory_iterator(a_pasta, ec)) {
			if (e.path().extension() == ".txt") {
				v.push_back(e.path());
			}
		}
		std::sort(v.begin(), v.end());
		for (const auto& p : v) {
			std::ifstream f(p);
			gestos::Le(f, todos);
		}
		logger::info("gestos: {} conjuntos de {} arquivos", todos.size(), v.size());
	}

	// O corpo de agora (muda com a bancada de robos e com a armadura de energia).
	static void Veste(const RE::Actor* a_a)
	{
		const gestos::Conjunto *c = nullptr, *r = nullptr;
		bool temRosto = false;
		if (const auto raca = a_a ? a_a->race : nullptr) {
			const auto caminho = gestos::Limpo(raca->skeletonModel[0].model.c_str() ? raca->skeletonModel[0].model.c_str() : "");
			for (const auto& x : todos) {
				if (x.nome == "faces") {
					r = &x;
				} else if (std::any_of(x.racas.begin(), x.racas.end(), [&](const gestos::Peca& p) { return forma(p.numero, p.arquivo) == raca->GetFormID(); })) {
					c = &x;
					break;
				} else if (!c && !x.corpo.empty() && caminho.find(x.corpo) != caminho.npos) {
					c = &x;
				}
			}
			temRosto = (raca->data.flags & 2) != 0 && caminho.find("actors\\character\\") != caminho.npos;  // FaceGen Head
			for (const auto& x : todos) {
				r = x.nome == "faces" ? &x : r;
			}
		}
		const auto junta = [](const gestos::Conjunto* a_c) {
			std::string s;
			for (const auto& g : a_c ? a_c->gestos : std::vector<gestos::Gesto>{}) {
				if (std::all_of(g.pecas.begin(), g.pecas.end(), [](const gestos::Peca& p) { return forma(p.numero, p.arquivo) != 0; })) {
					s += (s.empty() ? "" : ", ") + g.nome;
				}
			}
			return s;
		};
		// O nome do tipo de voz que o jogo usa agora nele: quem troca de corpo troca de voz.
		std::string v;
		if (const auto t = a_a ? reinterpret_cast<const RE::BGSVoiceType* (*)(const RE::TESObjectREFR*)>(mundo::Rva(0x3EE420))(a_a) : nullptr) {
			for (const char l : std::string_view(t->formEditorID.c_str() ? t->formEditorID.c_str() : "")) {
				v += static_cast<char>(l >= 'A' && l <= 'Z' ? l + 32 : l);
			}
		}
		std::scoped_lock l(trava);
		if (v != voz) {
			voz = v;
			logger::info("voz do jogo: {}", voz);
		}
		const auto antes = corpo;
		corpo = c;
		rostos = temRosto ? r : nullptr;
		lista = "\nBody.emotes=" + junta(corpo) + "\nBody.faces=" + junta(rostos);
		if (corpo != antes) {
			logger::info("gestos: corpo '{}'{}", corpo ? corpo->nome : "nenhum", rostos ? " com rosto" : "");
		}
	}

	static std::string Lista()
	{
		std::scoped_lock l(trava);
		return lista;
	}
	static std::string Voz()
	{
		std::scoped_lock l(trava);
		return "\nVoice.body=" + voz;
	}

	static const gestos::Gesto* Acha(const std::string& a_nome) { return Acha(corpo, a_nome); }

	static bool Faz(RE::Actor* a_a, const gestos::Peca& a_p)
	{
		const auto i = mundo::Forma<RE::TESIdleForm>(forma(a_p.numero, a_p.arquivo));
		// SetupSpecialIdle com a acao 0x35, como o PlayIdle dos scripts. Sem as condicoes do idle: elas sao da escolha automatica do jogo.
		return i && a_a->currentProcess && reinterpret_cast<bool (*)(void*, RE::Actor*, int, RE::TESIdleForm*, bool, RE::TESObjectREFR*)>(mundo::Rva(0xE35510))(a_a->currentProcess, a_a, 0x35, i, false, nullptr);
	}

	// Vazio = o rosto de sempre.
	static bool Rosto(RE::Actor* a_a, const std::string& a_nome)
	{
		const auto g = a_nome.empty() ? nullptr : Acha(rostos, a_nome);
		const auto k = g ? mundo::Forma<RE::BGSKeyword>(forma(g->pecas[0].numero, g->pecas[0].arquivo)) : nullptr;
		if (!a_nome.empty() && !k) {
			return false;
		}
		reinterpret_cast<void (*)(RE::Actor*, RE::BGSKeyword*)>(mundo::Rva(0xDB93B0))(a_a, k);
		return true;
	}

private:
	static const gestos::Gesto* Acha(const gestos::Conjunto* a_c, const std::string& a_nome)
	{
		for (const auto& g : a_c ? a_c->gestos : vazio) {
			if (g.nome == a_nome) {
				return &g;
			}
		}
		return nullptr;
	}
	static inline const std::vector<gestos::Gesto> vazio;
	static inline std::vector<gestos::Conjunto> todos;  // so muda ao carregar o jogo
	static inline const gestos::Conjunto *corpo{ nullptr }, *rostos{ nullptr };
	static inline std::mutex trava;
	static inline std::string lista;
	static inline std::string voz;
};
