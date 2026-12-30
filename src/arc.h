#pragma once
// The arc of a grenade and the name of an item as the model wrote it. Without the game: tested in test.cpp.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace arc
{
	// The same calculation the game does for enemies (CombatUtilities::FindAngleOfProjectile). a_tall: over a wall. Empty = too far.
	inline std::optional<float> AngleOf(float a_farAway, float a_goUp, float a_velocity, float a_weight, bool a_tall)
	{
		if (a_farAway < 1 || a_velocity <= 0 || a_weight <= 0) {
			return std::nullopt;
		}
		const float v2 = a_velocity * a_velocity, gx = a_farAway * a_weight, d = v2 * v2 - (a_goUp * 2 * v2 + gx * a_farAway) * a_weight;
		if (d <= 0) {
			return std::nullopt;
		}
		return std::atan((v2 + (a_tall ? 1.0F : -1.0F) * std::sqrt(d)) / gx);
	}
	inline float HeightOf(float a_farAway, float a_angleOf, float a_velocity, float a_weight)
	{
		const float c = std::cos(a_angleOf) * a_velocity;
		return a_farAway * std::tan(a_angleOf) - a_weight * a_farAway * a_farAway / (2 * c * c);
	}

	inline std::string Simple(std::string_view a_t)
	{
		std::string s;
		for (const char c : a_t) {
			const auto l = static_cast<unsigned char>(c);
			if (l >= 0x80 || (l >= '0' && l <= '9') || (l >= 'a' && l <= 'z')) {
				s += c;
			} else if (l >= 'A' && l <= 'Z') {
				s += static_cast<char>(l + 32);
			} else if (!s.empty() && s.back() != ' ') {
				s += ' ';
			}
		}
		while (!s.empty() && s.back() == ' ') {
			s.pop_back();
		}
		return s;
	}
	// Which one of the list they meant: equal; then one inside the other, in whole words ("Stimpaks", "one Stimpak"). -1 = none.
	inline int Which(const std::vector<std::string>& a_nameList, std::string_view a_saying)
	{
		const auto d = Simple(a_saying);
		if (d.empty()) {
			return -1;
		}
		const auto inside = [](const std::string& a_g, const std::string& a_p) {
			const auto i = a_g.find(a_p);
			return i != a_g.npos && (i == 0 || a_g[i - 1] == ' ') && (i + a_p.size() == a_g.size() || a_g[i + a_p.size()] == ' ' || a_g[i + a_p.size()] == 's');
		};
		int best = -1;
		std::size_t letters = 0;
		for (std::size_t i = 0; i < a_nameList.size(); ++i) {
			const auto n = Simple(a_nameList[i]);
			if (n == d) {
				return static_cast<int>(i);
			}
			if (!n.empty() && (inside(d, n) || (d.size() > 2 && inside(n, d))) && n.size() > letters) {
				best = static_cast<int>(i);
				letters = n.size();
			}
		}
		return best;
	}
	// "5 stimpak" -> 5, "stimpak"; "all stimpak" -> everything; without an amount, 0. Names may begin with a number too ("45 Round"): that is for whoever knows the names.
	inline std::pair<std::uint32_t, std::string> Amount(std::string_view a_saying)
	{
		const auto i = a_saying.find(' ');
		const auto first = a_saying.substr(0, i);
		if (i == a_saying.npos || first.size() > 5) {
			return { 0, std::string(a_saying) };
		}
		const auto restOf = std::string(a_saying.substr(i + 1));
		if (first == "all") {
			return { UINT32_MAX, restOf };
		}
		std::uint32_t n = 0;
		for (const char c : first) {
			if (c < '0' || c > '9') {
				return { 0, std::string(a_saying) };
			}
			n = n * 10 + static_cast<std::uint32_t>(c - '0');
		}
		return n ? std::pair{ n, restOf } : std::pair{ 0U, std::string(a_saying) };
	}
	// Whether what the player said has a word of this name, in the singular or in the plural.
	inline bool Mentions(std::string_view a_saying, std::string_view a_name)
	{
		const auto said = " " + Simple(a_saying) + " ";
		const auto name = Simple(a_name) + " ";
		for (std::size_t i = 0, e = 0; (e = name.find(' ', i)) != name.npos; i = e + 1) {
			auto w = name.substr(i, e - i);
			if (w.size() < 3 || w == "the" || w == "and" || w == "for" || w == "with" || w == "you" || w == "your") {
				continue;
			}
			if (w.size() > 3 && w.back() == 's') {
				w.pop_back();
			}
			if (said.find(" " + w + " ") != said.npos || said.find(" " + w + "s ") != said.npos) {
				return true;
			}
		}
		return false;
	}
	// "3 Stimpak, 1 Rad-X and 4 more". What the player spoke of comes first and is never left out.
	inline std::string Listing(std::vector<std::pair<std::uint32_t, std::string>> a_v, std::string_view a_saying, std::size_t a_limit)
	{
		const auto middle = std::stable_partition(a_v.begin(), a_v.end(), [&](const auto& x) { return Mentions(a_saying, x.second); });
		const auto n = std::min(a_v.size(), std::max(a_limit, std::min<std::size_t>(static_cast<std::size_t>(middle - a_v.begin()), 20)));
		std::string s;
		for (std::size_t i = 0; i < n; ++i) {
			s += (i ? ", " : "") + std::to_string(a_v[i].first) + " " + a_v[i].second;
		}
		return n < a_v.size() ? s + " and " + std::to_string(a_v.size() - n) + " more" : s;
	}
}
