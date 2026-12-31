#pragma once
// The remarks the game triggers by itself. Every line of a character goes through AIProcess::ProcessResponse, with the sentence and the
// recording already chosen. There the original is silenced (the game still thinks it was said, with everything that moves inside) and
// the companion says one of ours. The recording that was going to play goes only to whoever makes the voice, as intonation; whoever writes the text never sees the sentence.
// Addresses: Fallout 4 1.10.163.
#include "world.h"
#include "util.h"

#include <atomic>
#include <fstream>
#include <functional>
#include <map>
#include <set>

namespace remarks
{
	struct Answer  // DialogueResponse
	{
		RE::BSFixedStringCS text;  // 00
		std::byte pad08[0x10];
		RE::BSFixedString sound;      // 18
	};
	static_assert(offsetof(Answer, sound) == 0x18);

	struct Item  // DialogueItem
	{
		RE::BSTArray<Answer*> answers;  // 00
		RE::TESTopicInfo* info;             // 18
		RE::TESTopic* theme;                 // 20
		std::byte pad28[0x10];
		std::int32_t currentOne;                 // 38: which of the responses is being said
	};
	static_assert(offsetof(Item, currentOne) == 0x38);
	static_assert(offsetof(Item, info) == 0x18);

	struct Request
	{
		RE::TESTopicInfo* info{ nullptr };
		RE::TESTopic* theme{ nullptr };
		std::string moment, sound, sentence, remarkNote;  // note: what is written down if they keep it to themselves; empty = nothing worth it
	};

	inline std::map<std::string, std::string> g_occasions;       // the game's reason -> a sentence for the model; read only after loading
	inline std::set<std::uint32_t> g_keep;                     // lines that announce something real: they stay the game's own
	inline std::atomic<const RE::TESTopicInfo*> g_pass{ nullptr };  // this one is the original we ordered ourselves
	inline std::atomic<std::uint64_t> g_playerSaid{ 0 };
	inline std::atomic<bool> g_places{ true }, g_deeds{ true }, g_idleness{ true }, g_fights{ true };  // in the MCM: which to replace

	enum class Destination { Original, Note, Exchange };
	// Filled in by main.cpp. decideOn: what to do with an automatic line of this actor; ask: the exchange, called from whatever thread.
	inline std::function<Destination(RE::Actor*, bool)> decide;  // the second: it touched the affinity, so they do not keep it to themselves
	inline std::function<std::string(RE::Actor*)> opinion;   // what they thought of what just happened, with the reason; empty = nothing
	inline std::function<void(RE::Actor*, Request)> ask, note;
	inline std::function<bool(const std::string&)> repeatedOne;  // does this reason already become a note some other way?

	constexpr auto MUTED = "Data\\Sound\\Voice\\FullAICompanions\\silent.wav";

	// "key = sentence", one per line; # starts a comment.
	inline std::map<std::string, std::string> ReadPairs(const std::filesystem::path& a_p)
	{
		std::map<std::string, std::string> r;
		std::ifstream f(a_p);
		for (std::string l; std::getline(f, l);) {
			const auto i = l.find('=');
			if (l.starts_with('#') || i == l.npos) {
				continue;
			}
			const auto clean = [](std::string s) {
				const auto a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
				return a == s.npos ? std::string{} : s.substr(a, b - a + 1);
			};
			auto k = clean(l.substr(0, i)), v = clean(l.substr(i + 1));
			std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (!k.empty() && !v.empty()) {
				r[k] = v;
			}
		}
		return r;
	}

	inline std::string Occasion(const std::string& a_k)
	{
		const auto i = g_occasions.find(a_k);
		return i == g_occasions.end() ? std::string{} : i->second;
	}

	inline std::string Lowercase(const char* a_t)
	{
		std::string k(a_t ? a_t : "");
		std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return k;
	}

	// The name the game gives the reason, and what it means.
	struct Trigger
	{
		std::string name, sentence;
		bool place{ false };
	};

	// Is a condition alone true now for whoever is talking?
	inline bool Valid(const RE::TESConditionItem& a_c, RE::Actor* a_it)
	{
		alignas(RE::TESConditionItem) std::byte b[sizeof(RE::TESConditionItem)];
		std::memcpy(b, &a_c, sizeof(b));
		std::memset(b, 0, sizeof(void*));  // without the next one of the list
		RE::TESConditionItem* bare = reinterpret_cast<RE::TESConditionItem*>(b);
		return reinterpret_cast<bool (*)(RE::TESConditionItem**, RE::TESObjectREFR*, RE::TESObjectREFR*)>(world::Rva(0x72AF80))(&bare, a_it, RE::PlayerCharacter::GetSingleton());
	}

	// How the game chose this line within the topic: by the conditions of its group and by its own. The places and the animals
	// come from markers the game spread over the map (SAS_ and SAE_), kept in variables of the followers' script.
	inline std::vector<Trigger> Becauses(const RE::TESTopicInfo* a_i, RE::Actor* a_it)
	{
		std::vector<Trigger> r;
		const auto put = [&](std::string a_called, std::string a_sentence, const std::string& a_in = {}, bool a_place = false) {
			if (const auto i = a_sentence.find("{}"); i != a_sentence.npos) {
				if (a_in.empty()) {
					return;
				}
				a_sentence.replace(i, 2, a_in);
			}
			if (!a_sentence.empty() && std::none_of(r.begin(), r.end(), [&](const Trigger& g) { return g.sentence == a_sentence; })) {
				r.push_back({ std::move(a_called), std::move(a_sentence), a_place });
			}
		};
		const auto group = reinterpret_cast<RE::TESTopicInfo* (*)(const RE::TESTopicInfo*)>(world::Rva(0x621400))(a_i);
		for (const auto info : { static_cast<const RE::TESTopicInfo*>(group), a_i }) {
			int n = 0;
			for (auto c = info ? info->objConditions.head : nullptr; c && n < 64; c = c->next, ++n) {
				const auto& d = c->data;
				const auto f = static_cast<int>(d.functionData.function.underlying());
				const bool same = d.condition == RE::ENUM_COMPARISON_CONDITION::kEqual;
				const auto g = d.valueIsGlobal ? d.global : nullptr;
				const std::string mark = g && g->formEditorID.c_str() ? g->formEditorID.c_str() : "";
				if (f == 629 && same && !mark.empty() && d.functionData.param[1]) {  // GetVMQuestVariable
					const auto v = static_cast<const RE::BSStringT<char>*>(d.functionData.param[1])->c_str();
					const auto name = Lowercase(mark.c_str()), var = Lowercase(v);
					if (!Valid(*c, a_it)) {
						continue;
					}
					if (name.starts_with("sae_")) {
						put(mark + ", " + v, Occasion(var), Occasion(name), true);
					} else {
						put(mark, Occasion(name), {}, true);
					}
				} else if (f == 14 && same && mark.starts_with("CA_T") && Valid(*c, a_it)) {  // GetValue: how much they like the player
					put(mark, Occasion(Lowercase(mark.c_str())));
				} else if ((f == 56 || f == 58 || f == 59 || f == 543) && info == a_i && d.functionData.param[0]) {  // about a quest
					const auto q = static_cast<RE::TESForm*>(d.functionData.param[0]);
					if (q->Is(RE::ENUM_FORM_ID::kQUST) && std::none_of(r.begin(), r.end(), [](const Trigger& x) { return x.name == "quest"; })) {
						put("quest", Occasion("quest"), world::Name(q));
					}
				} else if (same && !g && d.value == 1.0F) {
					const auto name = f == 62 ? "IsRaining" : f == 757 ? "IsTimeSpanSunrise" : f == 758 ? "IsTimeSpanMorning" : f == 759 ? "IsTimeSpanAfternoon" : f == 760 ? "IsTimeSpanEvening" : "";
					if (*name) {
						put(name, Occasion(Lowercase(name)));
					}
				}
			}
		}
		return r;
	}

	// The reason, with the name the game gives it. Empty = it is not an automatic remark, or it is one we do not know: the game's own stays.
	inline std::string Reason(const RE::TESTopicInfo* a_i, const RE::TESTopic* a_t, RE::Actor* a_it, std::string& a_remarkNote)
	{
		const int kind = a_t->data.type, sub = a_t->data.subtype;
		if (kind == 7 && (sub == 104 || sub == 88)) {
			const auto p = Becauses(a_i, a_it);
			const bool place = std::any_of(p.begin(), p.end(), [](const Trigger& g) { return g.place; });
			if (!(place ? g_places : g_idleness)) {
				return {};
			}
			std::string name = sub == 104 ? "idle" : "hello", sentence = p.empty() || sub == 88 ? Occasion(name) : std::string{};
			if (Occasion(name).empty()) {
				return {};
			}
			for (const auto& g : p) {
				name += ", " + g.name;
				sentence += (sentence.empty() ? "" : " ") + g.sentence;
				if (g.place) {  // what crossed their mind did not happen; what they noticed in the place did
					a_remarkNote += (a_remarkNote.empty() ? "" : " ") + g.sentence;
				}
			}
			logger::info("reason: {}", name);
			return sentence;
		}
		if (kind == 5 && (sub == 0x43 || sub == 0x45)) {
			const auto k = sub == 0x43 ? "combat over" : "enemy lost";
			const auto f = g_fights ? Occasion(k) : std::string{};
			logger::info("reason: {}", k);
			a_remarkNote = repeatedOne && repeatedOne(k) ? std::string{} : f;
			return f;
		}
		if (kind == 0 && sub == 0 && a_t->subtypeKeyword) {
			const std::string name(a_t->subtypeKeyword->formEditorID.c_str() ? a_t->subtypeKeyword->formEditorID.c_str() : "");
			const auto k = Lowercase(name.c_str());
			const auto f = (k.starts_with("aot_") ? g_places : g_deeds) ? Occasion(k) : std::string{};
			logger::info("reason: {}", name);
			a_remarkNote = repeatedOne && repeatedOne(k) ? std::string{} : f;
			return f;
		}
		return {};
	}

	// The file as it is in the game, loose or inside an archive. Empty = it does not exist.
	inline std::string File(const std::string& a_p, std::uint32_t a_most = 4 * 1024 * 1024)
	{
		alignas(16) std::byte b[0x40]{};
		reinterpret_cast<void* (*)(void*, const char*, bool, void*, bool)>(world::Rva(0x1B93740))(b, a_p.c_str(), false, nullptr, true);
		std::string r;
		if (const auto s = *reinterpret_cast<std::byte**>(b + 0x10)) {
			const auto n = *reinterpret_cast<std::uint32_t*>(s + 8);
			if (n > 44 && n < a_most) {
				r.resize(n);
				const auto read = (*reinterpret_cast<std::uint64_t (***)(void*, void*, std::uint64_t)>(b))[5];
				r.resize(std::min<std::uint64_t>(read(b, r.data(), n), n));
			}
		}
		reinterpret_cast<void (*)(void*)>(world::Rva(0x1B93A00))(b);
		return r;
	}

	// a_p as the game writes it ("Data\Sound\Voice\...xwm"); in the archive the same sound may have another extension.
	inline std::string Recording(std::string a_p)
	{
		std::string m = a_p;
		std::transform(m.begin(), m.end(), m.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		if (m.starts_with("data\\")) {
			a_p.erase(0, 5);
			m.erase(0, 5);
		}
		if (!m.starts_with("sound\\")) {
			a_p.insert(0, "Sound\\");
		}
		const auto period = a_p.rfind('.');
		if (period == a_p.npos) {
			return {};
		}
		for (const char* e : { "fuz", "xwm", "wav" }) {
			if (auto r = File(a_p.substr(0, period + 1) + e); !r.empty()) {
				return r;
			}
		}
		return {};
	}

	using reply_t = void(void*, Item*, RE::Actor*, RE::Actor*);
	inline reply_t* g_original = nullptr;

	// May run on any thread of the game: it only looks, silences and leaves the request.
	inline void Pass(Item* a_i, RE::Actor* a_it)
	{
		if (!a_i || !a_it || !a_i->info || !a_i->theme || a_i->answers.empty() || !a_i->answers[0] || a_i->currentOne > 0) {  // from the second sentence on the choice is already made
			return;
		}
		if (a_it == RE::PlayerCharacter::GetSingleton()) {
			g_playerSaid = GetTickCount64();
			return;
		}
		const auto firstOne = a_i->answers[0];
		if (std::string_view(firstOne->sound.c_str() ? firstOne->sound.c_str() : "") == MUTED) {
			return;  // the same line, already silenced, moving on
		}
		if (a_i->info == g_pass.load()) {
			g_pass = nullptr;
			return;
		}
		if (!decide || g_keep.contains(a_i->info->GetFormID()) || a_it->GetCurrentScene()) {
			return;
		}
		std::string remarkNote;
		auto reason = Reason(a_i->info, a_i->theme, a_it, remarkNote);
		// A greeting right after the player talks is an answer, not a remark; and the one that opens a scene has to open it.
		if (reason.empty() || GetTickCount64() - g_playerSaid < 4000 || reinterpret_cast<void* (*)(const RE::TESTopicInfo*)>(world::Rva(0x622620))(a_i->info)) {
			return;
		}
		const std::string sentence(firstOne->text.c_str() ? firstOne->text.c_str() : "");
		if (sentence.find_first_not_of(" \t\r\n") == sentence.npos) {
			return;
		}
		// The line the game says on gaining or losing affinity: the recording guides the voice, and whoever writes receives the reason and what they thought.
		std::string found;
		if (a_i->theme->data.type == 0 && a_i->theme->subtypeKeyword && Lowercase(a_i->theme->subtypeKeyword->formEditorID.c_str()).starts_with("cat_")) {
			found = opinion ? opinion(a_it) : std::string{};
		}
		const auto d = decide(a_it, !found.empty());
		if (d == Destination::Original) {
			return;
		}
		reason = found.empty() ? reason : found;
		Request p{ a_i->info, a_i->theme, std::move(reason), firstOne->sound.c_str() ? firstOne->sound.c_str() : "", sentence, std::move(remarkNote) };
		for (const auto r : a_i->answers) {
			if (r) {
				r->text = " ";
				r->sound = MUTED;
			}
		}
		if (d == Destination::Exchange && ask) {
			ask(a_it, std::move(p));
		} else if (d == Destination::Note && note && !p.remarkNote.empty()) {
			note(a_it, std::move(p));
		}
	}

	inline void Reply(void* a_p, Item* a_i, RE::Actor* a_it, RE::Actor* a_target)
	{
		Pass(a_i, a_it);
		g_original(a_p, a_i, a_it, a_target);
	}

	// The game's line, as it would be: for when ours did not come out. Main thread only.
	inline void Say(RE::Actor* a_it, const Request& a_p)
	{
		if (!a_it || !a_it->currentProcess || !a_p.info || !a_p.theme || a_it->GetCurrentScene()) {
			return;
		}
		g_pass = a_p.info;
		reinterpret_cast<bool (*)(void*, RE::Actor*, RE::TESTopic*, RE::TESTopicInfo*, bool, bool, bool, bool)>(world::Rva(0xE2AAA0))(a_it->currentProcess, a_it, a_p.theme, a_p.info, false, false, false, false);
	}

	// Needs 14 + 14 bytes of the trampoline. Does not turn on if another mod already touched it.
	inline bool TurnOn()
	{
		constexpr std::uint8_t WAIT_LIMIT[]{ 0x48, 0x89, 0x5C, 0x24, 0x18, 0x56, 0x57, 0x41, 0x56 };
		const auto where = world::Rva(0xE51FC0);
		if (std::memcmp(reinterpret_cast<const void*>(where), WAIT_LIMIT, sizeof(WAIT_LIMIT)) != 0) {
			return false;
		}
		auto& t = F4SE::GetTrampoline();
		const auto g = static_cast<std::uint8_t*>(t.allocate(5 + 14));
		std::memcpy(g, WAIT_LIMIT, 5);
		constexpr std::uint8_t SKIP[]{ 0xFF, 0x25, 0, 0, 0, 0 };
		std::memcpy(g + 5, SKIP, sizeof(SKIP));
		const std::uint64_t comeBack = where + 5;
		std::memcpy(g + 11, &comeBack, 8);
		g_original = reinterpret_cast<reply_t*>(g);
		t.write_branch<5>(where, &Reply);
		return true;
	}

	// The player standing and looking at the same companion. Call on the main thread, several times a second; true only once.
	class Stare
	{
	public:
		// a_whom: 0 = not looking at a companion, or it is not the time. It only counts again after looking elsewhere.
		bool Look(float a_x, float a_y, std::uint32_t a_whom, std::uint64_t a_now, std::uint64_t a_enough)
		{
			const bool standing = std::hypot(a_x - x, a_y - y) < 6;
			x = a_x;
			y = a_y;
			if (a_whom && a_whom == whom && standing) {
				seen = a_now;
				if (already || a_now - since < a_enough) {
					return false;
				}
				return already = true;
			}
			if (whom && a_now - seen < 700) {
				return false;  // a blink does not reset the count
			}
			whom = a_whom;
			since = seen = a_now;
			already = false;
			return false;
		}

	private:
		std::uint32_t whom{ 0 };
		std::uint64_t since{ 0 }, seen{ 0 };
		float x{ 0 }, y{ 0 };
		bool already{ false };
	};
}
