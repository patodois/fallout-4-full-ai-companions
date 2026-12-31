#pragma once
// The words of a line straight from the plugin file. The game only keeps in memory the lines of quests that are running, and many of a companion's
// best recordings belong to quests that are over or have not started. Files only, without the game in here: tested in test.cpp.
#include "util.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace plugin_text
{
	using Key = std::pair<std::uint32_t, int>;  // the line inside the plugin, and which of its sentences

	// A file open for reading a piece at a time: Fallout4.esm has more than 300 MB, and almost all of it is skipped.
	class Mapped
	{
	public:
		explicit Mapped(const std::filesystem::path& a_p)
		{
			file = CreateFileW(a_p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, nullptr);
			LARGE_INTEGER n{};
			if (file != INVALID_HANDLE_VALUE && GetFileSizeEx(file, &n) && n.QuadPart > 0) {
				map = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
				start = map ? static_cast<const char*>(MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0)) : nullptr;
				size = start ? static_cast<std::size_t>(n.QuadPart) : 0;
			}
		}
		~Mapped()
		{
			if (start) {
				UnmapViewOfFile(start);
			}
			if (map) {
				CloseHandle(map);
			}
			if (file != INVALID_HANDLE_VALUE) {
				CloseHandle(file);
			}
		}
		Mapped(const Mapped&) = delete;
		Mapped& operator=(const Mapped&) = delete;
		std::string_view All() const { return { start, size }; }

	private:
		HANDLE file{ INVALID_HANDLE_VALUE }, map{ nullptr };
		const char* start{ nullptr };
		std::size_t size{ 0 };
	};

	inline std::uint32_t U4(std::string_view b, std::size_t i)
	{
		std::uint32_t v = 0;
		if (i + 4 <= b.size()) {
			std::memcpy(&v, b.data() + i, 4);
		}
		return v;
	}
	inline std::uint16_t U2(std::string_view b, std::size_t i)
	{
		std::uint16_t v = 0;
		if (i + 2 <= b.size()) {
			std::memcpy(&v, b.data() + i, 2);
		}
		return v;
	}
	// a_do(name, content) for each field of a record.
	template <class F>
	void Fields(std::string_view a_b, F&& a_do)
	{
		std::size_t large = 0;
		for (std::size_t i = 0; i + 6 <= a_b.size();) {
			const auto name = a_b.substr(i, 4);
			std::size_t n = U2(a_b, i + 4);
			i += 6;
			if (name == "XXXX") {
				large = U4(a_b, i);
				i += n;
				continue;
			}
			n = std::min(large ? std::exchange(large, 0) : n, a_b.size() - i);
			a_do(name, a_b.substr(i, n));
			i += n;
		}
	}

	// a_wanted: which lines. a_strings: returns the table of texts of the plugin ("Fallout4", without the extension), or empty.
	inline std::map<Key, std::string> Read(std::string_view a_plugin, const std::vector<Key>& a_wanted, const std::function<std::string()>& a_strings)
	{
		std::map<Key, std::string> r;
		if (a_plugin.size() < 24 || a_plugin.substr(0, 4) != "TES4") {
			return r;
		}
		std::map<std::uint32_t, std::vector<int>> wanted;
		for (const auto& [ref, number] : a_wanted) {
			wanted[ref].push_back(number);
		}
		const bool table = (U4(a_plugin, 8) & 0x80) != 0;
		std::uint32_t masters = 0;
		Fields(a_plugin.substr(24, U4(a_plugin, 4)), [&](std::string_view k, std::string_view) { masters += k == "MAST"; });
		std::map<Key, std::uint32_t> numbers;
		for (std::size_t i = 24 + std::size_t(U4(a_plugin, 4)); i + 24 <= a_plugin.size() && !wanted.empty();) {
			const auto kind = a_plugin.substr(i, 4);
			const std::size_t n = U4(a_plugin, i + 4);
			if (kind == "GRUP") {
				// Only the group of the quests has lines; inside it everything is walked.
				if (n < 24) {
					break;
				}
				i += U4(a_plugin, i + 12) == 0 && a_plugin.substr(i + 8, 4) != "QUST" ? n : 24;
				continue;
			}
			const auto form = U4(a_plugin, i + 12);
			if (kind == "INFO" && form >> 24 == masters && !(U4(a_plugin, i + 8) & 0x40000)) {  // the game's own lines are never packed
				if (const auto w = wanted.find(form & 0xFFFFFF); w != wanted.end()) {
					int number = 0;
					Fields(a_plugin.substr(i + 24, n), [&](std::string_view k, std::string_view v) {
						if (k == "TRDA" && v.size() > 4) {
							number = static_cast<unsigned char>(v[4]);
						} else if (k == "NAM1" && number) {
							if (std::find(w->second.begin(), w->second.end(), number) != w->second.end()) {
								if (table) {
									numbers[{ w->first, number }] = U4(v, 0);
								} else {
									r[{ w->first, number }] = std::string(v.substr(0, v.find('\0')));
								}
							}
							number = 0;
						}
					});
					wanted.erase(w);
				}
			}
			i += 24 + n;
		}
		if (numbers.empty()) {
			return r;
		}
		const auto t = a_strings();
		const std::size_t howMany = U4(t, 0), texts = 8 + 8 * howMany;
		if (t.size() < texts) {
			return r;
		}
		std::map<std::uint32_t, std::vector<Key>> who;
		for (const auto& [k, number] : numbers) {
			who[number].push_back(k);
		}
		for (std::size_t k = 0; k < howMany; ++k) {
			if (const auto w = who.find(U4(t, 8 + 8 * k)); w != who.end()) {
				const auto place = texts + U4(t, 12 + 8 * k);
				if (place + 4 > t.size()) {
					continue;
				}
				const auto text = std::string_view(t).substr(place + 4, U4(t, place));
				for (const auto& x : w->second) {
					r[x] = std::string(text.substr(0, text.find('\0')));
				}
			}
		}
		return r;
	}
}
