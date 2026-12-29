#pragma once
// What is playing on the radio: the one of the player's Pip-Boy and the sets turned on nearby. Everything comes from the game's own radio system
// (RadioManager), so radio mods get in by themselves. On the main thread. Addresses: Fallout 4 1.10.163.
#include "music.h"

namespace radio
{
	inline std::atomic<bool> g_turnOn{ true };

	namespace inside
	{
		inline std::uintptr_t Rva(std::uintptr_t a_r) { return REL::Module::get().base() + a_r; }
		inline std::atomic<bool> g_allReady{ false };
		inline music::Names g_names;  // written once, before g_allReady

		// The game's table: 0C = slots, 28 = entries of 24 bytes (key, value, next; without next = empty).
		struct Table
		{
			std::byte nothing[0xC];
			std::uint32_t slots;
			std::byte restOf[0x18];
			struct Single
			{
				std::uint32_t key;
				std::byte* valueOf;
				void* nextOne;
			}* allOf;
		};
		static_assert(offsetof(Table, allOf) == 0x28 && sizeof(Table::Single) == 0x18);
		template <class F>
		void Every(const Table* a_t, F a_f)
		{
			for (std::uint32_t i = 0; a_t->allOf && i < a_t->slots; ++i) {
				if (const auto& u = a_t->allOf[i]; u.nextOne && u.valueOf) {
					a_f(u.key, u.valueOf);
				}
			}
		}
		template <class T>
		T& In(std::byte* a_p, std::size_t a_that) { return *reinterpret_cast<T*>(a_p + a_that); }

		// The radio's read lock: the sound changes song on another thread.
		struct Guard
		{
			Guard() { reinterpret_cast<void (*)(void*)>(Rva(0x1B10930))(reinterpret_cast<void*>(Rva(0x5A6D678))); }
			~Guard() { reinterpret_cast<void (*)(void*)>(Rva(0x1B10BF0))(reinterpret_cast<void*>(Rva(0x5A6D678))); }
			Guard(const Guard&) = delete;
			Guard& operator=(const Guard&) = delete;
		};

		// BGSSceneActionRadio:  14 = playing now (bit 0), 20 = line, 28 = sound, 40 = sound that comes with the line, 50 = the sound ended.
		inline bool OfRadio(const std::byte* a_it)
		{
			const auto v = a_it ? *reinterpret_cast<const std::uintptr_t* const*>(a_it) : nullptr;
			return v && std::find(v, v + 12, Rva(0x2C7300)) != v + 12;
		}
		inline RE::TESForm* Sound(std::byte* a_it) { return In<RE::TESForm*>(a_it, 0x28) ? In<RE::TESForm*>(a_it, 0x28) : In<RE::TESForm*>(a_it, 0x40); }

		inline std::pair<std::string, std::uint32_t> Key(const RE::TESForm* a_f)
		{
			const auto l = a_f->sourceFiles.array;
			const auto id = a_f->GetFormID();
			return { l && !l->empty() && l->front() ? music::Low(l->front()->GetFilename()) : "", (id >> 24) == 0xFE ? id & 0xFFF : id & 0xFFFFFF };
		}
	}

	// Once, with the game loaded: which sounds the radio scenes play, and their names, read from the plugins on another thread.
	inline void Prepare(const std::filesystem::path& a_dataFolder)
	{
		using namespace inside;
		std::vector<std::string> plugins;
		const auto d = RE::TESDataHandler::GetSingleton();
		if (!d) {
			return;
		}
		for (const auto c : d->GetFormArray<RE::BGSScene>()) {
			for (std::uint32_t i = 0; c && i < c->actions.size(); ++i) {
				const auto a = reinterpret_cast<std::byte*>(c->actions[i]);
				const auto sound = OfRadio(a) ? Sound(a) : nullptr;
				const auto l = sound ? sound->sourceFiles.array : nullptr;
				for (std::uint32_t k = 0; l && k < l->size(); ++k) {
					if (const auto f = (*l)[k]; f && std::find(plugins.begin(), plugins.end(), f->GetFilename()) == plugins.end()) {
						plugins.emplace_back(f->GetFilename());
					}
				}
			}
		}
		std::thread([a_dataFolder, plugins] {
			const auto t = GetTickCount64();
			for (const auto& p : plugins) {
				try {
					music::Read(a_dataFolder / p, g_names);
				} catch (const std::exception& e) {
					logger::warn("radio: could not read {} ({})", p, e.what());
				}
			}
			g_allReady = true;
			logger::info("radio: {} sounds from {} plugins in {} ms", g_names.size(), plugins.size(), GetTickCount64() - t);
		}).detach();
	}

	// What a set receives now.
	struct Hear
	{
		std::string station, music;
		bool sign{ false }, play{ false };
	};

	inline Hear Receive(std::byte* a_device)
	{
		using namespace inside;
		Hear o;
		std::vector<std::uint32_t> scenes;
		float frequency = 0;
		{
			const Guard t;
			// Receiver: 48 = frequency, 5C = on. Transmitter: the table of its scenes starts at 0. ActivelyReceives decides.
			frequency = In<float>(a_device, 0x48);
			Every(reinterpret_cast<const Table*>(Rva(0x37895D0)), [&](std::uint32_t, std::byte* a_t) {
				if (reinterpret_cast<bool (*)(void*, void*)>(Rva(0xCC3A70))(a_device, a_t)) {
					o.sign = true;
					Every(reinterpret_cast<const Table*>(a_t), [&](std::uint32_t a_scene, std::byte*) { scenes.push_back(a_scene); });
				}
			});
		}
		for (const auto id : scenes) {
			const auto c = RE::TESForm::GetFormByID<RE::BGSScene>(id);
			for (std::uint32_t i = 0; c && i < c->actions.size(); ++i) {
				const auto a = reinterpret_cast<std::byte*>(c->actions[i]);
				const auto sound = OfRadio(a) && In<std::uint8_t>(a, 0x14) & 1 ? Sound(a) : nullptr;
				if (!sound || o.play) {
					continue;
				}
				const auto n = g_allReady ? g_names.find(Key(sound)) : g_names.end();
				if (n != g_names.end() && n->second != "-") {
					o.play = true;
					o.music = n->second;
				}
			}
		}
		if (o.sign) {
			const auto e = reinterpret_cast<const char* (*)(float)>(Rva(0xCC1950))(frequency);
			o.station = e ? std::string(e).substr(0, 60) : "";
			std::erase_if(o.station, [](unsigned char x) { return x < 0x20; });
		}
		return o;
	}

	inline std::string Say(const Hear& a_that)
	{
		const auto e = a_that.station.empty() ? "a station with no name"s : a_that.station;
		return !a_that.sign ? "only static"s : e + (a_that.play ? (a_that.music.empty() ? ", playing a tune"s : ", playing: " + a_that.music) : ", no song at the moment"s);
	}

	// The sets of the world at this distance from the companion can still be heard well.
	constexpr float NEARBY = 25 * 70.0F;

	inline std::string Now(const RE::Actor* a_me, const RE::PlayerCharacter* a_j)
	{
		using namespace inside;
		if (!g_turnOn) {
			return {};
		}
		std::byte* mine = nullptr;
		bool enabled = false;
		std::vector<std::pair<std::uint32_t, std::byte*>> others;
		{
			const Guard t;
			mine = *reinterpret_cast<std::byte**>(Rva(0x5A6BE30));
			enabled = mine && In<bool>(mine, 0x5C);
			Every(reinterpret_cast<const Table*>(Rva(0x3789600)), [&](std::uint32_t a_h, std::byte* a_r) {
				if (a_r != mine && In<bool>(a_r, 0x5C)) {
					others.emplace_back(a_h, a_r);
				}
			});
		}
		auto s = enabled ? " The player's Pip-Boy radio is on: " + Say(Receive(mine)) + "." : " The player's Pip-Boy radio is off."s;
		// Only the closest one that is really playing: silent speakers and static do not count.
		float best = NEARBY;
		Hear play;
		for (const auto& [h, r] : others) {
			const auto o = reinterpret_cast<const RE::ObjectRefHandle*>(&h)->get();
			if (!o || o.get() == a_j || o->GetParentCell() == nullptr || (a_me->GetParentCell() && a_me->GetParentCell()->IsInterior() && o->GetParentCell() != a_me->GetParentCell())) {
				continue;
			}
			const auto farAway = world::DistanceOf(a_me, o.get());
			if (farAway >= best) {
				continue;
			}
			if (auto x = Receive(r); x.play || (x.sign && !x.station.empty())) {
				best = farAway;
				play = std::move(x);
			}
		}
		return s + (play.sign ? fmt::format(FMT_STRING(" A radio is on {} m from you: {}."), std::max(1, static_cast<int>(best / 70.0F + 0.5F)), Say(play)) : " No other radio is on nearby.") + (enabled || play.sign ? " Only the player can switch a radio on or off." : "");
	}
}
