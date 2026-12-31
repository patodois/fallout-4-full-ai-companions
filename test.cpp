#define NOMINMAX
#include "src/stream.h"
#include "src/recipe.h"
#include "src/companion.h"
#include "src/edit.h"
#include "src/controller.h"
#include "src/facts.h"
#include "src/util.h"
#include "src/gestures.h"
#include "src/game.h"
#include "src/xwm.h"
#include "src/music.h"
#include "src/trail.h"
#include "src/opinion.h"
#include "src/arc.h"
#include "src/pointing.h"
#include "src/called.h"
#include "src/after.h"
#include "src/plugin_text.h"
#include "src/mouth.h"
#include <cassert>
#include <cstdio>
#undef NDEBUG
#include <cassert>
namespace fs = std::filesystem;

int main(int c, char** v)
{
	{
		const std::vector<std::string> n{ "Codsworth", "Curie" };
		assert(called::Who("Come here, Curie!", n) == 1 && called::Who("Curie, ask Codsworth.", n) == 1 && called::Who("Codsworth's hat", n) == 0 && called::Who("Curiel, wait", n) == -1 && called::Who("", n) == -1);
		assert(called::OnlyTheName("Hey, Curie.", "Curie") && called::OnlyTheName("Curie?", "Curie") && !called::OnlyTheName("Curie, wait.", "Curie") && !called::OnlyTheName("Hey.", "Curie"));
		const std::vector<std::string> v{ "Nick Valentine", "Nick", "X6-88", "X6" };
		assert(called::Who("What now, Nick?", v) == 1 && called::Who("X6, wait.", v) == 3 && called::OnlyTheName("Hey, Nick Valentine.", v) && called::OnlyTheName("Nick?", v) && called::OnlyTheName("X6-88.", v) && !called::OnlyTheName("Nick, wait.", v));
	}
	if (c == 5 && std::string_view(v[1]) == "/hello") {  // for the tests: writes the introduction and the list of actions as the plugin sends them
		const auto o = game::Hello();
		std::ofstream(v[2], std::ios::binary) << o.text << '\n' << o.extra;
		std::ofstream(v[3], std::ios::binary) << game::Actions(v[4][0] == '1', v[4][1] == '1', v[4][2] == '1', false, false, false, false, false, false, v[4][3] != '0') << '\n' << game::ActionNotes(v[4][3] != '0');
		return 0;
	}
	if (c == 4 && std::string_view(v[1]) == "/wav") {  // same: the game's recording as the program receives it
		const auto w = xwm::Read(*util::Read(v[2]));
		std::ofstream(v[3], std::ios::binary) << (w.samples.empty() ? std::string{} : util::MakeWav(w));
		return 0;
	}
	if (c == 6 && std::string_view(v[1]) == "/lines") {  // same: plugin, its table of texts, file with one "ref number" per line, destination
		std::vector<plugin_text::Key> wanted;
		std::ifstream f(v[4]);
		for (std::uint32_t ref = 0, number = 0; f >> std::hex >> ref >> number;) wanted.emplace_back(ref, static_cast<int>(number));
		const plugin_text::Mapped plugin(v[2]);
		std::ofstream o(v[5], std::ios::binary);
		for (const auto& [k, s] : plugin_text::Read(plugin.All(), wanted, [&] { return util::Read(v[3]).value_or(""); })) o << std::hex << k.first << ' ' << k.second << ' ' << s << '\n';
		return 0;
	}
	if (c == 5 && std::string_view(v[1]) == "/mouth") {  // same: mouth.bin, the game's recording as .wav, its mouth (43 numbers, 30 times a second, 8 steps early)
		mouth::Net net;
		assert(net.Load(*util::Read(v[2])));
		const auto w = *util::ReadWav(*util::Read(v[3]));
		const auto l = *util::Read(v[4]);
		std::vector<float> real(l.size() / 4);
		std::memcpy(real.data(), l.data(), l.size());
		mouth::Follower e(w.rate);
		double xy = 0, xx = 0, yy = 0, x1 = 0, y1 = 0, n = 0;
		const auto start = std::chrono::steady_clock::now();
		for (std::size_t i = 8; i < real.size() / mouth::SHAPES; ++i) {
			const auto r = e.At(net, static_cast<double>(i - 8) / 30.0 + 1e-6, w.samples.size(), true, [&](std::ptrdiff_t a, std::vector<float>& o) {
				float top = 0;
				for (std::size_t k = 0; k < o.size(); ++k) {
					const auto j = a + static_cast<std::ptrdiff_t>(k);
					o[k] = j >= 0 && j < static_cast<std::ptrdiff_t>(w.samples.size()) ? static_cast<float>(w.samples[static_cast<std::size_t>(j)]) / 32768.0F : 0.0F;
					top = std::max(top, std::abs(o[k]));
				}
				return top;
			});
			for (std::size_t k = 0; k < mouth::SHAPES; ++k) {
				const double x = r[k], y = real[i * mouth::SHAPES + k];
				xy += x * y, xx += x * x, yy += y * y, x1 += x, y1 += y, ++n;
			}
		}
		std::printf("like the game's mouth: %.3f, %.0f microseconds per step\n", (n * xy - x1 * y1) / std::sqrt((n * xx - x1 * x1) * (n * yy - y1 * y1)), std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count() / (n / mouth::SHAPES));
		return 0;
	}
	if (c == 7 && std::string_view(v[1]) == "/voice") {  // same: recipe, folders with the sound of each voice, folder with the texts, destination
		Recipe r; const auto errorText = Recipe::Read(*util::Read(v[2]), "Fallout4.esm", r); std::map<std::string, Recipe::Speech> f; int n = 0;
		if (!errorText.empty() || !r.Missing(v[6])) { std::printf("%s\n", errorText.empty() ? "nothing to do" : errorText.c_str()); return 1; }
		const fs::path newOne = std::string(v[6]) + ".part"; const std::string folders[]{ v[3], v[4] };
		for (std::size_t i = 0; i < r.voices.size(); ++i) {
			f.clear();
			n += r.Record(i ? newOne / Recipe::Lowercase(r.voices[i]) : newOne, [&](const Recipe::Line& l) {
				char x[24]; std::snprintf(x, sizeof(x), "%08x_%d", l.ref, l.number); auto& y = f[x];
				if (y.spoken.empty()) { y = { xwm::Read(util::Read(fs::path(folders[i]) / (std::string(x) + ".xwm")).value_or("")), Recipe::Text(util::Read(fs::path(v[5]) / (std::string(x) + ".txt")).value_or("")) }; Recipe::Gain(y.sound); }
				return &y; });
		}
		std::printf("%d occasions, %s\n", n, Recipe::Exchange(newOne, v[6], r.mark) && !r.Missing(v[6]) ? "ok" : "NO");
		return 0;
	}
	{	// the voice taken from the game: the recipe, the paths and who keeps the folder
		Recipe r; const auto toRead = [&](const char* t) { return Recipe::Read(t, "A.esp", r); };
		assert(toRead("; x\n\nvoices = NPCFCurie , RobotCurie\nCalm = 1A9707_1, 10F0F4_2,1A96F8\nsad=1_3\r\n").empty());
		assert(r.file == "A.esp" && r.voices.size() == 2 && r.occasions.size() == 2 && r.occasions[0].name == "calm" && r.occasions[0].lines.size() == 3);
		assert((r.occasions[0].lines[1] == Recipe::Line{ 0x10F0F4, 2 }) && r.occasions[0].lines[2].number == 1 && r.occasions[1].lines[0].number == 3);
		const auto before = r.mark; assert(toRead("calm=1A9707_1").empty() && r.mark != before && r.mark.size() == 16);
		assert(toRead("plugin=B.esl\ncalm=1").empty() && r.file == "B.esl");
		for (const char* t : { "", "sad=1_1", "calm=", "calm=zz_1", "calm=1_0", "calm=1,2,3,4", "calm=1_1x", "calm=1\n../x=1", "calm=1\nvoices=..\\x", "calm=1\nplugin=..\\x.esp", "calm=1\ntone=1 2 3", "calm=1\nx" }) assert(!toRead(t).empty());
		const std::string p = "Data\\Sound\\Voice\\Fallout4.esm\\NPCFCurie\\001A9707_2.xwm";
		assert(Recipe::Number(p) == 2 && Recipe::InTheVoice(p, "RobotCurie") == "Data\\Sound\\Voice\\Fallout4.esm\\RobotCurie\\001A9707_2.xwm" && Recipe::InTheVoice(p, "") == p && Recipe::InTheVoice("x.xwm", "Y") == "x.xwm");
		assert(Recipe::PathTo("Fallout4.esm", "NPCFCurie", { 0x1A9707, 2 }) == p && Recipe::PathTo("A", "", { 1, 1 }).empty() && Recipe::Text(" a \n b  ") == "a b");
		const auto d = fs::temp_directory_path() / "fac-test-voice"; fs::remove_all(d);
		assert(toRead("tone=" "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1\ncalm=1_1,2_1,3_1\nsad=2_1,1_1").empty() && r.Missing(d / "a"));
		Recipe::Speech good{ { 1000, std::vector<std::int16_t>(2000, 100) }, "oi" }, shortOne{ { 1000, std::vector<std::int16_t>(10, 100) }, "oi" }; Recipe::Gain(good.sound); assert(good.sound.samples[0] > 26000 && good.sound.samples[0] < 26300);
		const auto build = [&](std::uint32_t bad) { return r.Record(d / "n", [&](const Recipe::Line& l) { return l.ref == bad ? &shortOne : &good; }); };
		assert(build(2) == 2 && fs::exists(d / "n/calm.2.wav") && !fs::exists(d / "n/calm.3.wav") && fs::exists(d / "n/sad.wav") && !fs::exists(d / "n/sad.2.wav") && *util::Read(d / "n/calm.txt") == "oi" && fs::exists(d / "n/tone.txt"));
		assert(Recipe::Exchange(d / "n", d / "a", r.mark) && !fs::exists(d / "n") && !r.Missing(d / "a") && util::Read(d / "a/from-your-game.txt")->find(r.mark) != std::string::npos);
		auto another = r; another.mark = "another"; assert(another.Missing(d / "a"));  // the recipe changed: redoes it on top, without erasing what is not ours
		std::ofstream(d / "a/mine.txt") << "x"; assert(build(9) == 2 && Recipe::Exchange(d / "n", d / "a", "another") && !another.Missing(d / "a") && fs::exists(d / "a/mine.txt") && fs::exists(d / "a/calm.3.wav") && !fs::exists(d / "n"));
		fs::remove(d / "a/from-your-game.txt"); assert(!r.Missing(d / "a"));  // without the ticket the folder is the player's
		assert(toRead("calm=5_1").empty() && r.Record(d / "z", [&](const Recipe::Line&) { return &shortOne; }) == 0); fs::remove_all(d);
		int speakers = 0;
		for (const auto& p : Companion::Folders("../package/F4SE/Plugins/FullAICompanions/companions")) {  // every character that ships
			Companion k;
			assert(Companion::Read(p, k).empty() && !k.names.empty() && k.names[0] == k.name && k.file.ends_with(".esm") && (k.gift == 0) == k.giftFile.empty());
			const auto t = util::Read(p / "voice.txt");
			assert(k.speech == t.has_value());
			if (t) {
				++speakers;
				assert(Recipe::Read(*t, k.file, r).empty() && r.occasions.size() == 10 && !r.voices.empty());
				for (const auto& o : r.occasions) assert(!o.lines.empty() && o.lines.size() <= 3);
			}
		}
		assert(speakers == 15);
	}
	{  // a plugin of two lines, one with two sentences: the texts are in the table, by number
		const auto u4 = [](std::uint32_t x) { return std::string(reinterpret_cast<const char*>(&x), 4); };
		const auto field = [](const char* k, const std::string& d) { const auto n = static_cast<std::uint16_t>(d.size()); return std::string(k) + std::string(reinterpret_cast<const char*>(&n), 2) + d; };
		const auto record = [&](const char* k, std::uint32_t flags, std::uint32_t id, const std::string& d) { return std::string(k) + u4(static_cast<std::uint32_t>(d.size())) + u4(flags) + u4(id) + std::string(8, '\0') + d; };
		const auto group = [&](const std::string& label, std::uint32_t kind, const std::string& d) { return "GRUP" + u4(static_cast<std::uint32_t>(d.size() + 24)) + label + u4(kind) + std::string(8, '\0') + d; };
		const auto said = [&](char number, const std::string& text) { return field("TRDA", std::string(4, '\0') + number + std::string(7, '\0')) + field("NAM1", text); };
		const auto build = [&](bool table) {
			const auto t = [&](std::uint32_t n, const char* s) { return table ? u4(n) : std::string(s) + '\0'; };
			return record("TES4", table ? 0x80 : 0, 0, field("HEDR", std::string(12, '\0')) + field("MAST", std::string("Fallout4.esm\0", 13))) + group("NPC_", 0, record("NPC_", 0, 0x01000005, "")) +
			       group("QUST", 0, record("QUST", 0, 0x01000001, "") + group(u4(0x01000001), 10, record("DIAL", 0, 0x01000002, "") + group(u4(0x01000002), 7, record("INFO", 0, 0x01000005, said(1, t(7, "one")) + said(2, t(9, "two"))) + record("INFO", 0, 0x00000006, said(1, t(7, "other"))))));
		};
		const std::vector<plugin_text::Key> wanted{ { 5, 2 }, { 5, 1 }, { 6, 1 }, { 8, 1 } };
		const auto none = [] { return std::string{}; };
		assert((plugin_text::Read(build(false), wanted, none) == std::map<plugin_text::Key, std::string>{ { { 5, 1 }, "one" }, { { 5, 2 }, "two" } }));
		const auto table = u4(2) + u4(16) + u4(7) + u4(0) + u4(9) + u4(8) + u4(4) + std::string("uno\0", 4) + u4(4) + std::string("due\0", 4);
		assert((plugin_text::Read(build(true), wanted, [&] { return table; }) == std::map<plugin_text::Key, std::string>{ { { 5, 1 }, "uno" }, { { 5, 2 }, "due" } }));
		assert(plugin_text::Read(build(true), wanted, none).empty() && plugin_text::Read("", wanted, none).empty() && plugin_text::Read(build(true).substr(0, 150), wanted, none).empty());
	}
	{  // the mouth: closed in silence, the same whether the voice comes whole or bit by bit
		mouth::Net net;
		assert(!net.Load("") && net.Load(*util::Read("../package/F4SE/Plugins/FullAICompanions/mouth.bin")) && !mouth::Follower(0).Works() && !mouth::Follower(96000).Works());
		std::vector<std::int16_t> s(48000);
		for (std::size_t i = 12000; i < 36000; ++i) s[i] = static_cast<std::int16_t>((i / 400 % 2 ? 9000 : 15000) * std::sin(static_cast<double>(i) * 0.03) * std::sin(static_cast<double>(i) * 0.31));
		const auto from = [&](std::size_t has) { return [&s, has](std::ptrdiff_t a, std::vector<float>& o) { float top = 0; for (std::size_t k = 0; k < o.size(); ++k) { const auto j = a + static_cast<std::ptrdiff_t>(k); o[k] = j >= 0 && j < static_cast<std::ptrdiff_t>(has) ? static_cast<float>(s[static_cast<std::size_t>(j)]) / 32768.0F : 0.0F; top = std::max(top, std::abs(o[k])); } return top; }; };
		mouth::Follower whole(48000), bits(48000);
		assert(whole.Works());
		for (double t = 0; t < 1.1; t += 0.011) {
			const auto has = std::min(s.size(), static_cast<std::size_t>((t + 0.35) * 48000));
			const auto a = whole.At(net, t, s.size(), true, from(s.size())), b2 = bits.At(net, t, has, has == s.size(), from(has));
			float sum = 0;
			for (std::size_t k = 0; k < a.size(); ++k) sum += a[k], assert(std::abs(a[k] - b2[k]) < 0.001F);
			assert(std::abs(sum - 1) < 0.001F && (t > 0.05 || a[mouth::SILENCE] > 0.5F));
		}
	}
	{
		using namespace pointTo;
		// Three glasses on the table 3 m away, a big sofa behind, and a wall where the view lands at 4 m.
		Radius r{ { 0, 0, 120 }, { 0, 1, 0 }, 280, true };
		const std::vector<Thing> c{ { { -30, 210, 118 }, 6 }, { { 1, 210, 118 }, 6 }, { { 35, 210, 118 }, 6 }, { { 20, 260, 90 }, 90 }, { { 0, 900, 120 }, 40 }, { { 0, -200, 120 }, 40 } };
		assert(Which(r, c) == 1);
		r.heading = { 0.1625F, 0.9867F, 0 };
		assert(Which(r, c) == 2);
		r.heading = { 0, 0, 1 };
		assert(Which(r, c) == -1);  // to the sky
		r.heading = { 0, 1, 0 };
		assert(Which(r, { c[4] }) == -1 && Which(r, { c[5] }) == -1);  // behind the wall; behind the back
		r.until = 10000;
		assert(Which(r, { c[4] }) == 0);
		const auto v = Neighbors(c[1].middle, c, 1, 2, 350);
		assert(v.size() == 2 && v[0].first == 0 && v[1].first == 2 && std::abs(v[0].second - 31) < 0.1F);
		Spoken d;
		d.n = 2, d.insideOf = "Glass", d.period = " (0,3,2)", d.neighbors = { { 1, 0.44F }, { 3, 0.5F } };
		assert(Text(d).starts_with(" The player is looking at 2 (Glass), at (0,3,2); closest to that spot: 1 (0.4 m), 3 (0.5 m)."));
		d.before = 2;
		assert(Text(d).find("began") == std::string::npos);
		d.before = 3;
		assert(Text(d).find("When they began to speak they were looking at 3.") != std::string::npos);
		assert(Text({ .inHim = true, .period = " (1,1,1)" }).starts_with(" The player is looking at you. "));
		assert(Text({ .nearby = false, .period = " (1,1,1)", .heading = "north, upwards" }).starts_with(" The player is looking far away, to the north, upwards. "));
		assert(Text({ .hiddenOne = true, .insideOf = "Raider", .period = " (1,1,1)" }).find("Raider") == std::string::npos);
		assert(Text({ .insideOf = "Sofa", .period = " (1,1,1)" }).starts_with(" The player is looking at something that is not on the list: Sofa, at (1,1,1). "));
	}
	{
		using namespace taste;
		assert(Degree(35) == 2 && Degree(15) == 1 && Degree(0) == 0 && Degree(-15) == -1 && Degree(-35) == -2);
		const std::map<std::string, std::string> o{ { "cat_event_picklock_topic", "a" }, { "cat_eatcorpse", "b" }, { "cat__event_donateitem_topic", "c" }, { "cat__customevent_mean_topic", "d" }, { "ca__customevent_minsettlementhelp", "e" }, { "something said or done", "f" } };
		const auto f = [&](const char* k) { return Sentence(k, [&](const std::string& x) { const auto i = o.find(x); return i == o.end() ? std::string{} : i->second; }); };
		assert(f("ca_event_picklock") == "a" && f("ca_event_eatcorpse") == "b" && f("ca_event_donateitem") == "c" && f("ca__customevent_mean") == "d" && f("ca__customevent_minsettlementhelp") == "e" && f("ca_customevent_codsworthlikes") == "f" && f("ca_event_xxx").empty() && f("another").empty());
	}
	{
		for (const float d : { 300.0F, 900.0F, 1500.0F }) for (const float z : { -300.0F, 0.0F, 200.0F }) for (const bool tall : { false, true }) {
			const auto x = arc::AngleOf(d, z, 1200, 686, tall);
			assert(!x || std::abs(arc::HeightOf(d, *x, 1200, 686) - z) < 1.5F);  // the arc goes through the target
			assert(d > 1000 || x);
		}
		assert(*arc::AngleOf(900, 0, 1200, 686, true) > *arc::AngleOf(900, 0, 1200, 686, false) && !arc::AngleOf(3000, 0, 1200, 686, false) && !arc::AngleOf(900, 0, 1200, 0, false) && !arc::AngleOf(0, 0, 1200, 686, false));
		const std::vector<std::string> n{ "Stimpak", "Diluted Stimpak", "Rad-X", "RadAway", "Fragmentation Grenade", "Nuka-Cola" };
		assert(arc::Which(n, "Stimpak") == 0 && arc::Which(n, "a stimpak") == 0 && arc::Which(n, "stimpaks") == 0 && arc::Which(n, "diluted stimpak") == 1 && arc::Which(n, "rad x") == 2 && arc::Which(n, "radaway") == 3 && arc::Which(n, "grenade") == 4 && arc::Which(n, "nuka cola") == 5);
		assert(arc::Amount("5 stimpak") == std::pair(5U, std::string("stimpak")) && arc::Amount("all .38 round") == std::pair(UINT32_MAX, std::string(".38 round")) && arc::Amount("stimpak").first == 0 && arc::Amount("10mm round").first == 0 && arc::Amount("0 x").first == 0);
		assert(arc::Mentions("Do you have any stimpaks?", "Stimpak") && arc::Mentions("give me the 10mm rounds", "10mm Round") && arc::Mentions("a pipe pistol, please", "Short Pipe Rifle") && !arc::Mentions("for the love of god", "Bottle for the Road") && !arc::Mentions("hello there", "Stimpak") && !arc::Mentions("", "Jet"));
		assert(arc::Listing({ { 3, "Jet" }, { 1, "Rad-X" }, { 2, "Stimpak" } }, "a stimpak?", 1) == "2 Stimpak and 2 more" && arc::Listing({ { 3, "Jet" }, { 2, "Stimpak" } }, "", 5) == "3 Jet, 2 Stimpak" && arc::Listing({}, "x", 5).empty());
		assert(arc::Which(n, "") == -1 && arc::Which(n, "Jet") == -1 && arc::Which({}, "Jet") == -1);
	}
	util::Wav w{ 24000, std::vector<std::int16_t>(24000, 20000) };
	util::Volume(w, 2.0F);
	assert(w.samples[5] == 32767);
	util::Volume(w, 0.5F);
	assert(w.samples[5] == 16383);
	assert(util::SaveWav("t.wav", w));
	auto b = *util::Read("t.wav"); assert(b == util::MakeWav(w)); { const util::Wav k{ 44100, { 1, -2, 3 } }; const auto z = util::ReadWav(util::MakeWav(k)); assert(z && z->rate == 44100 && z->samples == k.samples); assert(!util::ReadWav("")); }
	{
		// voice 0.5 s, silence 1 s, voice 0.5 s, silence 0.1 s, click of 46 ms
		constexpr std::uint32_t T = 44100;
		const auto build = [&](bool clickNoise) { util::Wav p{ T, {} }; for (std::uint32_t i = 0; i < T * 21 / 10 + T * 46 / 1000; ++i) { const bool v = i < T / 2 || (i >= T * 3 / 2 && i < T * 2) || (clickNoise && i >= T * 21 / 10); p.samples.push_back(static_cast<std::int16_t>(v ? (i % 100 < 50 ? 8000 : -8000) : i % 3)); } return p; };
		auto p = build(true); util::Pauses(p, 1.0F); assert(std::abs(p.SecondsOf() - 2.1F) < 0.001F);   // only the click goes out
		auto s = build(false); const auto same = s.samples; util::Pauses(s, 1.0F); assert(s.samples == same);
		auto m = build(true); util::Pauses(m, 0.35F); assert(std::abs(m.SecondsOf() - (2.1F - 0.85F * 0.65F)) < 0.03F);
		std::size_t tall = 0; for (const auto a : m.samples) tall += std::abs(a) > 4000; assert(tall + 400 > T && tall <= T);  // the voice stays whole
		auto z = build(true); util::Pauses(z, 0.0F); assert(z.SecondsOf() < m.SecondsOf() && z.SecondsOf() > 1.1F);
		util::Wav blank{ T, {} }, brief{ T, std::vector<std::int16_t>(2000, 9) }, muted{ T, std::vector<std::int16_t>(T, 0) }; util::Pauses(blank, 0.3F); util::Pauses(brief, 0.3F); util::Pauses(muted, 0.3F); assert(brief.samples.size() == 2000);
	}
	{	// bit by bit: the same pauses as the whole line, however the sound comes
		constexpr std::uint32_t T = 44100;
		std::vector<std::int16_t> x;
		for (std::uint32_t i = 0; i < T * 4 + T * 46 / 1000; ++i) { const double s = double(i) / T; const bool v = (s > 0.2 && s < 1) || (s > 1.1 && s < 1.6) || (s > 2.6 && s < 3.5) || s >= 4; x.push_back(static_cast<std::int16_t>(v ? (i % 100 < 50 ? 8000 : -8000) : i % 3)); }
		for (const float f : { 0.0F, 0.35F, 1.0F }) {
			util::Wav right{ T, x }; util::Pauses(right, f);
			for (const std::size_t n : { std::size_t(500), std::size_t(22050), x.size() }) {
				stream::Pauses c(T, f); std::vector<std::int16_t> y;
				for (std::size_t i = 0; i < x.size(); i += n) { const auto until = std::min(x.size(), i + n); const auto z = c.More({ x.begin() + std::ptrdiff_t(i), x.begin() + std::ptrdiff_t(until) }, false); y.insert(y.end(), z.begin(), z.end()); }
				const auto z = c.More({}, true); y.insert(y.end(), z.begin(), z.end());
				assert(std::abs(double(y.size()) - double(right.samples.size())) < T * 0.03);
				std::size_t a = 0, b = 0; for (const auto v : y) a += std::abs(v) > 4000; for (const auto v : right.samples) b += std::abs(v) > 4000; assert(a + 900 > b && a < b + 900);
			}
		}
		stream::Pauses nothing(T, 0.3F); assert(nothing.More({}, false).empty() && nothing.More({}, true).empty());
		// the game playing: arrives on time, or late; never writes behind what already played, and nothing of the voice is lost
		for (const double delay : { 0.7, 0.98, 1.5 }) {
			std::vector<std::int16_t> voice(T * 5); for (std::size_t i = 0; i < voice.size(); ++i) voice[i] = static_cast<std::int16_t>(1000 + i / 100);
			stream::Pace r; r.delay = static_cast<float>(delay); r.perLetter = 0.05F;
			stream::Speech f; f.rate = T; std::size_t arrived = 0; double now = 0;
			while (arrived < voice.size() && !r.Can(100, f.SecondsOf())) { now += 0.5 * delay; arrived = std::min(voice.size(), arrived + T / 2); f.sound.assign(voice.begin(), voice.begin() + std::ptrdiff_t(arrived)); }
			const double beginning = now; std::vector<std::int16_t> mem(stream::Fits(T)), left;
			std::copy(f.sound.begin(), f.sound.end(), mem.begin()); f.readSoFar = f.written = f.sound.size();
			double nextUp = now + 0.5 * delay;
			for (; !f.Finished(); now += 0.01) {
				if (arrived < voice.size() && now >= nextUp) { nextUp += 0.5 * delay; arrived = std::min(voice.size(), arrived + T / 2); f.sound.assign(voice.begin(), voice.begin() + std::ptrdiff_t(arrived)); f.finishAt = arrived == voice.size(); }
				const auto t = static_cast<std::size_t>((now - beginning) * T); assert(t < mem.size());
				while (left.size() < t) left.push_back(mem[left.size()]);
				const auto before = mem; f.Refill(mem.data(), mem.size(), t);
				assert(std::equal(mem.begin(), mem.begin() + std::ptrdiff_t(t), before.begin()));
			}
			assert(f.readSoFar == voice.size() && f.times == 0 && f.lacked == 0 && beginning < 5 * delay);
			assert(std::equal(voice.begin(), voice.begin() + std::ptrdiff_t(T * 9 / 2), left.begin()));
		}
		{	// the engine stops halfway: fades away, waits to gather and comes back from where it stopped
			stream::Speech f; f.rate = T; f.sound.assign(T, 5000); std::vector<std::int16_t> mem(T * 6); std::copy(f.sound.begin(), f.sound.end(), mem.begin()); f.readSoFar = f.written = T;
			for (std::size_t t = 0; t < T * 2; t += T / 100) f.Refill(mem.data(), mem.size(), t);
			assert(mem[T - 1] < 100 && mem[T - 400] == 5000 && f.times == 0);
			f.sound.resize(T + T / 10, 5000); f.Refill(mem.data(), mem.size(), T * 2); assert(f.readSoFar == T);
			f.sound.resize(T * 2, 5000); f.Refill(mem.data(), mem.size(), T * 2); assert(f.readSoFar == T * 2 && f.times == 1 && f.written == T * 3 + T * 6 / 100 && mem[T * 2 + T * 6 / 100] == 0 && mem[f.written - 1] == 5000);
			assert(!f.Finished()); f.finishAt = true; f.cursor = static_cast<std::uint32_t>(f.written); assert(f.Finished());
			f.sound.resize(T * 9, 5000); f.Refill(mem.data(), mem.size(), T * 3); assert(f.written == mem.size() && f.readSoFar == T * 9 - (T * 7 - (T * 6 - (T * 3 + T * 6 / 100))));
			f.Refill(mem.data(), mem.size(), T * 4); assert(f.readSoFar < f.sound.size() && f.written == mem.size());
		}
		{	// a line longer than the file, and one whose rest was refused: every sample is heard once, in order
			for (const std::size_t opening : { std::size_t(T), std::size_t(T * 3) }) for (const int refusal : { 0, 1 }) {
				stream::Speech f; f.rate = T; f.finishAt = true; for (std::size_t i = 0; i < T * 7; ++i) f.sound.push_back(static_cast<std::int16_t>(1000 + i / 100));
				std::vector<std::int16_t> heard; int files = 0;
				do {
					++files; std::vector<std::int16_t> mem(T * 5);
					f.written = std::min(opening, f.sound.size() - f.base); f.readSoFar = f.base + f.written; f.fits = mem.size();
					std::copy(f.sound.begin() + std::ptrdiff_t(f.base), f.sound.begin() + std::ptrdiff_t(f.readSoFar), mem.begin());
					if (files > refusal) for (std::size_t t = 0; !f.Finished(); t += T / 100) { assert(t < mem.size()); f.Refill(mem.data(), f.Room(), t); }
					heard.insert(heard.end(), mem.begin(), mem.begin() + std::ptrdiff_t(f.written));
				} while (f.GoOn());
				assert(heard == f.sound && files >= 2 && files <= 3 && f.times == 0);
			}
		}
		stream::Pace r; assert(r.Can(20, 0.85F) && !r.Can(20, 0.75F)); r.delay = 2; assert(!r.Can(200, 3)); r.Learn(100, 5, 4, 2); assert(r.delay < 2 && r.perLetter < 0.08F); r.Learn(3, 0, 0, 0);
		// the pace of the last session: the first line starts sooner on a quick PC, waits on a slow one, and a broken file changes nothing
		stream::Pace k; assert(k.Keep().empty()); k.measured = 0.85F; k.perLetter = 0.09F; stream::Pace n; assert(!n.Can(104, 1.5F) && n.Recall(k.Keep()) && n.Can(104, 1.0F) && std::abs(n.delay - 0.935F) < 0.001F);
		k.measured = 2; assert(n.Recall(k.Keep()) && !n.Can(104, 4)); for (const auto x : { "", "abc", "0.09", "9 9", "nan nan", "0.09 -1" }) { stream::Pace z; assert(!z.Recall(x) && z.delay == 1.15F && z.perLetter == 0.08F); }
		// one line a session, made in 0.9 of its time: the second session already starts with a second in hand, and it does not drift
		std::string kept; for (int i = 0; i < 6; ++i) { stream::Pace z; assert(z.Recall(kept) == (i > 0) && z.Can(114, 1.5F) == (i > 0)); z.Learn(114, 8.6F, 8.0F, 7.2F); kept = z.Keep(); assert(std::abs(z.measured - 0.9F) < 0.01F); }
	}
	{
		std::string p; std::map<std::string, std::uint32_t> m;
		assert(util::ReadSave("nora-0a1b2c3d\ncodsworth=12\nold-one=7\n", p, m) && p == "nora-0a1b2c3d" && m.size() == 2 && m["codsworth"] == 12);
		for (const char* x : { "", "../outside\n", "a b\n", "nora\nno-equals\n", "nora\n..=3\n" }) assert(!util::ReadSave(x, p, m));
		assert(util::SessionName("Nora O'Neil", 0xAB) == "noraoneil-000000ab" && util::SessionName("\xC3\x89", 1) == "player-00000001" && util::ValidName(util::SessionName(std::string(200, 'a'), 1)));
	}
	auto r = util::ReadWav(b);
	assert(r && r->rate == 24000 && r->samples == w.samples && r->SecondsOf() == 1.0F);
	for (std::size_t i = 0; i < 60; ++i) util::ReadWav(b.substr(0, i));  // cut short: it cannot crash
	auto e = b; e[22] = 2; assert(!util::ReadWav(e));                     // stereo
	assert(!util::ReadWav("junk"));
	const std::string j = R"({"keybinds":[{"id":"talk","keycode":65,"modName":"Other","modifiers":0},{"id":"talk","keycode":72,"modName":"FullAICompanions","modifiers":0}],"version":1})";
	assert(util::KeyCode(j, "FullAICompanions", "talk") == 72);
	assert(util::KeyCode(j, "Other", "talk") == 65);
	assert(!util::KeyCode(j, "FullAICompanions", "x") && !util::KeyCode("", "a", "b"));
	assert(util::KeyCode(R"({"id":"talk","keycode":259,"modName":"M"})", "M", "talk") == 5);
	{
		constexpr std::uint16_t V = 0x20, A = 0x1000, B = 0x2000;
		bool d = false;
		Shortcut x;  // short touch: arrives later, for 80 ms
		assert(x.Pass(V, A, 0, d) == 0 && x.Pass(V, A, 100, d) == 0 && x.Pass(0, A, 120, d) == V && x.Pass(0, A, 190, d) == V && x.Pass(0, A, 201, d) == 0 && !d);
		Shortcut s;  // held alone: passes after 250 ms, and A in the middle does not fire
		assert(s.Pass(V, A, 0, d) == 0 && s.Pass(V, A, 250, d) == V && s.Pass(V | A, A, 300, d) == (V | A) && !d && s.Pass(0, A, 400, d) == 0);
		Shortcut p;  // the pair: fires once and the game sees nothing until both are released
		assert(p.Pass(V, A, 0, d) == 0 && p.Pass(V | A | B, A, 50, d) == B && d);
		assert(p.Pass(V | A, A, 60, d) == 0 && !d && p.Pass(A, A, 500, d) == 0 && p.Pass(V | A, A, 510, d) == 0 && !d && p.Pass(0, A, 520, d) == 0 && p.Pass(A, A, 600, d) == A);
		Shortcut q;  // A already pressed before View, and shortcut off: everything passes
		assert(q.Pass(A, A, 0, d) == A && q.Pass(V | A, A, 10, d) == (V | A) && !d);
		Shortcut z;
		assert(z.Pass(V | A, 0, 0, d) == (V | A) && !d);
		constexpr std::uint16_t R = 0x80, L = 0x40;
		Shortcut r;  // R3: a short touch reaches the game on release, opening nothing
		assert(r.Pass(0, R, 0, d) == 0 && r.Pass(R, R, 10, d) == 0 && r.Pass(R | A, R, 200, d) == A && r.Pass(0, R, 210, d) == R && r.Pass(0, R, 280, d) == R && r.Pass(0, R, 291, d) == 0 && !d);
		// holding: opens once and the game does not see R3, not even on release
		assert(r.Pass(R, R, 1000, d) == 0 && r.Pass(R, R, 1349, d) == 0 && !d && r.Pass(R | B, R, 1350, d) == B && d);
		assert(r.Pass(R, R, 1400, d) == 0 && !d && r.Pass(R, R, 9000, d) == 0 && !d && r.Pass(0, R, 9010, d) == 0 && r.Pass(0, R, 9020, d) == 0);
		assert(r.Pass(L, R, 9100, d) == L && r.Pass(V | A, R, 9200, d) == (V | A) && !d);  // the rest passes
		Shortcut m;  // connected (or back from a menu) with R3 already pressed: stays the game's until released
		assert(m.Pass(R, 0, 0, d) == R && m.Pass(R, R, 10, d) == R && m.Pass(R, R, 900, d) == R && !d && m.Pass(0, R, 910, d) == 0 && m.Pass(R, R, 920, d) == 0);
		Shortcut k;  // L3 standing still: opens at once, once; walking or aiming, it is the game's until released
		assert(k.Pass(0, L, 0, d, true) == 0 && !d && k.Pass(L | A, L, 10, d, true) == A && d && k.Pass(L, L, 20, d, false) == 0 && !d && k.Pass(0, L, 30, d, false) == 0);
		assert(k.Pass(L, L, 40, d, false) == L && !d && k.Pass(L, L, 50, d, true) == L && !d && k.Pass(0, L, 60, d, true) == 0 && k.Pass(R, L, 70, d, true) == R && !d);
		Shortcut k2;  // came back from a menu with L3 pressed
		assert(k2.Pass(L, 0, 0, d, true) == L && k2.Pass(L, L, 10, d, true) == L && !d && k2.Pass(0, L, 20, d, true) == 0 && k2.Pass(L, L, 30, d, true) == 0 && d);
	}
	{
		constexpr std::uint16_t A = 0x1000, B = 0x2000, D = Shortcut::DOUBLE_TAP;
		bool d = false;
		Shortcut x;  // two touches: the first is the game's, the second opens and the game does not see it until released
		assert(x.Pass(0, D, 0, d) == 0 && x.Pass(A, D, 10, d) == A && !d && x.Pass(0, D, 90, d) == 0 && x.Pass(A, D, 200, d) == 0 && d);
		assert(x.Pass(A, D, 220, d) == 0 && !d && x.Pass(0, D, 300, d) == 0 && x.Pass(A, D, 320, d) == A && !d);  // the third is already another beginning
		assert(x.Pass(0, D, 340, d) == 0 && x.Pass(A, D, 800, d) == A && !d);  // too slow
		Shortcut y;  // with something marked to activate, in either touch: all the game's
		assert(y.Pass(0, D, 0, d) == 0 && y.Pass(A, D, 10, d, false) == A && y.Pass(0, D, 50, d, true) == 0 && y.Pass(A, D, 100, d, true) == A && !d);
		assert(y.Pass(0, D, 150, d) == 0 && y.Pass(A, D, 200, d, false) == A && !d);
		Shortcut z;  // another button in between, and A already pressed when coming back from a menu
		assert(z.Pass(0, D, 0, d) == 0 && z.Pass(A, D, 10, d) == A && z.Pass(B, D, 50, d) == B && z.Pass(A, D, 100, d) == A && !d);
		Shortcut w;
		assert(w.Pass(A, 0, 0, d) == A && w.Pass(A, D, 10, d) == A && !d && w.Pass(0, D, 20, d) == 0 && w.Pass(A, D, 30, d) == A && !d);
	}
	{
		Edition e;
		e.Paste(L"  Ol\u00E1,\tCodsworth\n");
		assert(e.Text() == "Ol\xC3\xA1, Codsworth");
		e.Final(); e.ComeBack(); e.ComeBack(); assert(e.Text() == "Ol\xC3\xA1, Codswort");
		e.StartOf(); e.ComeBack(); e.Erase(); e.Erase(); e.Walk(-1); e.Walk(1); e.Walk(1); e.Walk(1); e.ComeBack();
		assert(e.WithCursor(true) == "Ol|, Codswort" && e.WithCursor(false) == "Ol , Codswort");
		assert(!e.Letter(13) && !e.Letter(27) && !e.Letter(0xD83D));
		for (int i = 0; i < 500; ++i) e.Letter(U'a');
		assert(e.Text().size() == Edition::MAXIMUM);
		Edition v; v.ComeBack(); v.Erase(); v.Walk(1); v.Letter(U' '); assert(v.Text().empty());
	}
	{
		namespace fs = std::filesystem;
		const fs::path r = "companions-proof";
		fs::remove_all(r);
		const auto build = [&](const char* id, const char* ini, bool profile) {
			fs::create_directories(r / id);
			if (ini) std::ofstream(r / id / "companion.ini") << ini;
			if (profile) std::ofstream(r / id / "profile.txt") << "x";
			Companion k;
			return std::pair{ Companion::Read(fs::absolute(r / id), k), k };
		};
		const auto [et, ct] = build("lock", "[Companion]\nname=A\nplugin=A.esp\nreference=1\nlocks=Expert\nterminals=no\n", true);
		assert(et.empty() && ct.locks == 3 && ct.terminals == 0);
		assert(!build("lock", "[Companion]\nname=A\nplugin=A.esp\nreference=1\nlocks=5\n", true).first.empty());
		assert(!ct.knowsSecrets && build("lock", "[Companion]\nname=A\nplugin=A.esp\nreference=1\nknowsSecrets=yes\n", true).second.knowsSecrets);
		fs::remove_all(r / "lock");
		const auto [e1, c1] = build("good", "[Companion]\nname=Curie\nplugin=A.esp\nreference=0x00102249\naddressMale=monsieur\n", true);
		assert(e1.empty() && c1.id == "good" && c1.name == "Curie" && c1.ref == 0x102249 && c1.he == "monsieur" && c1.she.empty() && c1.locks == -1 && c1.terminals == -1);
		assert(!build("no-profile", "[Companion]\nname=A\nplugin=A.esp\nreference=1\n", false).first.empty());
		assert(!build("no-ini", nullptr, true).first.empty());
		assert(!build("bad-ref", "[Companion]\nname=A\nplugin=A.esp\nreference=12zz\n", true).first.empty());
		assert(!build("no-ref", "[Companion]\nname=A\nplugin=A.esp\n", true).first.empty());
		assert(!build("Uppercase", "[Companion]\nname=A\nplugin=A.esp\nreference=1\n", true).first.empty());
		assert(Companion::Folders(r).size() == 6 && Companion::Folders("missing").empty());
		assert(!Companion::ValidId("..") && !Companion::ValidId("a/b") && !Companion::ValidId("a\\b") && !Companion::ValidId(""));
		fs::remove_all(r);
		Companion k;
		const auto errorText = Companion::Read(fs::path("../package/F4SE/Plugins/FullAICompanions/companions/codsworth"), k);
		assert((errorText.empty() && k.name == "Codsworth" && k.ref == 0x1CA7D && k.she == "mum" && k.keep.size() == 8 && k.keep[0] == 0x65FC0 && k.keep[7] == 0x65FC8));
	}
	{
		namespace fs = std::filesystem;
		Companion k;
		const auto errorText = Companion::Read(fs::path("../package/F4SE/Plugins/FullAICompanions/companions/curie"), k);
		assert((errorText.empty() && k.name == "Curie" && k.ref == 0x102249 && k.she == "madame" && k.gift == 0x16FBCB && k.keep.size() == 5));
	}
	{	// what the companion heard from the game
		util::Heard o;
		assert(o.Put("Preston Garvey", "We need\nhelp.", "October 23, 2287, 10 AM, Concord"));
		assert(o.newOnes.size() == 2 && o.newOnes[0] == "(October 23, 2287, 10 AM, Concord)" && o.newOnes[1] == "Preston Garvey: We need help.");
		assert(!o.Put("Preston Garvey", "We need help.", "x"));
		assert(o.Put("Player", "Of course.", "October 23, 2287, 10 AM, Concord") && o.newOnes.size() == 3);
		assert(o.Put("Player", "Later.", "October 23, 2287, 12 PM, Concord") && o.newOnes.size() == 5);
		assert(o.Put("Hancock", "Hey.", "October 23, 2287, 12 PM, Goodneighbor") && o.newOnes.size() == 7);
		assert(o.Send().size() == 7 && o.newOnes.empty());
		assert(o.Put("Hancock", "Bye.", "October 23, 2287, 3 PM, Goodneighbor"));
		assert(util::Data(287, 10, 23) == "October 23, 2287" && util::Data(287, 12, 1) == "December 1, 2287" && util::Data(288, 1, 31) == "January 31, 2288");
		assert(util::Hour(0) == "12 AM" && util::Hour(9.99F) == "9 AM" && util::Hour(12) == "12 PM" && util::Hour(14.8F) == "2 PM" && util::Hour(24) == "12 AM");
		assert(facts::AlreadyCounts("cat_event_picklock_topic") == facts::DeedsDone && facts::AlreadyCounts("cat_event_steal_topic") == facts::Crime && facts::AlreadyCounts("cat_event_swim_topic") == facts::GROUPS);
		assert(facts::PickedUp("cat_event_lootjunk_topic") && facts::PickedUp("cat_event_lootcorpse_topic") && !facts::PickedUp("cat_event_steal_topic") && !facts::Which("Bobbleheads Collected") && !facts::Which("Plants Harvested"));
		std::map<std::string, util::Heard> t{ { "codsworth", o } };
		const auto v = util::ReadHeard(util::WriteHeard(t));      // the save takes those not confirmed yet
		assert(v.size() == 1 && v.at("codsworth").newOnes.size() == 9 && v.at("codsworth").newOnes.back() == "Hancock: Bye.");
		assert(o.Send().size() == 9);
		assert(o.Note("The player laughed.", "Day 1, 13:00, Goodneighbor") && !o.Note("The player laughed.", "x") && o.newOnes.size() == 1 && o.newOnes[0] == "(Day 1, 13:00, Goodneighbor. The player laughed.)");
		assert(o.Look().size() == 10 && o.newOnes.size() == 1 && o.sent.size() == 9);
		for (int i = 0; i < 300; ++i) o.Put("A", "line " + std::to_string(i), "x");
		assert(o.newOnes.size() == 60 && o.newOnes.back() == "A: line 299" && util::ReadHeard("junk\n\x02../x\nA: b\n").empty());
	}
	{	// names of the radio's songs
		using music::Title;
		assert(Title("Data\\Sound\\FX\\MUS\\Radio\\DiamondCity\\MUS_Radio_Diamond_SkeeterDavis_TheEndOfTheWorld.wav") == "Skeeter Davis, The End Of The World");
		assert(Title("a\\MUS_Institute_Bach_SuiteInEMinorBWV996.wav") == "Bach, Suite In E Minor BWV996");
		assert(Title("MUS_Magnolia_TrainTrain_RADIO.wav") == "Magnolia, Train Train" && Title("MUS_Radio_RedEye_01_GimmieWhatYouGot.wav") == "Red Eye, Gimmie What You Got");
		assert(Title("MUS_Radio_Diamond_TexBenekeAWonderfulGuy.wav") == "Tex Beneke A Wonderful Guy" && Title("MUS_EasyCityDowns_Rabbit_A_Reveille.wav") == "Reveille");
		assert(Title("MUS_Radio_Minutemen_01.wav").empty() && Title("MUS_Minutemen_Test05_TEST.wav").empty() && Title("UI_PipBoy_Radio_Beacon_Header_01.wav") == "-" && Title("xxx_placeholder_silence.wav") == "-");
		assert(Title("Music\\Frank Sinatra - Summer Wind.xwm") == "Frank Sinatra - Summer Wind" && Title("") == "-");
		music::Names n;
		const auto game = std::getenv("Fallout4Path");  // without the game installed, this part does not run
		const std::filesystem::path d = std::filesystem::path(game ? game : "") / "Data";
		music::Read(d / "Fallout4.esm", n);
		music::Read(d / "DLCNukaWorld.esm", n);
		music::Read(d / "missing.esm", n);
		assert(!game || n.size() > 5000 && n.at({ "fallout4.esm", 0x1A7FF1 }) == "Skeeter Davis, The End Of The World" && n.at({ "fallout4.esm", 0x12DA4F }) == "Nat King Cole, Orange Colored Sky");
		assert(!game || std::any_of(n.begin(), n.end(), [](const auto& x) { return x.first.first == "dlcnukaworld.esm" && x.second == "Red Eye, One Last Score"; }));
	}
	{
		Trail r;
		const auto p = [](float x, float y, float z) { return Trail::Period{ x * 70, y * 70, z * 70 }; };
		assert(r.Text(p(0, 0, 0), p(0, 0, 0), 1, 5, 2).empty());
		for (int i = 0; i < 12; ++i) {
			r.Note(p(100, 5.0F * static_cast<float>(i), 0), p(98, 5.0F * static_cast<float>(i) - 3, 1), 1, 2);
		}
		assert(r.Text(p(100, 60, 0), p(98, 57, 1), 1, 5, 2) == " Recent movement: positions every 2 seconds, oldest first, as (east, north, up) in meters from where the player is now. Player: (0,-25,0) (0,-20,0) (0,-15,0) (0,-10,0) (0,-5,0), now (0,0,0). You: (-2,-28,1) (-2,-23,1) (-2,-18,1) (-2,-13,1) (-2,-8,1), now (-2,-3,1). So the player is running north, and you are running north.");
		assert(Trail::WalkOn(p(0, 0, 0), p(-6, 0, 3), 4) == "walking west, going up" && Trail::WalkOn(p(0, 0, 0), p(0, 0, -9), 2) == "going straight down" && Trail::WalkOn(p(0, 0, 0), p(0.2F, 0, 0), 2) == "standing still" && Trail::WalkOn(p(0, 0, 0), p(-20, -20, 0), 4) == "sprinting southwest");
		assert(r.Text(p(100, 60, 0), p(98, 57, 1), 2, 5, 2).empty() && r.Text(p(9000, 60, 0), p(98, 57, 1), 1, 5, 2).empty());  // another place; too far to have walked
		r.Note(p(9000, 0, 0), p(9000, 1, 0), 1, 2);
		assert(r.Text(p(9000, 0, 0), p(9000, 1, 0), 1, 5, 2).empty());
		for (int i = 0; i < 4; ++i) { r.Note(p(9000, 0, 0), p(9000, 1, 0), 1, 2); }
		assert(r.Text(p(9000, 0, 0), p(9000, 1, 0), 1, 5, 2) == " For the last 10 seconds neither of you has moved.");
	}
	{
		facts::Account f;
		assert(f.EmptyOne() && !f.ReadyOne(1000000) && f.Text().empty());
		f.Put("the player killed", "Raider", "Day 3, 14:10, Concord", 1000);
		f.Put("the player picked a lock", {}, "Day 3, 14:11, Concord", 2000);
		f.Put("the player killed", "Raider", "Day 3, 14:12, Concord", 3000);
		f.Put("the player killed", "Raider Scum", "Day 3, 14:12, Concord", 3000);
		f.Put("the player killed", "Mongrel", "Day 3, 14:12, Concord", 4000);
		f.Put("the player picked a lock", {}, "Day 3, 14:13, Concord", 5000);
		f.Put("a blow crippled", "your left arm", "Day 3, 14:13, Concord", 5000, false);
		f.Put("a blow crippled", "your left arm", "Day 3, 14:13, Concord", 6000, false);  // announced twice, happened once
		assert(f.Text() == "What happened: the player killed Raider (x2), Raider Scum and Mongrel; the player picked a lock (x2); a blow crippled your left arm");
		assert(f.When() == "Day 3, 14:10, Concord" && !f.ReadyOne(25999) && f.ReadyOne(26000) && !f.ReadyOne(26000, 45000));
		f.Exchange("the player switched to", "Pipe Pistol", "x", 6000);
		f.Exchange("the player switched to", "Laser Rifle", "x", 6000);
		assert(f.Text().ends_with("; the player switched to Laser Rifle"));
		f.Forget();
		f.Put("the player took off", "Vault Suit", "x", 1, false);
		assert(!f.TakeOut("the player took off", "Hat") && f.TakeOut("the player took off", "Vault Suit") && f.EmptyOne());
		for (int i = 0; i < 100; ++i) { f.Put("the player killed", "Enemy Number " + std::to_string(i), "x", 1); }
		for (int i = 0; i < 100; ++i) { f.Put("deed " + std::to_string(i), {}, "x", 1); }
		assert(f.Text().size() <= facts::Account::MAX + 20 && f.Text().find("Enemy Number 7") != std::string::npos && f.Text().find(" and others") != std::string::npos && f.ReadyOne(2));  // full: goes out at once
		assert(facts::Which("Mines Disarmed")->group == facts::DeedsDone && facts::Which("Critical Strikes")->group == facts::Criticals && !facts::Which("Hours Slept") && !facts::Which(nullptr));
		for (const auto& k : facts::TALLIES) { assert(facts::Which(k.name) == &k && std::string(k.sentence).find_first_of("<>[]()\n") == std::string::npos); }
		for (std::size_t i = 0; i < facts::GROUPS; ++i) { assert(std::string(facts::OPTIONS[i]).starts_with(facts::Unreal(i) ? "bUnreal" : "bFact")); }
		util::Heard o;
		assert(o.Note("What happened: the player killed Raider", "Day 3, 14:10, Concord") && o.newOnes.back() == "(Day 3, 14:10, Concord. What happened: the player killed Raider)");
	}
	{
		std::ifstream f("../package/F4SE/Plugins/FullAICompanions/gestures/game.txt"); std::vector<gestures::SetOf> c; gestures::Read(f, c);
		assert(c.size() == 8 && c[0].name == "handy" && c[0].races.size() == 1 && c[0].races[0].number == 0x359F4 && c[0].gestures.size() == 19 && c[2].body == "actors\\character\\" && c[2].gestures.size() == 41 && c[7].gestures.size() == 35);
		const auto& d = c[0].gestures[14]; assert(d.name == "dust" && d.pieces.size() == 3 && d.pieces[1].number == 0x17B3B0 && d.pieces[1].waiting == 5 && d.pieces[1].file == "fallout4.esm" && d.pieces[2].waiting == 0);
		const auto x = gestures::Pieces("1A@My Mod.esp:2 2B@Other One.esl"); assert(x.size() == 2 && x[0].file == "my mod.esp" && x[0].waiting == 2 && x[1].file == "other one.esl" && gestures::Pieces("junk").empty() && gestures::Pieces("@").empty());
		std::istringstream m("[handy]\nwave = 1@a.esp\nBAD<x> = 1@a.esp\n[new]\nbody = actors\\x\\\n"); gestures::Read(m, c); assert(c.size() == 9 && c[0].gestures.size() == 20 && c[0].gestures.back().name == "wave");
	}
	{	// what the program beside needs to know about the game
		const auto o = game::Hello();
		assert(o.kind == channel::kHello && o.id == channel::VERSION && o.extra.starts_with("World.name=Fallout 4\n") && o.extra.find("\nWords.en= ") != std::string::npos && o.extra.size() < 60000 && o.extra.find('\r') == std::string::npos);
		{	// locks and terminals: only who knows how receives the order, and the refusal says why
			const lockOf::Knows cait{ 4, 0 }, until{ 2, 1 }, nothing{}, turnedOff{ 4, 4, false };
			assert(lockOf::Refuse(cait, 3, false, "Safe").empty() && lockOf::Refuse(cait, 0, true, "Terminal").ends_with("hack terminals.") && lockOf::Refuse(nothing, 0, false, "Safe").ends_with("pick locks."));
			assert(lockOf::Refuse(until, 1, false, "Safe").empty() && lockOf::Refuse(until, 2, false, "Safe") == "nothing: Safe is beyond you, locked: Expert." && lockOf::Refuse(until, 1, true, "T") != "");
			assert(lockOf::Refuse(cait, 4, false, "Safe").find("needs its key") != std::string::npos && !lockOf::Refuse(turnedOff, 0, false, "Safe").empty() && lockOf::StateOf(-1).empty());
			assert(lockOf::RemarkNote(cait).starts_with("You can pick locks. You do not know how to hack") && lockOf::RemarkNote(until).starts_with("You can pick locks up to Advanced. You can hack terminals up to Novice.") && lockOf::RemarkNote(nothing).find("locks or hack") != std::string::npos);
			assert(game::Actions(true, true, true).find("unlock") == std::string::npos && game::Actions(true, true, true, false, false, false, false, true, false).find("unlock {N}") != std::string::npos);
			assert(game::Actions(true, true, true, true, true, true, true, true, true).size() < 2000 && game::ActionNotes().size() + 1 + lockOf::RemarkNote(until).size() < 600);
		}
		{
			const auto with = [](bool a_j) { return game::Actions(true, true, true, true, true, true, true, true, true, a_j); };
			assert(with(false).find("join (") == std::string::npos && with(true).find("go somewhere with them), leave") != std::string::npos && game::ActionNotes(false).find("join") == std::string::npos && game::ActionNotes(false).ends_with("When you obey, put the tag first, before any word."));
			assert(game::AnimalActions(true).find("join") == std::string::npos);
		}
		assert(game::Actions(false, false, false).ends_with("go home)") && game::Actions(true, false, true).find("catch up") < game::Actions(true, false, true).find("leave settlement") && game::Actions(true, true, true).find('\n') == std::string::npos);
	}
	for (int i = 1; i < c; ++i) { auto a = util::ReadWav(*util::Read(v[i])); assert(a); std::printf("%s: %.2f s, %u Hz\n", v[i], a->SecondsOf(), a->rate); }
	assert(util::ContextUse("Codsworth", 3240, 8000, true) == "Codsworth: 3,240 of 8,000 tokens in use (41%)." && util::ContextUse("Curie", 2968, 12000, false) == "Curie: about 3,000 of 12,000 tokens in use (25%)." && util::ContextUse("Curie", 9000, 4000, true).ends_with("(100%).") && util::ContextUse("", 1, 8000, true).starts_with("Talk to") && util::ContextUse("Curie", 0, 8000, true).starts_with("Talk to"));
	assert(util::AcceptsTemperature(0, "") && util::AcceptsTemperature(3, "") && !util::AcceptsTemperature(5, "") && !util::AcceptsTemperature(6, "") && !util::AcceptsTemperature(7, "") && util::AcceptsTemperature(4, "") && util::AcceptsTemperature(4, "http://127.0.0.1:8080/v1/chat/completions") && !util::AcceptsTemperature(4, "https://x.y/v1/messages/?a=1") && !util::AcceptsTemperature(4, "https://x.y/v1/responses") && !util::AcceptsTemperature(4, "https://api.openai.com/v1/chat/completions"));
	{	// a question left in silence: only quiet time counts, and only once
		after::Silence s; std::uint64_t t = 1000; const auto run = [&](int a_steps, bool a_quiet, bool a_talks = false) { int n = 0; for (int i = 0; i < a_steps; ++i) { n += s.Step(t += 250, a_quiet, a_talks, 8000); } return n; };
		assert(run(100, true) == 0); s.Await(5, t); assert(run(20, false) == 0 && run(31, true) == 0 && run(40, false) == 0 && run(1, true) == 1 && run(200, true) == 0 && !s.Turn());
		s.Await(6, t); assert(run(600, false) == 0 && !s.Turn());  // too long in a menu or a fight: let go
		s.Await(8, t); assert(run(30, true) == 0 && run(1, false, true) == 0 && !s.Turn() && run(200, true) == 0);  // the player spoke: nothing left to wait for
		s.Await(9, t); assert(run(20, true) == 0 && run(40, false) == 0 && run(11, true) == 0 && run(1, true) == 1);  // opened the box, said nothing: it goes on
		s.Await(7, t); s.LetGo(); assert(run(100, true) == 0);
	}
	{	// the course of a fight, and its marks in what they heard
		after::Fight f; std::uint64_t t = 1000; std::vector<std::string> v;
		const auto run = [&](int a_steps, bool a_fights, bool a_search) { for (int i = 0; i < a_steps; ++i) { if (const auto m = f.Step(t += 250, a_fights, a_search)) { v.push_back(m); } } };
		f.Begin(false); run(9, false, false); assert(v.empty()); run(1, true, false); assert(v.size() == 1 && v[0] == "[Combat started]");
		run(20, true, false); run(8, true, true); run(4, true, false); run(10, false, false); run(3, true, false); assert(v.size() == 1);  // a second out of sight, or out of the fight, is nothing
		run(20, true, true); assert(v.size() == 2 && v[1].find("lost sight") != v[1].npos); run(20, true, false); assert(v.size() == 3 && v[2].find("again") != v[2].npos);
		run(17, false, false); assert(v.size() == 4 && v[3] == "[Combat ended]"); run(100, false, false); assert(v.size() == 4);
		f.Begin(true); run(40, false, false); assert(v.size() == 5 && v[4] == "[Combat ended]");  // a save made in the middle of a fight
		util::Heard h; assert(!h.InFight()); h.Mark(v[0]); h.Mark(v[1]); h.Mark(v[2]); assert(h.InFight() && h.newOnes.size() == 2 && h.newOnes[1] == v[2]);
		h.Note("What happened: the player killed Raider", "Day 1"); h.Mark(v[3]); assert(!h.InFight() && h.newOnes.size() == 4 && h.Send().size() == 4 && !h.InFight()); h.Mark(v[0]); assert(h.InFight());
	}
	{	// the player's talk with somebody else: what is a conversation and what is not
		const auto talk = [](int a_mine, int a_theirs, int a_paid, bool a_shopInside, bool a_shopAfter) {
			after::Talk c; after::Talk::Now n{ 1000, 0, false, 100, 7, 20 }; std::uint32_t r = 0; int times = 0;
			const auto step = [&] { n.time += 250; if (const auto x = c.Step(n)) { r = x; ++times; } };
			step(); n.whom = 0xAB; step(); n.mine += a_mine; n.theirs += a_theirs; n.caps -= a_paid; n.trading = a_shopInside; step(); n.trading = false;
			n.whom = 0; step(); step(); n.whom = 0xAB; step(); n.whom = 0; step(); assert(!r);  // a breath between two lines is not the end
			n.trading = a_shopAfter; step(); n.trading = false; for (int i = 0; i < 40; ++i) { step(); }
			assert(times <= 1); return r;
		};
		assert(talk(3, 6, 0, false, false) == 0xAB && talk(2, 1, 0, false, false) == 0xAB && talk(1, 4, 0, false, false) == 0xAB && talk(6, 9, 250, false, false) == 0xAB);
		assert(!talk(0, 5, 0, false, false) && !talk(1, 2, 0, false, false) && !talk(3, 6, 0, true, false) && !talk(3, 6, 0, false, true) && !talk(2, 3, 40, false, false));
	}
	std::puts("ALL RIGHT");
}
