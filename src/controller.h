#pragma once
// Shortcut of the controller, of four kinds. The game does not see the shortcut.
// 0) A twice, quickly, with nothing marked to activate: the first touch reaches the game (and does nothing), the second does not.
// 1) L3 standing still: opens at once. Walking (sprint) or aiming (hold breath), L3 belongs to the game, with no delay.
// 2) Hold R3: a short touch still belongs to the game (crouch) and arrives on release; holding 350 ms opens the conversation.
// 3) Hold View (Back) and press another button.
// View alone stays the same: a short touch arrives as a touch, holding arrives as holding (with a 250 ms delay).
#include <cstdint>

class Shortcut
{
public:
	static constexpr std::uint16_t VIEW = 0x0020;
	static constexpr std::uint64_t WAITING = 250;  // ms until deciding that View was held alone
	static constexpr std::uint16_t L3 = 0x0040, R3 = 0x0080, STICKS = L3 | R3;
	static constexpr std::uint16_t A = 0x1000, DOUBLE_TAP = 0x0400;  // 0x0400 is no button at all in XInput: it only names the shortcut
	static constexpr std::uint64_t FAST = 350;  // ms between the two touches; and the maximum of each touch
	static constexpr std::uint64_t HOLDING = 350;  // ms pressed for the stick to count as the shortcut
	static constexpr std::uint64_t TOUCH = 80;    // ms of the touch given back to the game

	// Receives the real buttons and returns those the game should see. a_fired = the pair was just pressed.
	std::uint16_t Pass(std::uint16_t a_b, std::uint16_t a_pairOf, std::uint64_t a_now, bool& a_fired, bool a_freeOne = true)
	{
		a_fired = false;
		if (a_pairOf != currentOne) {  // connected, changed or came back from a menu: a stick already pressed stays the game's until released
			currentOne = a_pairOf;
			mode = a_pairOf & (STICKS | DOUBLE_TAP) ? Mode::Released : Mode::FreeOne;
			touchUntil = 0;
			one = false;
		}
		if (a_pairOf == DOUBLE_TAP) {
			return Two(a_b, a_now, a_freeOne, a_fired);
		}
		if (a_pairOf == L3) {
			return Click(a_b, a_freeOne, a_fired);
		}
		if (a_pairOf & STICKS) {
			return Holding(a_b, a_pairOf, a_now, a_fired);
		}
		const bool view = (a_b & VIEW) != 0;
		const bool pairDown = a_pairOf && (a_b & a_pairOf) != 0;
		if (!a_pairOf) {
			mode = Mode::FreeOne;
			return a_b;
		}
		switch (mode) {
		case Mode::FreeOne:
			if (view && pairDown) {  // the other button was already pressed: it is not the shortcut
				mode = Mode::Released;
				return a_b;
			}
			if (view) {
				mode = Mode::Waiting;
				since = a_now;
				return a_b & ~VIEW;
			}
			if (a_now < touchUntil) {
				return a_b | VIEW;
			}
			return a_b;
		case Mode::Waiting:
			if (view && pairDown) {
				mode = Mode::PairOf;
				a_fired = true;
				return a_b & ~(VIEW | a_pairOf);
			}
			if (!view) {
				mode = Mode::FreeOne;
				touchUntil = a_now + TOUCH;
				return a_b | VIEW;
			}
			if (a_now - since >= WAITING) {
				mode = Mode::Released;
				return a_b;
			}
			return a_b & ~VIEW;
		case Mode::Released:
			if (!view) {
				mode = Mode::FreeOne;
			}
			return a_b;
		case Mode::PairOf:
			if (!view && !pairDown) {
				mode = Mode::FreeOne;
				return a_b;
			}
			return a_b & ~(VIEW | a_pairOf);
		}
		return a_b;
	}

private:
	// a_freeOne: nothing marked to activate at the moment of the touch.
	std::uint16_t Two(std::uint16_t a_b, std::uint64_t a_now, bool a_freeOne, bool& a_fired)
	{
		if (a_b & ~A) {
			one = false;  // another button in between: it is not the shortcut
		}
		if (!(a_b & A)) {
			mode = Mode::FreeOne;
			return a_b;
		}
		if (mode == Mode::FreeOne) {
			if (a_freeOne && one && a_now - since <= FAST) {
				one = false;
				mode = Mode::PairOf;
				a_fired = true;
			} else {
				one = a_freeOne && !(a_b & ~A);
				since = a_now;
				mode = Mode::Released;
			}
		}
		return mode == Mode::PairOf ? a_b & ~A : a_b;
	}

	// a_freeOne: standing and not aiming at the moment of the click.
	std::uint16_t Click(std::uint16_t a_b, bool a_freeOne, bool& a_fired)
	{
		if (!(a_b & L3)) {
			mode = Mode::FreeOne;
			return a_b;
		}
		if (mode == Mode::FreeOne) {
			mode = a_freeOne ? Mode::PairOf : Mode::Released;
			a_fired = a_freeOne;
		}
		return mode == Mode::PairOf ? a_b & ~L3 : a_b;
	}

	std::uint16_t Holding(std::uint16_t a_b, std::uint16_t a_pairOf, std::uint64_t a_now, bool& a_fired)
	{
		const bool press = (a_b & a_pairOf) != 0;
		switch (mode) {
		case Mode::FreeOne:
			if (press) {
				mode = Mode::Waiting;
				since = a_now;
				touchUntil = 0;
				return a_b & ~a_pairOf;
			}
			return a_now < touchUntil ? a_b | a_pairOf : a_b;
		case Mode::Waiting:
			if (!press) {
				mode = Mode::FreeOne;
				touchUntil = a_now + TOUCH;
				return a_b | a_pairOf;
			}
			if (a_now - since >= HOLDING) {
				mode = Mode::PairOf;
				a_fired = true;
			}
			return a_b & ~a_pairOf;
		case Mode::PairOf:
			if (!press) {
				mode = Mode::FreeOne;
			}
			return a_b & ~a_pairOf;
		case Mode::Released:
			if (!press) {
				mode = Mode::FreeOne;
			}
			return a_b;
		}
		return a_b;
	}

	enum class Mode
	{
		FreeOne,
		Waiting,
		Released,
		PairOf
	};
	Mode mode{ Mode::FreeOne };
	bool one{ false };  // there was already a valid touch
	std::uint16_t currentOne{ 0 };
	std::uint64_t since{ 0 };
	std::uint64_t touchUntil{ 0 };
};
