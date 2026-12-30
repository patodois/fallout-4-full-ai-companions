#pragma once
// What comes after the words: a question nobody answered, and a talk of the player's with somebody else that has just ended.
// No game in here, so that test.cpp can run it.

#include <algorithm>
#include <cstdint>
#include <utility>

namespace after
{
	// They asked something and wait for the answer. Only quiet time counts: a menu, a fight or an open talk box stops the clock,
	// and it goes on from there. Words of the player, spoken or typed, end the wait for good: it was only there for a silence.
	class Silence
	{
	public:
		void Await(std::uint32_t a_turn, std::uint64_t a_now) { turn = a_turn, since = last = a_now, waited = 0; }
		void LetGo() { turn = 0; }
		std::uint32_t Turn() const { return turn; }
		// True once, when the quiet has lasted long enough.
		bool Step(std::uint64_t a_now, bool a_quiet, bool a_playerSpoke, std::uint64_t a_enough)
		{
			const auto went = a_now - std::exchange(last, a_now);
			if (!turn || a_playerSpoke || a_now - since > a_enough + 120000) {  // by now it is another moment
				turn = 0;
				return false;
			}
			waited += a_quiet ? std::min<std::uint64_t>(went, 1000) : 0;
			if (!a_quiet || waited < a_enough) {
				return false;
			}
			turn = 0;
			return true;
		}

	private:
		std::uint32_t turn{ 0 };
		std::uint64_t since{ 0 }, last{ 0 }, waited{ 0 };
	};

	// The course of a fight, for the marks in what they heard. Short changes do not count: enemies lose and find the player from one second to the next.
	class Fight
	{
	public:
		void Begin(bool a_going) { isOn = a_going, searching = false, since = 0; }
		// What to write now; null = nothing.
		const char* Step(std::uint64_t a_now, bool a_fighting, bool a_searching)
		{
			if (!isOn) {
				if (a_fighting) {
					isOn = true;
					searching = false;
					since = 0;
					return "[Combat started]";
				}
				return nullptr;
			}
			if (a_fighting && a_searching == searching) {
				since = 0;
				return nullptr;
			}
			const int to = !a_fighting ? 2 : a_searching;
			if (!since || to != next) {
				since = a_now;
				next = to;
				return nullptr;
			}
			if (a_now - since < (a_fighting ? 2500U : 4000U)) {
				return nullptr;
			}
			since = 0;
			if (!a_fighting) {
				isOn = false;
				return "[Combat ended]";
			}
			searching = a_searching;
			return searching ? "[Combat: the enemies have lost sight of the player and are searching]" : "[Combat: the enemies have found the player again]";
		}

	private:
		bool isOn{ false }, searching{ false };
		int next{ 0 };
		std::uint64_t since{ 0 };
	};

	// Follows the game's own conversations. A greeting, a trade or a service paid for is not a talk.
	class Talk
	{
	public:
		struct Now
		{
			std::uint64_t time{ 0 };
			std::uint32_t whom{ 0 };  // who the player is talking to; 0 = nobody
			bool trading{ false };    // a shop or somebody's pack is open
			int caps{ 0 };
			int mine{ 0 }, theirs{ 0 };  // lines so far, never reset: the player's choices, and what the other one said
		};
		// Who it was with, once, when a real talk has been over for a few seconds. The shop opens only after the merchant's last line.
		std::uint32_t Step(const Now& a_n)
		{
			if (a_n.whom) {
				isOpen = true;
				whom = a_n.whom;
				seen = a_n.time;
				traded = traded || a_n.trading;
				return 0;
			}
			if (!isOpen) {
				Forget(a_n);
				return 0;
			}
			traded = traded || a_n.trading;
			if (a_n.time - seen < 3000) {
				return 0;
			}
			const int chose = a_n.mine - start.mine, heard = a_n.theirs - start.theirs;
			const bool paid = a_n.caps < start.caps && chose < 4;  // a doctor, a bed for the night
			const bool real = !traded && !paid && (chose >= 2 || (chose == 1 && heard >= 4));
			const auto r = whom;
			Forget(a_n);
			return real ? r : 0;
		}
		void Forget(const Now& a_n) { start = a_n, isOpen = traded = false, whom = 0; }

	private:
		Now start;
		bool isOpen{ false }, traded{ false };
		std::uint32_t whom{ 0 };
		std::uint64_t seen{ 0 };
	};
}
