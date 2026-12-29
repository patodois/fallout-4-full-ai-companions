#pragma once
// What is said of an act that touched the affinity. Without the game: tested in test.cpp.
#include <cmath>
#include <string>
#include <string_view>

namespace taste
{
	// The game's weights: 35 loves, 15 likes, and the same downwards.
	inline int Degree(float a_weight) { return a_weight >= 25 ? 2 : a_weight > 0 ? 1 : a_weight <= -25 ? -2 : a_weight < 0 ? -1 : 0; }
	inline const char* Opinion(int a_degree) { return a_degree >= 2 ? " You love that." : a_degree == 1 ? " You like that." : a_degree == -1 ? " You dislike that." : a_degree <= -2 ? " You hate that." : ""; }

	// The sentences are already in occasions.txt, under the name of the game's line: "CA_Event_PickLock" and "CAT_Event_PickLock_Topic". a_k in lowercase.
	template <class F>
	std::string Sentence(const std::string& a_k, F&& a_occasion)
	{
		if (auto f = a_occasion(a_k); !f.empty()) {
			return f;
		}
		constexpr std::string_view BEFORE[]{ "ca__customevent_", "ca_event_" };
		for (const auto p : BEFORE) {
			if (a_k.starts_with(p)) {
				const auto restOf = a_k.substr(p.size());
				for (const auto& t : { "cat_event_" + restOf + "_topic", "cat__event_" + restOf + "_topic", "cat__customevent_" + restOf + "_topic", "cat_" + restOf }) {
					if (auto f = a_occasion(t); !f.empty()) {
						return f;
					}
				}
			}
		}
		// Those that only exist for one companion, in a conversation or quest: "CA_CustomEvent_CodsworthLikes".
		return a_k.starts_with("ca_customevent_") ? a_occasion("something said or done") : std::string{};
	}
}
