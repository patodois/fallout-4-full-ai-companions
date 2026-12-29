#pragma once
// O que se diz de um ato que mexeu com a afinidade. Sem o jogo: testado em teste.cpp.
#include <cmath>
#include <string>
#include <string_view>

namespace gosto
{
	// Os pesos do jogo: 35 adora, 15 gosta, e os mesmos para baixo.
	inline int Grau(float a_peso) { return a_peso >= 25 ? 2 : a_peso > 0 ? 1 : a_peso <= -25 ? -2 : a_peso < 0 ? -1 : 0; }
	inline const char* Opiniao(int a_grau) { return a_grau >= 2 ? " You love that." : a_grau == 1 ? " You like that." : a_grau == -1 ? " You dislike that." : a_grau <= -2 ? " You hate that." : ""; }

	// As frases ja estao em occasions.txt, no nome da fala do jogo: "CA_Event_PickLock" e "CAT_Event_PickLock_Topic". a_k em minusculas.
	template <class F>
	std::string Frase(const std::string& a_k, F&& a_ocasiao)
	{
		if (auto f = a_ocasiao(a_k); !f.empty()) {
			return f;
		}
		constexpr std::string_view ANTES[]{ "ca__customevent_", "ca_event_" };
		for (const auto p : ANTES) {
			if (a_k.starts_with(p)) {
				const auto resto = a_k.substr(p.size());
				for (const auto& t : { "cat_event_" + resto + "_topic", "cat__event_" + resto + "_topic", "cat__customevent_" + resto + "_topic", "cat_" + resto }) {
					if (auto f = a_ocasiao(t); !f.empty()) {
						return f;
					}
				}
			}
		}
		// Os que so existem para um companion, em uma conversa ou missao: "CA_CustomEvent_CodsworthLikes".
		return a_k.starts_with("ca_customevent_") ? a_ocasiao("something said or done") : std::string{};
	}
}
