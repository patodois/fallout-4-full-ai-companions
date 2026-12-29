#pragma once
// O que o AI Companion Framework nao sabe do Fallout 4, dito a ele pela ligacao (docs/PROTOCOL.md do Framework). Sem o jogo: testado por fora.
#include <Windows.h>

#include <string>

#include "comum/protocolo.h"
#include "palavras.h"

namespace jogo
{
	// Tudo o que o jogo aceita como <do:X>, na ordem em que o modelo le. As tres ultimas dependem do menu e do corpo.
	inline std::string Acoes(bool a_alcanca, bool a_armadura, bool a_colonia, bool a_entrega = false, bool a_aplica = false, bool a_granada = false, bool a_cozinha = false, bool a_fechadura = false, bool a_terminal = false)
	{
		return std::string("follow, wait, stay close, stay near, stay far (how far you walk from the player), attack {N}, stop fighting, take {N}, open {N} (also use or search), "
		                   "trade (shows what you carry), give (hands over what the [Situation] says is ready), join (travel together), leave (stop travelling together and go home)") +
		       (a_fechadura ? ", unlock {N} (pick its lock)" : "") +
		       (a_terminal ? ", hack {N} (break into a locked terminal)" : "") +
		       (a_entrega ? ", give {X} (hands the player one of the things the [Situation] says you carry; {X} is its name)" : "") +
		       (a_aplica ? ", apply {X} (uses one of the aid items you carry on the player, at once; {X} is its name)" : "") +
		       (a_granada ? ", throw {X} at {N} (one of the grenades you carry; {X} is its name)" : "") +
		       (a_cozinha ? ", cook {X} (one of the dishes the [Situation] says you can cook; you do it and bring it to the player)" : "") +
		       (a_alcanca ? ", catch up (you are stuck or were left behind: find another way round to the player)" : "") +
		       (a_armadura ? ", wear {N} (climb into an empty power armor), get out (climb out of your power armor)" : "") +
		       (a_colonia ? ", leave settlement (stop travelling together and go live in a settlement; the tag opens the player's list of settlements, so do not ask which one)" : "");
	}
	// O que um cachorro aprende a obedecer.
	inline std::string AcoesDeBicho(bool a_alcanca)
	{
		return std::string("follow (come along), wait (stay, sit), stay close, stay near, stay far, attack {N}, stop fighting, take {N} (fetch it), trade (lets the player reach what you carry), leave (go home)") +
		       (a_alcanca ? ", catch up (you were left behind: find a way round to the player)" : "");
	}
	constexpr const char* NOTAS_DAS_ACOES = "Stopping or holding a place is wait; moving on or coming along is follow; distance is how much room they want; ending your journey together is leave.";

	// O que nao muda ate o jogo fechar. As palavras de cada lingua foram contadas nos textos do proprio jogo (palavras.h).
	inline std::string DoMundo()
	{
		std::string s =
			"World.name=Fallout 4\n"
			"World.feelings=nice, mean, generous, selfish, peaceful, violent\n"
			"World.languageNote=If you say \"sir\" or \"mum\", use the word this language has for it.\n"
			"World.pictureNote=It shows plain colours without light, shadow, glass or fire, so do not judge how bright the place is by it. Land that is very far away is missing and looks like sky.\n"
			"World.memoryExample=The player is looking for a son named Shaun. || they took my son Shaun from the vault\n";
		const auto u8 = [](const wchar_t* a_t) {
			const int n = WideCharToMultiByte(CP_UTF8, 0, a_t, -1, nullptr, 0, nullptr, nullptr);
			std::string r(static_cast<std::size_t>(n > 0 ? n : 1), '\0');
			WideCharToMultiByte(CP_UTF8, 0, a_t, -1, r.data(), n, nullptr, nullptr);
			r.pop_back();
			return r;
		};
		for (const auto& c : lingua::COMUNS) {
			s += "Words." + u8(c.codigo) + "=" + u8(c.palavras) + "\n";
		}
		return s;
	}

	inline canal::Quadro Ola() { return { canal::kOla, canal::VERSAO, "Full AI Companions for Fallout 4", DoMundo() }; }
}
