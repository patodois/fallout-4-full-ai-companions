#pragma once
// Uma fala do jogo pelo numero: o texto na lingua instalada e o som como o jogo o guarda. O jogo monta as duas coisas do mesmo jeito que
// para dizer a fala; nada e dito. So no fio principal. Enderecos: Fallout 4 1.10.163.
#include "comentario.h"
#include "receita.h"

namespace gravacoes
{
	struct Crua
	{
		std::string dito;
		std::vector<std::string> sons;  // um por voz da receita; vazio = o jogo nao tem
	};

	inline Crua Pega(std::uint32_t a_forma, const Receita::Linha& a_l, const Receita& a_r, RE::Actor* a_quem)
	{
		Crua r;
		const auto f = RE::TESForm::GetFormByID(a_forma);
		const auto info = f && f->Is(RE::ENUM_FORM_ID::kINFO) ? static_cast<RE::TESTopicInfo*>(f) : nullptr;
		const auto tema = info ? info->parentTopic : nullptr;
		if (!tema || !tema->ownerQuest) {
			return r;
		}
		alignas(comentario::Item) std::byte b[0x40]{};
		reinterpret_cast<void* (*)(void*, RE::TESQuest*, RE::TESTopic*, RE::TESTopicInfo*, RE::TESObjectREFR*)>(mundo::Rva(0xCA0820))(b, tema->ownerQuest, tema, info, a_quem);
		const auto& item = *reinterpret_cast<const comentario::Item*>(b);
		std::string som;
		int ordem = 0;
		for (const auto x : item.respostas) {
			++ordem;
			const std::string s(x && x->som.c_str() ? x->som.c_str() : "");
			// Sem caminho, quem fala ainda nao existe no jogo: vale a ordem das frases.
			if (x && (s.empty() ? ordem : Receita::Numero(s)) == a_l.numero) {
				som = s;
				r.dito = Receita::Texto(x->texto.c_str() ? x->texto.c_str() : "");
			}
		}
		for (const auto x : item.respostas) {
			if (x) {
				reinterpret_cast<void (*)(void*)>(mundo::Rva(0xCA1740))(x);
				RE::free(x);
			}
		}
		reinterpret_cast<void (*)(void*)>(mundo::Rva(0xCA16E0))(b);
		if (r.dito.empty()) {
			return r;
		}
		const auto vozes = a_r.vozes.empty() ? std::vector<std::string>{ {} } : a_r.vozes;
		for (const auto& v : vozes) {
			const auto p = som.empty() ? Receita::Caminho(a_r.arquivo, v, a_l) : Receita::NaVoz(som, v);
			r.sons.push_back(p.empty() ? std::string{} : comentario::Gravacao(p));
		}
		return r;
	}
}
