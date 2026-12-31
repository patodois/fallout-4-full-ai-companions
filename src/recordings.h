#pragma once
// A line of the game by its number: the text in the installed language and the sound as the game keeps it. The game puts both together the same way as
// to say the line; nothing is said. Main thread only. Addresses: Fallout 4 1.10.163.
#include "remarks.h"
#include "recipe.h"
#include "plugin_text.h"

namespace recordings
{
	struct RawOne
	{
		std::string spoken;
		std::vector<std::string> sounds;  // one per voice of the recipe; empty = the game does not have it
	};

	// The table with the texts of a plugin, in the language of the game. Empty = the plugin carries its own.
	inline std::string Texts(const std::string& a_file)
	{
		std::string language = "en";
		if (const auto all = RE::INISettingCollection::GetSingleton()) {
			for (const auto s : all->settings) {
				if (s && Recipe::Lowercase(std::string(s->GetKey())) == "slanguage:general") {
					language = s->GetString();
				}
			}
		}
		return remarks::File("Strings\\" + a_file.substr(0, a_file.rfind('.')) + "_" + language + ".ilstrings", 64 * 1024 * 1024);
	}

	// The game only has in memory the lines of the quests that are running. The sound of any other is asked for by its path, and the words come
	// from the plugin file (plugin_text.h).
	inline std::vector<std::string> SoundsOnly(const Recipe::Line& a_l, const Recipe& a_r)
	{
		std::vector<std::string> r;
		for (const auto& v : a_r.voices) {
			const auto p = Recipe::PathTo(a_r.file, v, a_l);
			r.push_back(p.empty() ? std::string{} : remarks::Recording(p));
		}
		return r;
	}

	inline RawOne PickUp(std::uint32_t a_form, const Recipe::Line& a_l, const Recipe& a_r, RE::Actor* a_whom)
	{
		RawOne r;
		const auto f = RE::TESForm::GetFormByID(a_form);
		const auto info = f && f->Is(RE::ENUM_FORM_ID::kINFO) ? static_cast<RE::TESTopicInfo*>(f) : nullptr;
		const auto theme = info ? info->parentTopic : nullptr;
		if (!theme || !theme->ownerQuest) {
			return r;
		}
		alignas(remarks::Item) std::byte b[0x40]{};
		reinterpret_cast<void* (*)(void*, RE::TESQuest*, RE::TESTopic*, RE::TESTopicInfo*, RE::TESObjectREFR*)>(world::Rva(0xCA0820))(b, theme->ownerQuest, theme, info, a_whom);
		const auto& item = *reinterpret_cast<const remarks::Item*>(b);
		std::string sound;
		int order = 0;
		for (const auto x : item.answers) {
			++order;
			const std::string s(x && x->sound.c_str() ? x->sound.c_str() : "");
			// Without a path, whoever talks does not exist in the game yet: the order of the sentences counts.
			if (x && (s.empty() ? order : Recipe::Number(s)) == a_l.number) {
				sound = s;
				r.spoken = Recipe::Text(x->text.c_str() ? x->text.c_str() : "");
			}
		}
		for (const auto x : item.answers) {
			if (x) {
				reinterpret_cast<void (*)(void*)>(world::Rva(0xCA1740))(x);
				RE::free(x);
			}
		}
		reinterpret_cast<void (*)(void*)>(world::Rva(0xCA16E0))(b);
		if (r.spoken.empty()) {
			return r;
		}
		const auto voices = a_r.voices.empty() ? std::vector<std::string>{ {} } : a_r.voices;
		for (const auto& v : voices) {
			const auto p = sound.empty() ? Recipe::PathTo(a_r.file, v, a_l) : Recipe::InTheVoice(sound, v);
			r.sounds.push_back(p.empty() ? std::string{} : remarks::Recording(p));
		}
		return r;
	}
}
