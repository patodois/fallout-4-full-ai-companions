#pragma once
// Where the player and the companion passed a while ago. Only numbers, nothing of the game here: test.cpp proves it alone.
// Every so many seconds it keeps x, y and z of the two; at the time of the line it becomes a sentence, in meters from where the player is now.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

class Trail
{
public:
	struct Period
	{
		float x{ 0 }, y{ 0 }, z{ 0 };
	};
	static constexpr std::size_t MAXIMUM = 10;
	static constexpr float METER = 70.0F;

	void Forget() { has = 0; }
	// A change of place (door, fast travel) erases the trail: the numbers of one map are worth nothing in another.
	void Note(const Period& a_j, const Period& a_c, std::uintptr_t a_place, float a_every)
	{
		if (a_place != place || (has && Measure(a_j, j[(nextId + MAXIMUM - 1) % MAXIMUM]) > 25.0F * METER * std::max(a_every, 1.0F))) {
			has = 0;
		}
		place = a_place;
		j[nextId] = a_j;
		c[nextId] = a_c;
		nextId = (nextId + 1) % MAXIMUM;
		has = std::min(has + 1, MAXIMUM);
	}

	std::string Text(const Period& a_j, const Period& a_c, std::uintptr_t a_place, std::size_t a_howMany, float a_every) const
	{
		const auto n = std::min(has, std::min(a_howMany, MAXIMUM));
		if (n < 2 || a_place != place || Measure(a_j, j[(nextId + MAXIMUM - 1) % MAXIMUM]) > 25.0F * METER * std::max(a_every, 1.0F)) {
			return {};
		}
		std::string sj, sc;
		float playerWalked = 0, companionWalked = 0;
		for (std::size_t i = 0; i < n; ++i) {
			const auto k = (nextId + MAXIMUM - n + i) % MAXIMUM;
			sj += PairOf(j[k], a_j);
			sc += PairOf(c[k], a_j);
			playerWalked = std::max(playerWalked, Measure(j[k], a_j));
			companionWalked = std::max(companionWalked, Measure(c[k], a_c));
		}
		char b[200];
		if (playerWalked < METER && companionWalked < METER) {
			std::snprintf(b, sizeof(b), " For the last %.0f seconds neither of you has moved.", static_cast<double>(static_cast<float>(n) * a_every));
			return b;
		}
		std::snprintf(b, sizeof(b), " Recent movement: positions every %g seconds, oldest first, as (east, north, up) in meters from where the player is now.", static_cast<double>(a_every));
		// And in words, by the last stretch: with only the numbers, the model got the heading wrong.
		const auto u = (nextId + MAXIMUM - std::min<std::size_t>(n, 2)) % MAXIMUM;
		const float t = a_every * static_cast<float>(std::min<std::size_t>(n, 2));
		return b + (" Player:" + sj) + ", now (0,0,0). You:" + sc + ", now" + PairOf(a_c, a_j) + ". So the player is " + WalkOn(j[u], a_j, t) + ", and you are " + WalkOn(c[u], a_c, t) + ".";
	}

	static const char* Heading(float a_x, float a_y)
	{
		constexpr const char* R[]{ "north", "northeast", "east", "southeast", "south", "southwest", "west", "northwest" };
		return R[static_cast<std::size_t>(std::lround(std::atan2(a_x, a_y) / 0.785398F) + 8) % 8];
	}
	static std::string WalkOn(const Period& a, const Period& b, float a_t)
	{
		const float x = b.x - a.x, y = b.y - a.y, z = b.z - a.z, ground = std::hypot(x, y);
		const float v = std::hypot(ground, z) / METER / std::max(a_t, 0.1F);
		if (v < 0.25F) {
			return "standing still";
		}
		const char* goUp = std::abs(z) < METER || std::abs(z) < ground * 0.15F ? "" : z > 0 ? ", going up" : ", going down";
		if (ground < METER * 0.5F) {
			return z > 0 ? "going straight up" : "going straight down";
		}
		return std::string(v < 2.2F ? "walking " : v < 5.8F ? "running " : "sprinting ") + Heading(x, y) + goUp;
	}
	static std::string PairOf(const Period& a, const Period& o)
	{
		char b[64];
		const auto m = [](float v) { return static_cast<int>(std::lround(v / METER)); };
		std::snprintf(b, sizeof(b), " (%d,%d,%d)", m(a.x - o.x), m(a.y - o.y), m(a.z - o.z));
		return b;
	}

private:
	static float Measure(const Period& a, const Period& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }
	std::array<Period, MAXIMUM> j{}, c{};
	std::size_t nextId{ 0 }, has{ 0 };
	std::uintptr_t place{ 0 };
};
