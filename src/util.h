#pragma once
// Pieces without the game: volume and pauses of the voice, what each one heard, the MCM key. Tested outside it in test.cpp.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "common/pieces.h"

namespace util
{
	inline void Volume(Wav& a_w, float a_v)
	{
		for (auto& s : a_w.samples) {
			s = static_cast<std::int16_t>(std::clamp(static_cast<float>(s) * a_v, -32768.0F, 32767.0F));
		}
	}

	// Pauses: the voice model stops twice as long as the actor does. Only the silence shrinks; the voice passes as it came.
	// a_p = how much is left of what goes over 0.15 s (1 = all). Also takes out the click the model sometimes leaves in the last 46 ms.
	inline void Pauses(Wav& a_w, float a_p)
	{
		auto& x = a_w.samples;
		const std::size_t q = a_w.rate / 100;  // 10 ms blocks
		if (!q || x.size() < q * 30) {
			return;
		}
		const auto strength = [&](std::size_t origin, std::size_t until) {
			double s = 0;
			for (std::size_t i = origin; i < until; ++i) {
				s += static_cast<double>(x[i]) * x[i];
			}
			return std::sqrt(s / static_cast<double>(until - origin));
		};
		std::vector<double> f;
		for (std::size_t i = 0; i + q <= x.size(); i += q) {
			f.push_back(strength(i, i + q));
		}
		auto o = f;
		std::sort(o.begin(), o.end());
		const double ground = o[o.size() * 95 / 100] * 0.025;  // 32 dB below the voice
		const std::size_t tail = a_w.rate * 46 / 1000, finishAt = x.size() - tail, before = finishAt - 2 * tail;
		if (const double a = strength(before, finishAt); a < ground && strength(finishAt, x.size()) > 3 * a) {
			x.resize(finishAt);
			f.resize(x.size() / q);
		}
		if (a_p >= 1) {
			return;
		}
		const std::size_t shortOne = 15 * q;
		std::vector<std::int16_t> s;
		s.reserve(x.size());
		std::size_t done = 0;
		for (std::size_t i = 0; i < f.size();) {
			std::size_t j = i;
			while (j < f.size() && f[j] < ground) {
				++j;
			}
			const std::size_t n = (j - i) * q;
			if (n > shortOne) {
				const auto stay = shortOne + static_cast<std::size_t>(static_cast<float>(n - shortOne) * (std::max)(a_p, 0.0F));
				// Cuts in the middle of the silence and joins in 10 ms.
				const std::size_t a = i * q + stay / 2, b = a + (n - stay);
				if (b > a) {
					s.insert(s.end(), x.begin() + static_cast<std::ptrdiff_t>(done), x.begin() + static_cast<std::ptrdiff_t>(a));
					for (std::size_t k = 0; k < q; ++k) {
						const float g = static_cast<float>(k) / static_cast<float>(q);
						s.push_back(static_cast<std::int16_t>(static_cast<float>(x[a + k]) * (1 - g) + static_cast<float>(x[b + k]) * g));
					}
					done = b + q;
				}
			}
			i = (std::max)(j, i + 1);
		}
		s.insert(s.end(), x.begin() + static_cast<std::ptrdiff_t>(done), x.end());
		x = std::move(s);
	}

	// ------------------------------------------------------------ memory in the save: "session\ncodsworth=12\n"
	inline bool ReadSave(const std::string& a_t, std::string& a_session, std::map<std::string, std::uint32_t>& a_remember)
	{
		std::istringstream f(a_t);
		if (!std::getline(f, a_session) || !ValidName(a_session)) {
			return false;
		}
		for (std::string l; std::getline(f, l);) {
			const auto i = l.find('=');
			if (i == std::string::npos || !ValidName(std::string_view(l).substr(0, i))) {
				return false;
			}
			a_remember[l.substr(0, i)] = static_cast<std::uint32_t>(std::strtoul(l.c_str() + i + 1, nullptr, 10));
		}
		return true;
	}

	// The lines of the game a companion heard since the last conversation. They go along with the player's next line and only leave
	// here when the program confirms it kept them. The save takes everything, so each save has its own.
	// As the game itself keeps it: month from 1 to 12 and year without the 2000.
	inline std::string Data(float a_year, float a_month, float a_day)
	{
		constexpr const char* months[]{ "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
		return std::string(months[(static_cast<int>(a_month) % 12 + 11) % 12]) + " " + std::to_string(static_cast<int>(a_day)) + ", " + std::to_string(2000 + static_cast<int>(a_year));
	}
	// The full hour: nobody goes around telling the minutes.
	inline std::string Hour(float a_h)
	{
		const int h = std::max(0, static_cast<int>(a_h)) % 24;
		return std::to_string(h % 12 ? h % 12 : 12) + (h < 12 ? " AM" : " PM");
	}

	struct Heard
	{
		std::vector<std::string> newOnes, sent;
		std::string when;  // what the last line in parentheses said

		static void Trim(std::vector<std::string>& a_v, std::size_t a_lines = 60, std::size_t a_letters = 6000)
		{
			std::size_t n = 0, i = a_v.size();
			while (i > 0 && a_v.size() - i < a_lines && n + a_v[i - 1].size() <= a_letters) {
				n += a_v[--i].size() + 1;
			}
			a_v.erase(a_v.begin(), a_v.begin() + static_cast<std::ptrdiff_t>(i));
		}
		// When and where only go in when they change.
		bool Put(const std::string& a_called, std::string a_content, const std::string& a_when)
		{
			for (auto& c : a_content) {
				c = static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
			}
			auto l = a_called + ": " + a_content.substr(0, 400);
			if (std::find(newOnes.end() - static_cast<std::ptrdiff_t>(std::min<std::size_t>(newOnes.size(), 20)), newOnes.end(), l) != newOnes.end()) {
				return false;  // the same extra repeating the same sentence
			}
			if (newOnes.empty() || when != a_when) {
				newOnes.push_back("(" + a_when + ")");
				when = a_when;
			}
			newOnes.push_back(std::move(l));
			Trim(newOnes);
			return true;
		}
		// Something that happened, and not a line. Once per conversation is enough.
		bool Note(const std::string& a_t, const std::string& a_when)
		{
			const auto already = [&](const std::string& l) { return l.find(a_t) != l.npos; };
			if (std::any_of(newOnes.begin(), newOnes.end(), already)) {
				return false;
			}
			newOnes.push_back("(" + a_when + ". " + a_t + ")");
			when.clear();  // the next line says again where they were
			Trim(newOnes);
			return true;
		}
		// A turn of events between the lines, such as "[Combat started]". One that only updates the last ("[Combat: ...") takes its place.
		void Mark(const std::string& a_t)
		{
			const auto update = [](const std::string& l) { return l.starts_with("[Combat: "); };
			if (!newOnes.empty() && update(newOnes.back()) && update(a_t)) {
				newOnes.back() = a_t;
			} else {
				newOnes.push_back(a_t);
			}
			Trim(newOnes);
		}
		// By the marks, is a fight still going on? A save made in the middle of one comes back like this.
		bool InFight() const
		{
			for (const auto* v : { &newOnes, &sent }) {
				for (auto l = v->rbegin(); l != v->rend(); ++l) {
					if (l->starts_with("[Combat")) {
						return *l != "[Combat ended]";
					}
				}
			}
			return false;
		}
		// Without counting it as sent: for a remark, which does not become an exchange in the memory.
		std::vector<std::string> Look() const
		{
			auto v = sent;
			v.insert(v.end(), newOnes.begin(), newOnes.end());
			Trim(v, 20, 2000);
			return v;
		}
		const std::vector<std::string>& Send()
		{
			sent.insert(sent.end(), newOnes.begin(), newOnes.end());
			newOnes.clear();
			Trim(sent);
			return sent;
		}
	};

	inline std::string WriteHeard(const std::map<std::string, Heard>& a_that)
	{
		std::string s;
		for (const auto& [whom, o] : a_that) {
			s += "\x02" + whom + "\n";
			for (const auto* v : { &o.sent, &o.newOnes }) {
				for (const auto& l : *v) {
					s += l + "\n";
				}
			}
		}
		return s;
	}

	inline std::map<std::string, Heard> ReadHeard(const std::string& a_t)
	{
		std::map<std::string, Heard> r;
		std::istringstream f(a_t);
		Heard* o = nullptr;
		for (std::string l; std::getline(f, l);) {
			if (l.starts_with('\x02')) {
				o = ValidName(std::string_view(l).substr(1)) ? &r[l.substr(1)] : nullptr;
			} else if (o && !l.empty()) {
				o->newOnes.push_back(l.substr(0, 500));
			}
		}
		for (auto& [whom, v] : r) {
			Heard::Trim(v.newOnes);
		}
		return r;
	}

	// Name of the session's folder: the character's, so the person finds their way, and a random number.
	inline std::string SessionName(std::string_view a_playerId, std::uint32_t a_n)
	{
		std::string s;
		for (const char c : a_playerId.substr(0, 40)) {
			const char d = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
			if ((d >= 'a' && d <= 'z') || (d >= '0' && d <= '9')) {
				s += d;
			}
		}
		char b[12];
		std::snprintf(b, sizeof(b), "%08x", a_n);
		return (s.empty() ? "player" : s) + "-" + b;
	}

	// Key chosen in the MCM (MCM\Settings\Keybinds.json). nullopt = the player chose none.
	inline std::optional<int> KeyCode(const std::string& a_json, const std::string& a_mod, const std::string& a_id)
	{
		static const std::regex objectOf(R"(\{[^{}]*\})");
		static const std::regex code(R"re("keycode"\s*:\s*(\d{1,4}))re");
		const std::regex mod("\"modName\"\\s*:\\s*\"" + a_mod + "\"");
		const std::regex id("\"id\"\\s*:\\s*\"" + a_id + "\"");
		for (std::sregex_iterator i(a_json.begin(), a_json.end(), objectOf), finishAt; i != finishAt; ++i) {
			const auto o = i->str();
			std::smatch m;
			if (std::regex_search(o, mod) && std::regex_search(o, id) && std::regex_search(o, m, code)) {
				const int k = std::stoi(m[1]);
				if (k > 0 && k < 256) {
					return k;
				}
				constexpr int mouse[]{ 0x01, 0x02, 0x04, 0x05, 0x06 };  // the MCM uses 256+ for the mouse buttons
				if (k >= 256 && k < 261) {
					return mouse[k - 256];
				}
			}
		}
		return std::nullopt;
	}

	// The line under the context setting: "Codsworth: 3,240 of 8,000 tokens in use (41%)."
	inline std::string ContextUse(const std::string& a_name, int a_tokens, int a_context, bool a_measured)
	{
		const auto n = [](int a_n) {
			auto s = std::to_string(std::max(a_n, 0));
			for (auto i = static_cast<std::ptrdiff_t>(s.size()) - 3; i > 0; i -= 3) {
				s.insert(static_cast<std::size_t>(i), ",");
			}
			return s;
		};
		if (a_name.empty() || a_tokens <= 0 || a_context <= 0) {
			return "Talk to a companion to see how much of it they use.";
		}
		const auto tokens = a_measured ? a_tokens : (a_tokens + 50) / 100 * 100;
		return a_name + ": " + (a_measured ? "" : "about ") + n(tokens) + " of " + n(a_context) + " tokens in use (" + std::to_string(std::min<long long>(100, (100LL * tokens + a_context / 2) / a_context)) + "%).";
	}

	// Only the common format accepts temperature; the models of OpenAI and Anthropic refuse it.
	inline bool AcceptsTemperature(int a_service, std::string a_addressOf)
	{
		if (a_service != 4) {
			return a_service < 5;
		}
		a_addressOf.resize(std::min(a_addressOf.size(), a_addressOf.find_first_of("?#")));
		while (a_addressOf.ends_with('/')) {
			a_addressOf.pop_back();
		}
		return !a_addressOf.ends_with("/responses") && !a_addressOf.ends_with("/messages") && !a_addressOf.starts_with("https://api.openai.com/");
	}
}
