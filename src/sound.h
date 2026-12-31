#pragma once
// The link between stream.h and the game's sound. The game loads the whole file in memory and the sound card reads from there while it plays;
// proven outside the game with the same XAudio2 7. Everything runs on the game's sound thread, with the sound alive: nothing is kept for later.
#include "stream.h"
#include "world.h"

namespace sound
{
	inline std::mutex g_guard;
	inline std::shared_ptr<stream::Speech> g_currentOne;  // guarded by g_guard
	inline std::atomic<std::uint32_t> g_id{ 0xFFFFFFFF };
	// The sound the mouth goes with (lips.h): which one, the sample going out now, and when that was seen.
	inline std::atomic<std::uint32_t> g_mouthId{ 0xFFFFFFFF }, g_mouthAt{ 0 };
	inline std::atomic<std::uint64_t> g_mouthSeen{ 0 };
	inline std::array<std::array<std::uint32_t, 3>, 16> g_fileList{};  // ours, as the game numbers them
	inline std::atomic<int> g_howManyOf{ 0 };

	template <class T>
	inline T& In(void* a_p, std::size_t a_that) { return *reinterpret_cast<T*>(static_cast<std::byte*>(a_p) + a_that); }

	using Open = bool(void*);
	using Walk = bool(void*);
	inline Open* g_open = nullptr;
	inline Walk* g_walk = nullptr;

	// BSXAudio2GameSound::StartAsyncOpen. A large .wav is read from the disk bit by bit; ours come whole.
	inline bool OnOpen(void* a_s)
	{
		const auto& mine = In<std::array<std::uint32_t, 3>>(a_s, 0x48);
		const auto n = g_howManyOf.load();
		if (std::find(g_fileList.begin(), g_fileList.begin() + n, mine) == g_fileList.begin() + n) {
			return g_open(a_s);
		}
		auto& limit = In<std::uint32_t>(reinterpret_cast<void* (*)()>(world::Rva(0x1AC9A70))(), 0x1B0 + 0x40);
		const auto before = std::exchange(limit, 0x7FFFFFFFu);
		const bool r = g_open(a_s);
		limit = before;
		return r;
	}

	// BSXAudio2GameSound::Update, every few thousandths of a second.
	inline bool OnWalk(void* a_s)
	{
		if (In<std::uint32_t>(a_s, 0x90) == g_mouthId.load(std::memory_order_relaxed) && In<void*>(a_s, 0x68) && In<void*>(a_s, 0x220) && ((In<std::uint32_t>(a_s, 0x98) >> 7) & 1)) {
			g_mouthAt = reinterpret_cast<std::uint32_t (*)(const void*)>(world::Rva(0x1AFC0C0))(a_s);
			g_mouthSeen = GetTickCount64();
		}
		if (In<std::uint32_t>(a_s, 0x90) == g_id.load(std::memory_order_relaxed)) {
			std::scoped_lock l(g_guard);
			if (const auto f = g_currentOne; f && f->id == In<std::uint32_t>(a_s, 0x90) && !f->doesNotFit) {
				const auto font = In<void*>(a_s, 0x68);
				const bool play = (In<std::uint32_t>(a_s, 0x98) >> 7) & 1;
				if (font && In<void*>(a_s, 0x220) && In<std::uint8_t*>(font, 0xD0)) {
					std::scoped_lock k(f->guard);
					const auto fits = In<std::uint32_t>(font, 0xC8) / 2;
					const auto where = play ? reinterpret_cast<std::uint32_t (*)(const void*)>(world::Rva(0x1AFC0C0))(a_s) : 0u;
					// It has to be exactly what was recorded: 16-bit PCM, one channel, the right size, all in memory.
					// A position past the end is a counter that has not started yet: the next step sees it right.
					if (((In<std::uint32_t>(font, 0x0C) >> 25) & 1) || In<std::uint16_t>(font, 0x20) != 1 || In<std::uint16_t>(font, 0x2C) != 2 || fits != f->fits) {
						f->opened = { fits, In<std::uint16_t>(font, 0x20), In<std::uint16_t>(font, 0x2C), (In<std::uint32_t>(font, 0x0C) >> 25) & 1, where };
						f->doesNotFit = true;
					} else if (play && where <= fits) {
						f->alive = true;
						f->Refill(In<std::int16_t*>(font, 0xD0), f->Room(), where);
					}
				}
			}
		}
		return g_walk(a_s);
	}

	// a_fileList: paths from Sound.
	// false = another mod already touched it; whole sentences stay.
	inline bool Install(const std::vector<std::string>& a_fileList)
	{
		constexpr std::uintptr_t TABLE = 0x2E09EE8;
		const auto open = reinterpret_cast<std::uintptr_t*>(world::Rva(TABLE + 0x30)), walk = reinterpret_cast<std::uintptr_t*>(world::Rva(TABLE + 0x68));
		if (*open != world::Rva(0x1AFB020) || *walk != world::Rva(0x1AFBB60)) {
			return false;
		}
		for (const auto& a : a_fileList) {
			if (g_howManyOf < static_cast<int>(g_fileList.size())) {
				reinterpret_cast<void* (*)(void*, const char*)>(world::Rva(0x1B6F0E0))(g_fileList[static_cast<std::size_t>(g_howManyOf)].data(), a.c_str());
				++g_howManyOf;
			}
		}
		g_open = reinterpret_cast<Open*>(*open);
		g_walk = reinterpret_cast<Walk*>(*walk);
		REL::safe_write(reinterpret_cast<std::uintptr_t>(open), reinterpret_cast<std::uintptr_t>(&OnOpen));
		REL::safe_write(reinterpret_cast<std::uintptr_t>(walk), reinterpret_cast<std::uintptr_t>(&OnWalk));
		return true;
	}

	inline void Begin(const std::shared_ptr<stream::Speech>& a_f, std::uint32_t a_id)
	{
		std::scoped_lock l(g_guard);
		a_f->id = a_id;
		g_currentOne = a_f;
		g_id = a_id;
	}
	// On the main thread. The rest of the file is silence: the sound stops here.
	inline void FinishNow(const std::shared_ptr<stream::Speech>& a_f, std::uint32_t a_id, std::uint16_t a_ms)
	{
		struct
		{
			std::uint32_t id;
			bool right{ false };
			std::uint8_t stateOf{ 0 };
		} s{ a_id };
		{
			std::scoped_lock l(g_guard);
			if (g_currentOne == a_f && g_id == a_id) {
				g_id = 0xFFFFFFFF;
				g_currentOne.reset();
			}
		}
		if (s.id != 0xFFFFFFFF) {
			reinterpret_cast<bool (*)(void*, std::uint16_t)>(world::Rva(0x1AC8A60))(&s, a_ms);
		}
	}
}
