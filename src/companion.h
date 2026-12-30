#pragma once
// A companion is a folder of text in F4SE\Plugins\FullAICompanions\companions\<id>\: companion.ini and profile.txt.
// Read by the plugin (who it is in the game) and by the program (profile). Without the game in here: tested in test.cpp.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include <Windows.h>

#include "common/pieces.h"
#include "lock.h"

struct Companion
{
	std::string id;         // name of the folder
	std::string name;       // how it appears in the messages
	std::string file;    // plugin that brings the character, for example Fallout4.esm
	std::uint32_t ref{ 0 }; // number of the reference inside that plugin
	std::string he, she;   // what they call the player; empty = the profile decides
	std::vector<std::string> names;  // what the player may call them: the name, and what alsoCalled adds
	std::string giftFile;       // where the list of what they give the player from time to time comes from...
	std::uint32_t gift{ 0 };       // ...and its number; 0 = gives nothing
	bool speech{ true };                 // speech=no: an animal. No voice and no subtitle; answers only with gestures and orders
	bool knowsSecrets{ false };          // knowsSecrets=yes: someone from the Institute, for whom it is no mystery
	int locks{ -1 }, terminals{ -1 };  // locks= and terminals=: -1 = whatever the game allows, 0 = does not know how, 1 to 4 = up to which level
	std::vector<std::uint32_t> keep;  // lines of the game that announce something real: never replaced

	static bool ValidId(std::string_view a_id) { return util::ValidId(a_id); }

	// Empty = right; otherwise the reason in English, for the log of whoever is making a companion.
	static std::string Read(const std::filesystem::path& a_folder, Companion& a_c)
	{
		const auto ini = (a_folder / "companion.ini").wstring();
		const auto read = [&](const wchar_t* k) {
			wchar_t b[1024]{};
			GetPrivateProfileStringW(L"Companion", k, L"", b, 1024, ini.c_str());
			std::string s;
			for (const wchar_t* p = b; *p; ++p) {
				s += *p < 0x80 ? static_cast<char>(*p) : '?';
			}
			return s;
		};
		std::error_code ec;
		for (const wchar_t c : a_folder.filename().wstring()) {
			a_c.id += c < 0x80 ? static_cast<char>(c) : '?';
		}
		if (!ValidId(a_c.id)) {
			return "folder name must use only a-z, 0-9, - and _";
		}
		if (!std::filesystem::exists(ini, ec)) {
			return "companion.ini is missing";
		}
		if (!std::filesystem::exists(a_folder / "profile.txt", ec)) {
			return "profile.txt is missing";
		}
		a_c.name = read(L"name");
		a_c.file = read(L"plugin");
		a_c.he = read(L"addressMale");
		a_c.she = read(L"addressFemale");
		a_c.names = { a_c.name };
		std::istringstream also(read(L"alsoCalled"));
		for (std::string one; std::getline(also, one, ',');) {
			if (const auto a = one.find_first_not_of(' '); a != one.npos) {
				a_c.names.push_back(one.substr(a, one.find_last_not_of(' ') - a + 1));
			}
		}
		a_c.speech = read(L"speech") != "no";
		a_c.knowsSecrets = read(L"knowsSecrets") == "yes";
		for (const auto& [key, where] : { std::pair{ L"locks", &a_c.locks }, std::pair{ L"terminals", &a_c.terminals } }) {
			const auto n = lockOf::Read(read(key));
			if (!n) {
				return "locks and terminals take game, no, novice, advanced, expert or master";
			}
			*where = *n;
		}
		const auto keep = read(L"keepLines");
		for (const char* p = keep.c_str(); *p;) {
			char* f = nullptr;
			if (const auto n = static_cast<std::uint32_t>(std::strtoul(p, &f, 16)); f != p && n) {
				a_c.keep.push_back(n);
			}
			p = f != p ? f : p + 1;
		}
		const auto gift = read(L"gift");
		if (const auto b = gift.find('|'); b != gift.npos) {
			a_c.giftFile = gift.substr(0, b);
			a_c.gift = static_cast<std::uint32_t>(std::strtoul(gift.c_str() + b + 1, nullptr, 16));
		}
		const auto r = read(L"reference");
		char* finishAt = nullptr;
		a_c.ref = static_cast<std::uint32_t>(std::strtoul(r.c_str(), &finishAt, 16));
		if (a_c.name.empty() || a_c.file.empty()) {
			return "name and plugin are required";
		}
		if (r.empty() || *finishAt || !a_c.ref) {
			return "reference must be a hexadecimal form ID, for example 01CA7D";
		}
		return {};
	}

	static std::vector<std::filesystem::path> Folders(const std::filesystem::path& a_root)
	{
		std::vector<std::filesystem::path> r;
		std::error_code ec;
		for (const auto& d : std::filesystem::directory_iterator(a_root, ec)) {
			if (d.is_directory(ec)) {
				r.push_back(d.path());
			}
		}
		std::sort(r.begin(), r.end());
		return r;
	}
};
