#pragma once
// When the player talks to them and there is no combat: they look at the player and answer. Whoever is walking keeps walking, with only the eyes and the
// head turned; once they stop by themselves they stay, and only then the body turns to the player. They only come close if the model
// chooses that in the answer (<come:player>). While they are held, the game does not run their routine (Holds, asked by a hook in main.cpp): it is the
// same answer the game gives itself for someone who must stay put, and it wears off by itself if nobody renews it.
// Uses only the movement of the moment (the same as the game's PathToRef and StopMoving commands): none of this goes into the save, and on
// release they go back by themselves to what they were doing. All on the main thread, called a few times a second.
#include "world.h"

#include <atomic>

class Meeting
{
public:
	static constexpr float NEARBY = 150.0F;   // about two meters
	static constexpr float FAR_AWAY = 210.0F;   // only walks again if the player moves away more than this
	static constexpr float WENT = 480.0F;     // after the meeting, the player went away

	std::atomic<bool> stop{ true };  // in the MCM

	bool Active() const { return whom != 0 || look != 0; }  // from any thread
	bool Holds(std::uint32_t a_form) const { return held == a_form && a_form && GetTickCount64() < heldUntil; }  // from any thread

	// Only the eyes and the head, for a moment, in combat too: in the game the script's gaze beats the combat one, and aiming is something else.
	void Look(RE::Actor* a_it, RE::TESObjectREFR* a_that, std::uint64_t a_ms)
	{
		look = a_it->GetFormID();
		target = RE::ObjectRefHandle(a_that);
		lookUntil = GetTickCount64() + a_ms;
		TurnTo(a_it, a_that);
	}
	// A gesture is playing: do not touch their feet until it ends.
	void Quiet(std::uint64_t a_ms) { quiet = GetTickCount64() + a_ms; }

	void Begin(RE::Actor* a_it)
	{
		if (whom && whom != a_it->GetFormID()) {
			Release("another companion");
		}
		if (!whom) {
			arrived = false;
			smallest = 1.0e9F;
			standing = 0;
			gaveUp = false;
			come = false;
			turnedOnes = 0;
			facing = false;
			left = false;
			seen = false;
		}
		loose = false;
		whom = a_it->GetFormID();
		until = GetTickCount64() + 30000;  // the time for the answer to arrive
		nextUp = 0;
	}
	// The model chose to come. Worth nothing without a conversation in progress.
	bool ComeOver()
	{
		come = come || whom != 0;
		nextUp = 0;
		return whom != 0;
	}
	void Spoke(float a_seconds) { until = whom ? GetTickCount64() + static_cast<std::uint64_t>(a_seconds * 1000.0F) + 6000 : 0; }
	// The player is still writing or speaking.
	void Keep() { until = whom ? GetTickCount64() + 30000 : 0; }
	// They were told to walk along: only the eyes stay on the player.
	void Loose()
	{
		loose = true;
		held = 0;
	}
	void Pause(std::uint64_t a_ms)
	{
		if (whom) {
			until += a_ms;
		}
		lookUntil += look ? a_ms : 0;
	}

	void Step(RE::PlayerCharacter* j)
	{
		const auto now = GetTickCount64();
		if (look) {
			const auto a = world::Form<RE::Actor>(look);
			const auto o = target.get();
			if (!a || !a->currentProcess || !a->Get3D() || a->IsDead(true)) {
				look = 0;
			} else if (now > lookUntil || !o || !o->Get3D()) {
				look = 0;
				if (!whom) {
					reinterpret_cast<void (*)(void*, RE::Actor*)>(world::Rva(0xE45500))(a->currentProcess, a);  // the game rules the gaze again
				}
			}
		}
		if (!whom || now < nextUp) {
			return;
		}
		nextUp = now + 400;
		const auto a = world::Form<RE::Actor>(whom);
		if (!a || !j || !a->currentProcess || !a->Get3D() || a->IsDead(true)) {
			whom = held = 0;
			return;
		}
		if (now > until + (come && !arrived && !gaveUp ? 30000 : 0)) {  // whoever is on the way finishes arriving
			return Release("end of the conversation");
		}
		if (world::InCombat(a) || world::InCombat(j) || world::Hostile(a, j)) {
			return Release("combate");
		}
		if (a->GetCurrentScene() || !world::SamePlace(a, j)) {
			return Release("a scene or another place");
		}
		const float d = world::DistanceOf(a, j);
		if (d > 2800 || (arrived && d > WENT)) {
			return Release("the player moved away");
		}
		if (!look) {
			TurnTo(a, j);
		}
		const auto &p = a->data.location, &o = j->data.location;
		const float heading = std::atan2(o.x - p.x, o.y - p.y);
		if (!std::exchange(seen, true) || std::hypot(p.x - was.x, p.y - was.y) > 6.0F) {
			walkedAt = now;
		}
		was = p;
		const bool still = now - walkedAt >= 500;
		const int seat = static_cast<int>(a->interactingState);  // 0 = standing, 3 = settled on the furniture
		// Who travels with the player goes on walking when the player does; the others wait for the end of the conversation.
		// Once the player has walked off, they are only held again when the player stops: otherwise they would stop and start at every few steps.
		if (std::hypot(o.x - playerWas.x, o.y - playerWas.y) > 40.0F) {
			playerWas = o;
			playerMoved = now;
		}
		const bool holds = stop && !loose && (held || still) && (held || !left || now - playerMoved > 1200) && (seat == 0 || seat == 3) && d < (world::Travels(a) ? WENT : 1500.0F) * (held ? 1.0F : 0.8F);
		if (holds) {
			heldUntil = now + 1500;
			if (held.exchange(whom) != whom) {
				logger::info("meeting: stopped at {:.0f}, {:.0f} degrees away from facing the player", d, std::abs(std::remainder(heading - a->data.angle.z, 6.2831853F)) * 57.29578F);
				turnAgain = turnedOnes = 0;
				facing = false;
			}
		} else {
			left = left || held;
			held = 0;
		}
		if (now < quiet) {
			return;
		}
		if (seat != 0) {
			return;  // sitting or using something: only looks
		}
		if ((!come || gaveUp) && holds) {
			nextUp = now + 200;
			return Face(a, heading, now, still);
		}
		if (gaveUp) {
			return;
		}
		if (!come) {  // turns the body and nothing else: whoever was following the player keeps following
			nextUp = now + 200;
			if (still && turnedOnes < 3 && std::abs(std::remainder(heading - a->data.angle.z, 6.2831853F)) > 0.6F) {
				++turnedOnes;
				nextUp = now + 1200;
				Goes(a, a, p, heading, 60);
			}
			return;
		}
		if (d > (arrived ? FAR_AWAY : NEARBY + 20)) {
			if (d < smallest - 30) {
				smallest = d;
				standing = now;
			} else if (standing && now - standing > 6000) {
				gaveUp = true;  // something is in the way: talks from where they are
				logger::info("meeting: no path, stopped at {:.0f}", d);
				return;
			}
			standing = standing ? standing : now;
			return Goes(a, j, o, heading, NEARBY - 15);
		}
		if (!arrived) {
			arrived = true;
			until = (std::max)(until.load(), now + 5000);
			logger::info("meeting: arrived at {:.0f}", d);
		}
		smallest = 1.0e9F;
		standing = 0;
		if (holds) {
			return Face(a, heading, now, still);
		}
		if (!still) {
			nextUp = now + 200;
			return;
		}
		const float missing = std::remainder(heading - a->data.angle.z, 6.2831853F);
		if (std::abs(missing) > 0.5F) {
			return Goes(a, a, p, heading, 60);
		}
		reinterpret_cast<void (*)(RE::Actor*, float)>(world::Rva(0xDAEDA0))(a, 1.0F);
	}

	// They go back to what they were doing.
	void Release(const char* a_per)
	{
		if (const auto a = whom ? world::Form<RE::Actor>(whom) : nullptr; a && a->currentProcess) {
			if (!look) {
				reinterpret_cast<void (*)(void*, RE::Actor*)>(world::Rva(0xE45500))(a->currentProcess, a);
			}
			logger::info("meeting: let go ({})", a_per);
		}
		whom = held = 0;
	}
	void Forget() { whom = look = held = 0; }  // another save: the characters of before no longer exist

private:
	std::atomic<std::uint32_t> whom{ 0 };
	std::atomic<std::uint64_t> until{ 0 }, lookUntil{ 0 };
	std::atomic<std::uint32_t> look{ 0 };  // who is looking at a requested target
	RE::ObjectRefHandle target;
	std::uint64_t quiet{ 0 };
	std::uint64_t nextUp{ 0 }, standing{ 0 };
	float smallest{ 1.0e9F };
	bool arrived{ false }, gaveUp{ false }, come{ false }, loose{ false }, facing{ false }, left{ false };
	bool seen{ false };  // was already holds where they were
	std::uint64_t turnedOnes{ 0 }, turnAgain{ 0 }, playerMoved{ 0 }, walkedAt{ 0 };
	RE::NiPoint3A was, playerWas;
	std::atomic<std::uint32_t> held{ 0 };        // whose routine is waiting
	std::atomic<std::uint64_t> heldUntil{ 0 };

	// Writes down which of the game's own calls made the game wait.
	template <class F>
	static void Timed(const char* a_what, F a_f)
	{
		const auto start = std::chrono::steady_clock::now();
		a_f();
		if (const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); ms >= 3.0) {
			logger::info("meeting: '{}' took {:.1f} ms", a_what, ms);
		}
	}

	// Held in place: turns on the spot until they face the player, and again when the player walks around them.
	void Face(RE::Actor* a_it, float a_heading, std::uint64_t a_now, bool a_still)
	{
		const float missing = std::abs(std::remainder(a_heading - a_it->data.angle.z, 6.2831853F));
		if (missing <= 0.35F) {
			if (!facing) {
				facing = true;
				turnedOnes = 0;
				logger::info("meeting: facing the player");
			}
			return;
		}
		if (!a_still || a_now < turnAgain || turnedOnes >= 8) {
			return;
		}
		turnAgain = a_now + 1200;
		facing = false;
		if (++turnedOnes == 8) {
			logger::info("meeting: still {:.0f} degrees away after {} turns", missing * 57.29578F, turnedOnes);
			return;
		}
		Timed("turn", [&] { reinterpret_cast<bool (*)(RE::Actor*, float, float)>(world::Rva(0xDAEC10))(a_it, a_heading, 0.15F); });  // Actor::RotateActor
	}

	static void TurnTo(RE::Actor* a_it, RE::TESObjectREFR* a_that)
	{
		if (a_it->currentProcess) {
			Timed("look", [&] { reinterpret_cast<void (*)(void*, RE::Actor*, RE::TESObjectREFR*)>(world::Rva(0xE452B0))(a_it->currentProcess, a_it, a_that); });
		}
	}

	static void Goes(RE::Actor* a_it, RE::TESObjectREFR* a_spot, const RE::NiPoint3A& a_p, float a_heading, float a_radius)
	{
		const auto hisWorld = reinterpret_cast<void* (*)(RE::TESObjectREFR*)>(world::Rva(0x40F290))(a_spot);
		reinterpret_cast<void (*)(RE::Actor*, const RE::NiPoint3A*, RE::TESObjectCELL*, void*, float, float, float, void*)>(world::Rva(0xDAE520))(a_it, &a_p, a_spot->parentCell, hisWorld, a_heading, a_radius, 0.3F, nullptr);
	}
};
