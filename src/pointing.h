#pragma once
// Where the player is looking, among the things the model knows: "that one", "over there", "take this". Only sums, without the game: tested outside it.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace pointTo
{
	struct P
	{
		float x{ 0 }, y{ 0 }, z{ 0 };
	};
	inline P Minus(const P& a, const P& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
	inline float Times(const P& a, const P& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	inline float Measure(const P& a) { return std::sqrt(Times(a, a)); }

	struct Radius
	{
		P origin, heading;         // heading of length 1
		float until{ 0 };     // as far as the eye can see
		bool hitIt{ false };
		P Period() const { return { origin.x + heading.x * until, origin.y + heading.y * until, origin.z + heading.z * until }; }
	};
	struct Thing
	{
		P middle;
		float radius{ 0 };
	};

	constexpr float SLACK = 0.06F;  // about 3.5 degrees beyond the edge: nobody aims to the millimeter to talk about something

	// The thing the gaze goes through, or -1. What is behind the point where the view lands does not count.
	inline int Which(const Radius& a_r, const std::vector<Thing>& a_c)
	{
		int best = -1;
		float smallest = 0;
		for (std::size_t i = 0; i < a_c.size(); ++i) {
			const auto v = Minus(a_c[i].middle, a_r.origin);
			const float farAway = Times(v, a_r.heading), r = std::clamp(a_c[i].radius, 5.0F, 150.0F);
			if (farAway < 10 || farAway - r > a_r.until + 50) {
				continue;
			}
			const float outside = Measure(Minus(v, { a_r.heading.x * farAway, a_r.heading.y * farAway, a_r.heading.z * farAway }));
			if ((outside - r * 0.7F) / farAway > SLACK) {
				continue;
			}
			const float remarkNote = outside / farAway;  // the most central in view
			if (best < 0 || remarkNote < smallest) {
				best = static_cast<int>(i);
				smallest = remarkNote;
			}
		}
		return best;
	}

	// The closest to the point looked at, apart from the chosen one: { which, how far }.
	inline std::vector<std::pair<int, float>> Neighbors(const P& a_p, const std::vector<Thing>& a_c, int a_minus, std::size_t a_max, float a_farAway)
	{
		std::vector<std::pair<int, float>> v;
		for (std::size_t i = 0; i < a_c.size(); ++i) {
			const float d = Measure(Minus(a_c[i].middle, a_p));
			if (static_cast<int>(i) != a_minus && d < a_farAway) {
				v.emplace_back(static_cast<int>(i), d);
			}
		}
		std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
		v.resize(std::min(v.size(), a_max));
		return v;
	}

	// What goes to the model. a_n = number in the list (0 = nothing numbered there); a_in = name of what is there without a number; a_before = what they were looking at when they started talking.
	struct Spoken
	{
		bool nearby{ true };  // false: the gaze goes far, landing on nothing
		bool inHim{ false }, hiddenOne{ false };
		int n{ 0 }, before{ 0 };
		std::string insideOf, period, heading;
		std::vector<std::pair<int, float>> neighbors;  // { number, meters }
	};
	inline std::string Text(const Spoken& a_d)
	{
		std::string s = " The player is looking ";
		if (a_d.inHim) {
			s += "at you";
		} else if (a_d.n) {
			s += "at " + std::to_string(a_d.n) + (a_d.insideOf.empty() ? "" : " (" + a_d.insideOf + ")");
		} else if (a_d.hiddenOne) {
			s += "at someone you cannot see from where you are";
		} else if (!a_d.nearby) {
			s += "far away, to the " + a_d.heading;
		} else {
			s += a_d.insideOf.empty() ? "at a spot with nothing from the list on it" : "at something that is not on the list: " + a_d.insideOf;
		}
		s += a_d.period.empty() || a_d.inHim || a_d.hiddenOne || !a_d.nearby ? "" : ", at" + a_d.period;
		if (a_d.nearby && !a_d.inHim && !a_d.hiddenOne && !a_d.neighbors.empty()) {
			s += "; closest to that spot:";
			for (std::size_t i = 0; i < a_d.neighbors.size(); ++i) {
				char b[48];
				std::snprintf(b, sizeof(b), "%s %d (%.1f m)", i ? "," : "", a_d.neighbors[i].first, static_cast<double>(a_d.neighbors[i].second));
				s += b;
			}
		}
		s += ".";
		if (a_d.before && a_d.before != a_d.n) {
			s += " When they began to speak they were looking at " + std::to_string(a_d.before) + ".";
		}
		return s + " Words like \"that one\", \"this\" or \"over there\" usually mean what they are looking at.";
	}
}
