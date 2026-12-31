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

	// The game only asks again when the target changes, and a fight can begin or end with the companion already marked. Then it is told of the same
	// target once more (MultiActivateManager::ProcessEvent), and the buttons are made again. On the main thread, a few times a second.
	static void Refresh()
	{
		const auto g = *reinterpret_cast<std::byte**>(world::Rva(0x5A65B00));
		const auto r = Target();
		if (!poweredOn || !g || !r || !serve || r->GetFormID() != asked || serve(r.get()) == served) {
			return;
		}
		struct Marked
		{
			RE::ObjectRefHandle handle;
			std::uint32_t rest[3]{};
		} same{ RE::ObjectRefHandle(r.get()) };
		static_assert(sizeof(RE::ObjectRefHandle) == 4 && sizeof(Marked) == 0x10);
		using Told = std::uint32_t(void*, const Marked*, void*);
		const auto told = (*reinterpret_cast<Told***>(g + 8))[1];
		if (reinterpret_cast<std::uintptr_t>(told) == world::Rva(0xB7AC70)) {  // someone else's there: the buttons wait for the next target
			const bool before = served;
			told(g + 8, &same, nullptr);
			if (served != before) {  // with the buttons locked by the game nobody is asked, and it is tried again
				logger::info("option to talk: {} on {:08X}", served ? "back" : "hidden", asked);
			}
		} else {
			served = !served;
		}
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
		asked = r ? r->GetFormID() : 0;
		served = r && serve && serve(r.get());
		if (!served) {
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
	static inline bool poweredOn{ false }, served{ false };
	static inline std::uint32_t asked{ 0 };  // the last target the game asked about, and what we answered
};
