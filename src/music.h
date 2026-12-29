#pragma once
// The name of the radio's songs. The game does not keep titles: they are in the name of the sound file, inside the plugin that brings the
// song (the game's or a mod's). Nothing of the game here, so it can be tested outside it.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace music
{
	inline std::string Low(std::string_view a_t)
	{
		std::string s(a_t);
		std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(c < 0x80 ? std::tolower(c) : c); });
		return s;
	}

	// "MUS_Radio_Diamond_SkeeterDavis_TheEndOfTheWorld" -> "Skeeter Davis, The End Of The World".
	// "-" = it is not music (beeps, static, effects). Empty = a song with no name.
	inline std::string Title(std::string_view a_file)
	{
		auto t = a_file.substr(a_file.find_last_of("\\/") + 1);
		t = t.substr(0, t.find_last_of('.'));
		std::vector<std::string> p;
		for (std::size_t i = 0; i <= t.size();) {
			const auto f = (std::min)(t.find('_', i), t.size());
			if (f > i) {
				p.emplace_back(t.substr(i, f - i));
			}
			i = f + 1;
		}
		if (p.empty()) {
			return "-";
		}
		for (const auto* x : { "ui", "qst", "voc", "npc", "amb", "obj", "wpn", "drs", "fx", "itm", "xxx" }) {
			if (Low(p[0]) == x) {
				return "-";
			}
		}
		if (Low(p[0]) == "mus") {
			// Folder names of the game itself, which are not part of the title.
			std::erase_if(p, [](const std::string& a) {
				const auto b = Low(a);
				for (const auto* x : { "mus", "radio", "diamond", "institute", "patriotic", "minutemen", "easycitydowns", "rabbit", "mono", "lp", "test" }) {
					if (b == x) {
						return true;
					}
				}
				return b.size() == 1 || b.starts_with("test0") || std::all_of(b.begin(), b.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
			});
			if (!p.empty() && Low(p[0]) == "jingle") {
				return "-";
			}
		}
		std::string s;
		for (const auto& a : p) {
			s += s.empty() ? "" : ", ";
			for (std::size_t i = 0; i < a.size(); ++i) {
				const auto e = [&](std::size_t k, auto f) { return k < a.size() && f(static_cast<unsigned char>(a[k])) != 0; };
				const auto uppercase = [](unsigned char c) { return c < 0x80 && std::isupper(c); };
				const auto lowercase = [](unsigned char c) { return c < 0x80 && std::islower(c); };
				const auto number = [](unsigned char c) { return c < 0x80 && std::isdigit(c); };
				if (i && e(i, uppercase) && (e(i - 1, lowercase) || e(i - 1, number) || (e(i - 1, uppercase) && e(i + 1, lowercase)))) {
					s += ' ';
				}
				s += static_cast<unsigned char>(a[i]) < 0x20 ? ' ' : a[i];
			}
		}
		return s.substr(0, 90);
	}

	// (plugin of origin, number of the sound in it) -> title, for all the sounds this plugin brings or changes.
	using Names = std::map<std::pair<std::string, std::uint32_t>, std::string>;
	inline void Read(const std::filesystem::path& a_plugin, Names& a_v)
	{
		std::ifstream f(a_plugin, std::ios::binary);
		const auto u32 = [](const char* p) { std::uint32_t v; std::memcpy(&v, p, 4); return v; };
		// Fields of a record: 4 letters, 2 bytes of size, data.
		const auto field = [](const std::string& a_b, std::string_view a_called, auto a_build) {
			for (std::size_t i = 0; i + 6 <= a_b.size();) {
				std::uint16_t n;
				std::memcpy(&n, a_b.data() + i + 4, 2);
				if (i + 6 + n > a_b.size()) {
					return;
				}
				if (a_b.compare(i, 4, a_called) == 0 && !a_build(std::string(a_b.data() + i + 6, strnlen(a_b.data() + i + 6, n)))) {
					return;
				}
				i += 6 + n;
			}
		};
		char c[24];
		if (!f.read(c, 24) || std::memcmp(c, "TES4", 4) != 0 || u32(c + 4) > (1U << 24)) {
			return;
		}
		std::string b(u32(c + 4), '\0');
		f.read(b.data(), static_cast<std::streamsize>(b.size()));
		std::vector<std::string> masters;
		field(b, "MAST", [&](std::string m) { masters.push_back(Low(m)); return true; });
		masters.push_back(Low(a_plugin.filename().string()));
		while (f.read(c, 24) && std::memcmp(c, "GRUP", 4) == 0 && u32(c + 4) >= 24) {
			const auto n = u32(c + 4) - 24;
			if (std::memcmp(c + 8, "SNDR", 4) != 0) {
				f.seekg(n, std::ios::cur);
				continue;
			}
			std::string g(n, '\0');
			if (n > (1U << 27) || !f.read(g.data(), n)) {
				return;
			}
			for (std::size_t i = 0; i + 24 <= g.size();) {
				const auto sizeOf = u32(g.data() + i + 4), id = u32(g.data() + i + 12);
				if (sizeOf > g.size() - i - 24) {
					return;
				}
				if (g.compare(i, 4, "SNDR") == 0 && !(u32(g.data() + i + 8) & 0x40000)) {
					field(g.substr(i + 24, sizeOf), "ANAM", [&](std::string a) {
						a_v[{ masters[std::min<std::size_t>(id >> 24, masters.size() - 1)], id & 0xFFFFFF }] = Title(a);
						return false;
					});
				}
				i += 24 + sizeOf;
			}
			return;
		}
	}
}
