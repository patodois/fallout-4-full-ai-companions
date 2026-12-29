#pragma once
// The arc of a grenade and the name of an item as the model wrote it. Without the game: tested in test.cpp.
#include <algorithm>
#include <cmath>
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
}
