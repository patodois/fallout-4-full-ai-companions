#pragma once
// companions\<id>\voice.txt: from which lines of the game a companion's voice comes. Only their numbers; the sound and the text are in the game of
// whoever plays, and never come in the mod. Without the game in here: tested in test.cpp.
#include "util.h"

#include <cctype>
#include <cstdint>
#include <filesystem>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct Recipe
{
	struct Line
	{
		std::uint32_t ref{ 0 };  // the line inside the plugin
		int number{ 1 };         // which of its sentences
		bool operator==(const Line&) const = default;
	};
	struct Occasion
	{
		std::string name;
		std::vector<Line> lines;  // the first one guides the tone
	};
	std::string file;             // plugin of the lines
	std::vector<std::string> voices;  // voice folders of the game. The first is theirs; each other one belongs to a body, with its name
	std::string tone;                 // what goes to tone.txt
	std::vector<Occasion> occasions;
	std::string mark;               // changes with the text: it is time to redo it

	static std::string Clean(std::string_view a_s)
	{
		const auto a = a_s.find_first_not_of(" \t\r\n"), b = a_s.find_last_not_of(" \t\r\n");
		return a == a_s.npos ? std::string{} : std::string(a_s.substr(a, b - a + 1));
	}
	static std::string Lowercase(std::string a_s)
	{
		for (auto& c : a_s) {
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		return a_s;
	}
	static std::vector<std::string> List(const std::string& a_s)
	{
		std::vector<std::string> r;
		std::istringstream f(a_s);
		for (std::string x; std::getline(f, x, ',');) {
			if (auto l = Clean(x); !l.empty()) {
				r.push_back(std::move(l));
			}
		}
		return r;
	}

	// Empty = right; otherwise the reason in English, for the log of whoever is making a companion.
	static std::string Read(const std::string& a_t, const std::string& a_plugin, Recipe& a_r)
	{
		a_r = { a_plugin, {}, {}, {}, {} };
		std::uint64_t h = 1469598103934665603ULL;
		std::istringstream f(a_t);
		for (std::string l; std::getline(f, l);) {
			l = Clean(l);
			const auto i = l.find('=');
			if (l.empty() || l[0] == ';' || l[0] == '#') {
				continue;
			}
			if (i == l.npos) {
				return "'" + l + "' has no =";
			}
			for (const char c : l) {
				h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
			}
			const auto k = Lowercase(Clean(l.substr(0, i))), v = Clean(l.substr(i + 1));
			if (k == "plugin") {
				if (v.empty() || v.find_first_of("\\/:") != v.npos) {
					return "plugin must be a file name";
				}
				a_r.file = v;
			} else if (k == "voices") {
				a_r.voices = List(v);
				for (const auto& x : a_r.voices) {
					if (!util::ValidId(Lowercase(x))) {
						return "'" + x + "' is not a voice type";
					}
				}
			} else if (k == "tone") {
				std::istringstream n(v);
				int howManyOf = 0;
				for (double d; n >> d;) {
					++howManyOf;
				}
				if (howManyOf != 31 || !n.eof()) {
					return "tone takes 31 numbers";
				}
				a_r.tone = v;
			} else {
				Occasion o{ k, {} };
				for (const auto& x : List(v)) {
					char* finishAt = nullptr;
					Line n{ static_cast<std::uint32_t>(std::strtoul(x.c_str(), &finishAt, 16)), 1 };
					if (*finishAt == '_') {
						n.number = static_cast<int>(std::strtol(finishAt + 1, &finishAt, 10));
					}
					if (*finishAt || !n.ref || n.ref > 0xFFFFFF || n.number < 1 || n.number > 255) {
						return "'" + x + "' is not a line, for example 16FC02_1";
					}
					o.lines.push_back(n);
				}
				if (!util::ValidId(k) || o.lines.empty() || o.lines.size() > 3) {
					return "'" + k + "' needs one to three lines";
				}
				a_r.occasions.push_back(std::move(o));
			}
		}
		if (a_r.file.empty() || std::none_of(a_r.occasions.begin(), a_r.occasions.end(), [](const Occasion& o) { return o.name == "calm"; })) {
			return "calm is missing";
		}
		char m[24]{};
		std::snprintf(m, sizeof(m), "%016llx", static_cast<unsigned long long>(h ^ 2));
		a_r.mark = m;
		return {};
	}

	// ------------------------------------------------------------ the game's file
	// The game writes "Data\Sound\Voice\Fallout4.esm\NPCFCurie\001A9707_1.xwm".
	static int Number(std::string_view a_p)
	{
		const auto s = a_p.rfind('_');
		return s == a_p.npos ? 0 : std::atoi(std::string(a_p.substr(s + 1)).c_str());
	}
	// The same line in the voice of another body.
	static std::string InTheVoice(const std::string& a_p, const std::string& a_voice)
	{
		const auto b = a_p.rfind('\\'), a = b == a_p.npos || !b ? a_p.npos : a_p.rfind('\\', b - 1);
		return a == a_p.npos || a_voice.empty() ? a_p : a_p.substr(0, a + 1) + a_voice + a_p.substr(b);
	}
	static std::string PathTo(const std::string& a_file, const std::string& a_voice, const Line& a_l)
	{
		char n[24]{};
		std::snprintf(n, sizeof(n), "%08X_%d.xwm", a_l.ref, a_l.number);
		return a_voice.empty() ? std::string{} : "Data\\Sound\\Voice\\" + a_file + "\\" + a_voice + "\\" + n;
	}

	// ------------------------------------------------------------ the player's folder
	static constexpr auto MARK = "from-your-game.txt";
	static std::string Ticket(const std::string& a_mark)
	{
		return "These recordings were taken from your own copy of the game, and never leave this PC.\r\n"
		       "To use your own instead: change what you want, then delete this file. The mod will not touch the folder again.\r\n"
		       "To have them made again: delete the whole folder.\r\n" + a_mark + "\r\n";
	}
	// Whoever put in their own recordings keeps them; ours are redone when the recipe changes or was not finished.
	bool Missing(const std::filesystem::path& a_folder) const
	{
		std::error_code ec;
		if (const auto b = util::Read(a_folder / MARK)) {
			return b->find(mark) == b->npos || !std::filesystem::exists(a_folder / "calm.wav", ec);
		}
		for (const auto& d : std::filesystem::directory_iterator(a_folder, ec)) {
			if (Lowercase(d.path().extension().string()) == ".wav") {
				return false;
			}
		}
		return true;
	}

	struct Speech
	{
		util::Wav sound;
		std::string spoken;
		// Too short teaches nothing; too long weighs on the engine.
		bool Suits() const { return !spoken.empty() && sound.SecondsOf() >= 0.8F && sound.SecondsOf() <= 15.0F; }
	};
	// Only gain: the voice comes out of the game lower than the model likes.
	static void Gain(util::Wav& a_w)
	{
		int bigger = 1;
		for (const int v : a_w.samples) {
			bigger = std::max(bigger, std::abs(v));
		}
		const double g = 0.8 * 32767 / bigger;
		for (auto& v : a_w.samples) {
			v = static_cast<std::int16_t>(v * g);
		}
	}
	static std::string Text(std::string_view a_t)  // a single space between the words
	{
		std::istringstream f{ std::string(a_t) };
		std::string r;
		for (std::string x; f >> x;) {
			r += (r.empty() ? "" : " ") + x;
		}
		return r;
	}

	// A whole voice in a_spot. a_pickUp returns the line already opened. How many occasions came out; without the calm one, none.
	template <class F>
	int Record(const std::filesystem::path& a_spot, F&& a_pickUp) const
	{
		std::error_code ec;
		std::filesystem::create_directories(a_spot, ec);
		int howMany = 0;
		bool calm = false;
		for (const auto& o : occasions) {
			int n = 0;
			for (const auto& l : o.lines) {
				const Speech* x = a_pickUp(l);
				if (!x || !x->Suits()) {
					continue;
				}
				const auto name = o.name + (n ? "." + std::to_string(n + 1) : std::string{});
				std::ofstream t(a_spot / (name + ".txt"), std::ios::binary | std::ios::trunc);
				t << x->spoken;
				t.close();
				if (t.fail() || !util::SaveWav(a_spot / (name + ".wav"), x->sound)) {
					return 0;
				}
				++n;
			}
			howMany += n > 0;
			calm = calm || (n && o.name == "calm");
		}
		if (calm && !tone.empty()) {
			std::ofstream(a_spot / "tone.txt", std::ios::binary | std::ios::trunc) << tone;
		}
		return calm ? howMany : 0;
	}

	// a_newOne goes to its place for good. The mark leaves first and comes back last: if the power goes out halfway, the next time redoes it.
	static bool Exchange(const std::filesystem::path& a_newOne, const std::filesystem::path& a_folder, const std::string& a_mark)
	{
		namespace fs = std::filesystem;
		std::error_code ec;
		const auto ticket = [&](const fs::path& p, const std::string& m) {
			std::ofstream f(p / MARK, std::ios::binary | std::ios::trunc);
			f << Ticket(m);
			f.close();
			return !f.fail();
		};
		if (!fs::exists(a_folder, ec)) {
			fs::create_directories(a_folder.parent_path(), ec);
			if (!ticket(a_newOne, a_mark)) {
				return false;
			}
			fs::rename(a_newOne, a_folder, ec);
			return !ec;
		}
		if (!ticket(a_folder, "unfinished")) {
			return false;
		}
		for (const auto& d : fs::recursive_directory_iterator(a_newOne, ec)) {
			const auto stop = a_folder / fs::relative(d.path(), a_newOne, ec);
			if (d.is_directory(ec)) {
				fs::create_directories(stop, ec);
			} else if (!fs::copy_file(d.path(), stop, fs::copy_options::overwrite_existing, ec)) {
				return false;
			}
		}
		fs::remove_all(a_newOne, ec);
		return ticket(a_folder, a_mark);
	}
};
