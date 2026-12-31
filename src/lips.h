#pragma once
// The mouth of whoever is talking follows the voice that is being made. The game asks each face, on every frame, for the mouth of its lip file
// (BSFaceGenAnimationData::UpdateMorphsFromLip); our lines have no such file, so the answer for that one face comes from the sound (mouth.h).
// The game's own table turns the mouth shapes into the face, so men, women and any face mod keep theirs. Addresses: Fallout 4 1.10.163.
#include "mouth.h"
#include "sound.h"
#include "util.h"

#include <memory>
#include <optional>

namespace lips
{
	inline mouth::Net g_net;
	inline std::atomic<bool> g_on{ true };  // in the MCM
	inline std::atomic<void*> g_face{ nullptr };  // only compared, never read through
	inline std::mutex g_guard;
	struct Line
	{
		std::shared_ptr<stream::Speech> come;  // still arriving
		std::shared_ptr<const util::Wav> whole;
		std::optional<mouth::Follower> follower;
		mouth::Weights last{};
	};
	inline Line g_line;  // guarded by g_guard

	inline void* FaceOf(const RE::Actor* a_it)
	{
		const auto m = a_it && a_it->currentProcess ? a_it->currentProcess->middleHigh : nullptr;
		return m ? static_cast<void*>(m->faceAnimationData) : nullptr;
	}

	// How open the mouth is, from 0 to 1, by how long ago the sound was last seen playing.
	inline float Fade(std::uint64_t a_ago) { return a_ago <= 120 ? 1.0F : std::max(0.0F, 1.0F - static_cast<float>(a_ago - 120) / 150.0F); }

	inline std::optional<mouth::Weights> Now()
	{
		std::scoped_lock l(g_guard);
		auto& e = g_line;
		const auto seen = sound::g_mouthSeen.load();
		if (!e.follower || !seen) {
			return {};
		}
		const auto ago = GetTickCount64() - seen;
		const float open = Fade(ago);
		if (open <= 0.0F) {
			return {};
		}
		if (ago <= 120) {
			const std::size_t at = sound::g_mouthAt;
			const auto copy = [](const std::vector<std::int16_t>& a_from, std::ptrdiff_t a_first, std::vector<float>& a_out) {
				int top = 0;
				for (std::size_t k = 0; k < a_out.size(); ++k) {
					const auto i = a_first + static_cast<std::ptrdiff_t>(k);
					const int v = i >= 0 && i < static_cast<std::ptrdiff_t>(a_from.size()) ? a_from[static_cast<std::size_t>(i)] : 0;
					top = std::max(top, std::abs(v));
					a_out[k] = static_cast<float>(v) / 32768.0F;
				}
				return static_cast<float>(top) / 32768.0F;
			};
			if (const auto f = e.come) {
				std::size_t has = 0, now = 0;
				bool whole = false;
				{
					std::scoped_lock k(f->guard);
					has = f->sound.size();
					whole = f->finishAt;
					// What is going out now, counted in the whole sentence: the file has silence where the voice was late.
					now = f->readSoFar + at > f->written ? f->readSoFar + at - f->written : 0;
				}
				e.last = e.follower->At(g_net, static_cast<double>(now) / f->rate, has, whole, [&](std::ptrdiff_t a_first, std::vector<float>& a_out) {
					std::scoped_lock k(f->guard);
					return copy(f->sound, a_first, a_out);
				});
			} else if (e.whole) {
				const auto& s = e.whole->samples;
				e.last = e.follower->At(g_net, static_cast<double>(at) / e.whole->rate, s.size(), true, [&](std::ptrdiff_t a_first, std::vector<float>& a_out) { return copy(s, a_first, a_out); });
			}
		}
		auto r = e.last;
		for (auto& v : r) {
			v *= open;
		}
		return r;
	}

	using Update = bool(void*, float);
	inline Update* g_original = nullptr;
	inline bool OnUpdate(void* a_face, float a_step)
	{
		const bool his = g_original(a_face, a_step);
		if (!g_on || a_face != g_face.load(std::memory_order_relaxed)) {
			return his;
		}
		const auto w = Now();
		if (!w) {
			return his;
		}
		const auto b = static_cast<std::byte*>(a_face);
		reinterpret_cast<void (*)(const float*, float*, std::uint32_t, std::int32_t)>(world::Rva(0x1D7370))(w->data(), reinterpret_cast<float*>(b + 0xF0), 54, *reinterpret_cast<const std::int32_t*>(b + 0x2DC));
		return true;
	}

	// Main thread, when the line starts. Robots have no such face, and nothing happens.
	inline void Begin(const RE::Actor* a_it, std::uint32_t a_id, std::shared_ptr<stream::Speech> a_come, std::shared_ptr<const util::Wav> a_whole)
	{
		const auto face = FaceOf(a_it);
		const auto rate = a_come ? a_come->rate : a_whole ? a_whole->rate : 0u;
		std::scoped_lock l(g_guard);
		sound::g_mouthId = 0xFFFFFFFF;
		sound::g_mouthSeen = 0;
		if (!face || !rate || !g_net.hidden) {
			g_face = nullptr;
			g_line = {};
			return;
		}
		if (!a_come || g_line.come != a_come) {  // a long line goes on in another file with the same sound
			g_line = {};
			g_line.follower.emplace(rate);
			if (!g_line.follower->Works()) {
				g_line.follower.reset();
			}
		}
		g_line.come = std::move(a_come);
		g_line.whole = std::move(a_whole);
		g_face = face;
		sound::g_mouthId = a_id;
	}

	// false = no numbers, or another mod already touched it: the mouth stays closed, as before.
	inline bool Install(std::string_view a_numbers)
	{
		const auto p = world::Rva(0x668B28);
		if (!g_net.Load(a_numbers) || *reinterpret_cast<const std::uint8_t*>(p) != 0xE8 || p + 5 + *reinterpret_cast<const std::int32_t*>(p + 1) != world::Rva(0x667E50)) {
			g_net = {};
			return false;
		}
		g_original = reinterpret_cast<Update*>(world::Rva(0x667E50));
		F4SE::GetTrampoline().write_call<5>(p, &OnUpdate);
		return true;
	}
}
