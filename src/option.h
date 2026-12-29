#pragma once
// "Talk (AI)" beside the game's "Talk". It is the same system as the perks that put a second button on the activation prompt:
// MultiActivateManager asks each interested party what to put on each button, and tells whoever was pressed.
// First come, first served: with a perk or command mode on the screen, our option does not show.
// Addresses: Fallout 4 1.10.163. The order of the functions was checked in the table of the game's ActivateChoiceListener.
#include "world.h"

#include <functional>

class Option
{
public:
	static inline std::function<bool(RE::TESObjectREFR*)> serve;    // is it a companion that can be talked to now?
	static inline std::function<void(std::uint32_t)> onChoose;    // receives the number of the reference

	static RE::NiPointer<RE::TESObjectREFR> Target()
	{
		return world::Marked();
	}

	// Once, on the main thread, with the session already open.
	static bool TurnOn()
	{
		const auto g = *reinterpret_cast<std::byte**>(world::Rva(0x5A65B00));
		if (!g || poweredOn) {
			return poweredOn;
		}
		static Option me;  // lives until the game closes; the counter never reaches zero
		reinterpret_cast<RE::BSTArray<Option*>*>(g + 0x20)->push_back(&me);
		return poweredOn = true;
	}

private:
	using Text = RE::BSStringT<char>;
	struct Button
	{
		Text text;  // 00
		Option* owner;                // 10
		std::int32_t number;        // 18
		bool lit;                 // 1C
	};
	static_assert(sizeof(Button) == 0x20 && offsetof(Button, owner) == 0x10);

	virtual ~Option() = default;
	virtual void TargetChanged(const void*)
	{
		ours = firstOne = false;
		const auto r = Target();
		if (!r || !serve || !serve(r.get())) {
			return;
		}
		// In command mode the four buttons belong to the game.
		if (const auto j = RE::PlayerCharacter::GetSingleton(); !j || reinterpret_cast<void* (*)(void*)>(world::Rva(0xEB5CE0))(j)) {
			return;
		}
		Text t;
		if (!reinterpret_cast<bool (*)(RE::TESObjectREFR*, Text&)>(world::Rva(0x40BB30))(r.get(), t) || !t.c_str()) {
			return;  // in a scene: not even the game offers a conversation
		}
		const std::string s(t.c_str());
		const auto i = s.rfind('\n');
		verb = i == s.npos ? s : s.substr(i + 1);
		ours = !verb.empty();
	}
	virtual void FillIn(std::int32_t a_n, Button& a_b)
	{
		if (a_n == 0) {
			firstOne = false;
		}
		if (!ours || a_n < 0 || a_n > 1 || (a_n == 1 && !firstOne)) {
			return;  // the first button already belongs to another
		}
		firstOne = true;
		reinterpret_cast<bool (*)(Text&, const char*, std::uint64_t)>(world::Rva(0x44040))(a_b.text, a_n == 0 ? verb.c_str() : "Talk (AI)", 0);
		a_b.owner = this;
		a_b.lit = true;
		_InterlockedIncrement(&usages);
	}
	virtual void Pressed(std::int32_t a_n)
	{
		const auto r = Target();
		if (!r) {
			return;
		}
		if (a_n == 1) {
			if (onChoose) {
				onChoose(r->GetFormID());
			}
		} else if (a_n == 0) {
			Normal(r.get());
		}
	}

	// The usual "Talk" or "Command", by the same path as the activate button (ActivateHandler::HandleNormalActivate).
	static void Normal(RE::TESObjectREFR* a_r)
	{
		const auto j = RE::PlayerCharacter::GetSingleton();
		const auto a = a_r->As<RE::Actor>();
		const auto talk = *reinterpret_cast<std::byte**>(world::Rva(0x58CEB30));  // MenuTopicManager
		if (!j || !a) {
			return;
		}
		const bool isOpen = talk && talk[0x4C] != std::byte{ 0 };
		const bool command = reinterpret_cast<bool (*)(RE::Actor*, bool)>(world::Rva(0xDA74B0))(a, true) && !reinterpret_cast<bool (*)(const RE::Actor*)>(world::Rva(0xCA55D0))(a);
		const auto life = (*reinterpret_cast<const std::uint32_t*>(reinterpret_cast<const std::byte*>(a) + 0x130) >> 17) & 0xF;
		// If the conversation changes companion by itself again, this line tells in what state it started.
		logger::info("option: '{}' on {:08X}; command={} travels={} scene={} open conversation={} health={}", a_r->GetFormID() ? "normal" : "", a_r->GetFormID(), command, world::Travels(a), a->GetCurrentScene() != nullptr, isOpen, life);
		if (!command) {
			reinterpret_cast<bool (*)(RE::PlayerCharacter*)>(world::Rva(0xEACF30))(j);
			return;
		}
		if (life != 7 && !isOpen) {
			reinterpret_cast<void (*)(RE::Actor*, bool, bool)>(world::Rva(0xD8A3B0))(a, true, false);
			*reinterpret_cast<RE::ObjectRefHandle*>(world::Rva(0x5A6004C)) = RE::ObjectRefHandle(a_r);
			*reinterpret_cast<bool*>(world::Rva(0x5A60020)) = true;
		}
	}

	long usages{ 1000 };  // 08
	bool ours{ false }, firstOne{ false };
	std::string verb;
	static inline bool poweredOn{ false };
};
