#pragma once
// Gestures and expressions: each race has its own set, read from gestures/*.txt. The model only receives what that body has.
// All on the main thread, except List().
#include "gestures.h"
#include "world.h"

#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>

class Body
{
public:
	static inline std::function<std::uint32_t(std::uint32_t, const std::string&)> form;  // number and plugin -> number in this load order

	static void LoadAll(const std::filesystem::path& a_folder)
	{
		std::error_code ec;
		std::vector<std::filesystem::path> v;
		for (const auto& e : std::filesystem::directory_iterator(a_folder, ec)) {
			if (e.path().extension() == ".txt") {
				v.push_back(e.path());
			}
		}
		std::sort(v.begin(), v.end());
		for (const auto& p : v) {
			std::ifstream f(p);
			gestures::Read(f, everyone);
		}
		logger::info("gestures: {} sets from {} files", everyone.size(), v.size());
	}

	// The body of now (it changes with the robot workbench and with power armor).
	static void Dress(const RE::Actor* a_it)
	{
		const gestures::SetOf *c = nullptr, *r = nullptr;
		bool hasFace = false;
		if (const auto race = a_it ? a_it->race : nullptr) {
			const auto pathTo = gestures::Cleaned(race->skeletonModel[0].model.c_str() ? race->skeletonModel[0].model.c_str() : "");
			for (const auto& x : everyone) {
				if (x.name == "faces") {
					r = &x;
				} else if (std::any_of(x.races.begin(), x.races.end(), [&](const gestures::Piece& p) { return form(p.number, p.file) == race->GetFormID(); })) {
					c = &x;
					break;
				} else if (!c && !x.body.empty() && pathTo.find(x.body) != pathTo.npos) {
					c = &x;
				}
			}
			hasFace = (race->data.flags & 2) != 0 && pathTo.find("actors\\character\\") != pathTo.npos;  // FaceGen Head
			for (const auto& x : everyone) {
				r = x.name == "faces" ? &x : r;
			}
		}
		const auto join = [](const gestures::SetOf* a_c) {
			std::string s;
			for (const auto& g : a_c ? a_c->gestures : std::vector<gestures::Gesture>{}) {
				if (std::all_of(g.pieces.begin(), g.pieces.end(), [](const gestures::Piece& p) { return form(p.number, p.file) != 0; })) {
					s += (s.empty() ? "" : ", ") + g.name;
				}
			}
			return s;
		};
		// The name of the voice type the game uses on them now: whoever changes body changes voice.
		std::string v;
		if (const auto t = a_it ? reinterpret_cast<const RE::BGSVoiceType* (*)(const RE::TESObjectREFR*)>(world::Rva(0x3EE420))(a_it) : nullptr) {
			for (const char l : std::string_view(t->formEditorID.c_str() ? t->formEditorID.c_str() : "")) {
				v += static_cast<char>(l >= 'A' && l <= 'Z' ? l + 32 : l);
			}
		}
		std::scoped_lock l(guard);
		if (v != voice) {
			voice = v;
			logger::info("voice in the game: {}", voice);
		}
		const auto before = body;
		body = c;
		faces = hasFace ? r : nullptr;
		list = "\nBody.emotes=" + join(body) + "\nBody.faces=" + join(faces);
		if (body != before) {
			logger::info("gestures: body '{}'{}", body ? body->name : "none", faces ? " with a face" : "");
		}
	}

	static std::string List()
	{
		std::scoped_lock l(guard);
		return list;
	}
	static std::string Voice()
	{
		std::scoped_lock l(guard);
		return "\nVoice.body=" + voice;
	}

	static const gestures::Gesture* Find(const std::string& a_called) { return Find(body, a_called); }

	static bool Build(RE::Actor* a_it, const gestures::Piece& a_p)
	{
		const auto i = world::Form<RE::TESIdleForm>(form(a_p.number, a_p.file));
		// SetupSpecialIdle with action 0x35, like the scripts' PlayIdle. Without the conditions of the idle: those belong to the game's automatic choice.
		return i && a_it->currentProcess && reinterpret_cast<bool (*)(void*, RE::Actor*, int, RE::TESIdleForm*, bool, RE::TESObjectREFR*)>(world::Rva(0xE35510))(a_it->currentProcess, a_it, 0x35, i, false, nullptr);
	}

	// Empty = the usual face.
	static bool Face(RE::Actor* a_it, const std::string& a_called)
	{
		const auto g = a_called.empty() ? nullptr : Find(faces, a_called);
		const auto k = g ? world::Form<RE::BGSKeyword>(form(g->pieces[0].number, g->pieces[0].file)) : nullptr;
		if (!a_called.empty() && !k) {
			return false;
		}
		reinterpret_cast<void (*)(RE::Actor*, RE::BGSKeyword*)>(world::Rva(0xDB93B0))(a_it, k);
		return true;
	}

private:
	static const gestures::Gesture* Find(const gestures::SetOf* a_c, const std::string& a_called)
	{
		for (const auto& g : a_c ? a_c->gestures : blank) {
			if (g.name == a_called) {
				return &g;
			}
		}
		return nullptr;
	}
	static inline const std::vector<gestures::Gesture> blank;
	static inline std::vector<gestures::SetOf> everyone;  // only changes when the game loads
	static inline const gestures::SetOf *body{ nullptr }, *faces{ nullptr };
	static inline std::mutex guard;
	static inline std::string list;
	static inline std::string voice;
};
