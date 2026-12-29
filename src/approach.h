#pragma once
// When the player talks to them and there is no combat: turns to the player and answers from where they are. They only come close, and stay until the
// conversation ends, if the model chooses that in the answer (<come:player>).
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

	bool Active() const { return whom != 0 || look != 0; }  // from any thread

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
		}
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
			whom = 0;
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
		if (now < quiet) {
			return;
		}
		if (static_cast<int>(a->interactingState) != 0 || gaveUp) {
			return;  // sitting or using something: only looks
		}
		const auto &p = a->data.location, &o = j->data.location;
		const float heading = std::atan2(o.x - p.x, o.y - p.y);
		if (!come) {  // turns the body and nothing else: whoever was following the player keeps following
			if (turnedOnes < 3 && std::abs(std::remainder(heading - a->data.angle.z, 6.2831853F)) > 0.6F) {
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
		whom = 0;
	}
	void Forget() { whom = look = 0; }  // another save: the characters of before no longer exist

private:
	std::atomic<std::uint32_t> whom{ 0 };
	std::atomic<std::uint64_t> until{ 0 }, lookUntil{ 0 };
	std::atomic<std::uint32_t> look{ 0 };  // who is looking at a requested target
	RE::ObjectRefHandle target;
	std::uint64_t quiet{ 0 };
	std::uint64_t nextUp{ 0 }, standing{ 0 };
	float smallest{ 1.0e9F };
	bool arrived{ false }, gaveUp{ false }, come{ false };
	int turnedOnes{ 0 };

	static void TurnTo(RE::Actor* a_it, RE::TESObjectREFR* a_that)
	{
		if (a_it->currentProcess) {
			reinterpret_cast<void (*)(void*, RE::Actor*, RE::TESObjectREFR*)>(world::Rva(0xE452B0))(a_it->currentProcess, a_it, a_that);
		}
	}

	static void Goes(RE::Actor* a_it, RE::TESObjectREFR* a_spot, const RE::NiPoint3A& a_p, float a_heading, float a_radius)
	{
		const auto hisWorld = reinterpret_cast<void* (*)(RE::TESObjectREFR*)>(world::Rva(0x40F290))(a_spot);
		reinterpret_cast<void (*)(RE::Actor*, const RE::NiPoint3A*, RE::TESObjectCELL*, void*, float, float, float, void*)>(world::Rva(0xDAE520))(a_it, &a_p, a_spot->parentCell, hisWorld, a_heading, a_radius, 0.3F, nullptr);
	}
};
