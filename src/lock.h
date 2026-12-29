#pragma once
// Who picks locks and who hacks terminals, and up to where. Without the game in here: tested in test.cpp.
// In the game (followersscript and DLC01CompanionUnlockScript) nobody has a level: it is the chance that falls with the lock,
// 77% Novice, 54% Advanced, 32% Expert, 9% Master, up to four attempts per order. Cait picks locks, Nick Valentine hacks terminals, and a robot
// from Automatron does what the part of its torso allows.
#include <algorithm>
#include <cctype>
#include <optional>
#include <string>

namespace lockOf
{
	constexpr const char* LEVELS[]{ "Novice", "Advanced", "Expert", "Master" };

	struct Knows
	{
		int locks{ 0 };  // 0 = does not know how; 1 to 4 = up to which level
		int terminals{ 0 };
		bool enabled{ true };  // in the MCM
	};

	// locks= and terminals= of companion.ini. -1 = whatever the game allows; empty changes nothing.
	inline std::optional<int> Read(std::string a_t)
	{
		std::transform(a_t.begin(), a_t.end(), a_t.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		if (a_t.empty() || a_t == "game") {
			return -1;
		}
		constexpr const char* names[]{ "no", "novice", "advanced", "expert", "master" };
		for (int i = 0; i < 5; ++i) {
			if (a_t == names[i]) {
				return i;
			}
		}
		return std::nullopt;
	}

	// a_level, as the game counts: 0 to 3 = Novice to Master, 4 key, 5 inaccessible, 6 terminal, 7 bar, 8 chain. -1 = open.
	inline std::string StateOf(int a_levelOf)
	{
		switch (a_levelOf) {
		case 0: case 1: case 2: case 3: return std::string(", locked: ") + LEVELS[a_levelOf];
		case 4: return ", locked: needs its key";
		case 5: return ", locked: cannot be opened";
		case 6: return ", locked: opens from a terminal";
		case 7: return ", barred from the other side";
		case 8: return ", chained from the other side";
		default: return "";
		}
	}

	// Empty = can do it; otherwise, why not, for the model to say in the character's own way.
	inline std::string Refuse(const Knows& a_s, int a_levelOf, bool a_terminal, const std::string& a_called)
	{
		const int until = a_terminal ? a_s.terminals : a_s.locks;
		if (!a_s.enabled) {
			return "nothing: " + a_called + " is locked, and the player is the one who opens those.";
		}
		if (a_levelOf > 3) {
			return "nothing: " + a_called + " does not open that way" + StateOf(a_levelOf) + ".";
		}
		if (until <= 0) {
			return "nothing: " + a_called + " is locked, and you do not know how to " + (a_terminal ? "hack terminals." : "pick locks.");
		}
		return a_levelOf < until ? "" : "nothing: " + a_called + " is beyond you" + StateOf(a_levelOf) + ".";
	}

	inline std::string RemarkNote(const Knows& a_s)
	{
		if (!a_s.enabled) {
			return "Locks and locked terminals are for the player to open.";
		}
		const auto until = [](int n) { return n < 4 ? std::string(" up to ") + LEVELS[n - 1] : std::string{}; };
		if (a_s.locks <= 0 && a_s.terminals <= 0) {
			return "You do not know how to pick locks or hack terminals.";
		}
		return (a_s.locks > 0 ? "You can pick locks" + until(a_s.locks) : std::string("You do not know how to pick locks")) + ". " +
		       (a_s.terminals > 0 ? "You can hack terminals" + until(a_s.terminals) : std::string("You do not know how to hack terminals")) + ". The harder it is, the more often you fail.";
	}
}
