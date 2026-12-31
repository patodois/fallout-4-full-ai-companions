#pragma once
// What the game announces when it happens. Each notice arrives at any time and on any thread: here only who and what are noted, and the main thread
// decides later which companions noticed it and how each would tell it. Addresses: Fallout 4 1.10.163.
#include "facts.h"
#include "world.h"
#include "util.h"
#include <array>
#include <cstring>

namespace events
{
	using facts::Group;
	inline std::array<std::atomic<bool>, facts::GROUPS> g_see{};
	inline std::atomic<bool> g_valid{ false };             // inside a session, and not in the middle of a load
	inline std::atomic<std::uint64_t> g_since{ 0 };       // before this the game is only tidying up: it dresses everyone, redoes its sums

	enum class Kind
	{
		Death,
		Dropped,
		Member,
		Trap,
		Healed,
		Pocket,
		DressedUp,
		Slept,
		Waited,
		Quest,
		Account,
		Law,
		Found,
		Link,
		LevelOf,
		Armor,
		Arrived
	};
	struct Raw
	{
		Kind kind;
		RE::ObjectRefHandle a{}, b{};
		std::uint32_t form{ 0 };
		int n{ 0 };
		bool yes{ false };
		const char* sentence{ nullptr };
		std::uint64_t when{ GetTickCount64() };
	};
	inline std::mutex g_guard;
	inline std::vector<Raw> g_rawOnes;

	inline bool Wants(Group a_g) { return g_see[a_g].load(std::memory_order_relaxed); }
	inline bool Now(Group a_g) { return g_valid && Wants(a_g) && GetTickCount64() > g_since; }
	inline void Store(Raw a_c)
	{
		std::scoped_lock l(g_guard);
		if (g_rawOnes.size() < 200) {
			g_rawOnes.push_back(a_c);
		}
	}
	template <class T>
	T Read(const std::byte* a_e, std::size_t a_that) { T v; std::memcpy(&v, a_e + a_that, sizeof(T)); return v; }
	inline RE::ObjectRefHandle HandleOf(RE::TESObjectREFR* a_r) { return a_r ? RE::ObjectRefHandle(a_r) : RE::ObjectRefHandle{}; }
	inline RE::ObjectRefHandle HandleOf(const std::byte* a_e, std::size_t a_that) { return HandleOf(Read<RE::TESObjectREFR*>(a_e, a_that)); }
	inline float Days()
	{
		const auto k = RE::Calendar::GetSingleton();
		return k && k->gameDaysPassed ? k->gameDaysPassed->value : 0;
	}

	// ------------------------------------------------------------ the notices
	// Only passes on what involves the player, a travelling companion or someone nearby: the rest of the map does not matter.
	inline void Death(const std::byte* a_e)
	{
		// The game announces it twice: on taking the final blow and when the body settles. The first is enough.
		if (Now(Group::Fight) && !Read<bool>(a_e, 0x10)) {
			Store({ .kind = Kind::Death, .a = HandleOf(a_e, 0), .b = HandleOf(a_e, 8) });
		}
	}
	inline void Dropped(const std::byte* a_e)
	{
		if (Now(Group::Fight)) {
			Store({ .kind = Kind::Dropped, .a = HandleOf(a_e, 0) });
		}
	}
	inline void Member(const std::byte* a_e)
	{
		const auto value = Read<RE::TESForm*>(a_e, 8);
		if (value && Now(Group::Fight)) {
			Store({ .kind = Kind::Member, .a = HandleOf(a_e, 0), .form = value->GetFormID() });
		}
	}
	inline void Trap(const std::byte* a_e)
	{
		if (Now(Group::Fight)) {
			Store({ .kind = Kind::Trap, .a = HandleOf(a_e, 0), .b = HandleOf(a_e, 8) });
		}
	}
	inline void Healed(const std::byte* a_e)
	{
		if (Now(Group::Day)) {
			Store({ .kind = Kind::Healed, .a = HandleOf(a_e, 0) });
		}
	}
	inline void Pocket(const std::byte* a_e)
	{
		if (Now(Group::Crime)) {
			Store({ .kind = Kind::Pocket, .a = HandleOf(a_e, 0) });
		}
	}
	inline void DressedUp(const std::byte* a_e)
	{
		const auto r = Read<RE::TESObjectREFR*>(a_e, 0);
		const auto f = Read<std::uint32_t>(a_e, 8);
		if (!r || !Now(Group::Day)) {
			return;
		}
		// Whoever is not the player changes clothes alone all the time, out of sight: it only counts when the player ordered it, in the item trade.
		const auto ui = RE::UI::GetSingleton();
		if (r != RE::PlayerCharacter::GetSingleton() && !(ui && ui->GetMenuOpen("ContainerMenu"))) {
			return;
		}
		Store({ .kind = Kind::DressedUp, .a = HandleOf(r), .form = f, .yes = Read<bool>(a_e, 0x12) });
	}
	inline std::atomic<float> g_layDown{ 0 }, g_satDown{ 0 };
	inline void LayDown(const std::byte*) { g_layDown = Days(); }
	inline void SatDown(const std::byte*) { g_satDown = Days(); }
	inline int Hours(float a_from) { return a_from > 0 ? static_cast<int>((Days() - a_from) * 24.0F + 0.5F) : 0; }
	inline void StoodUp(const std::byte* a_e)
	{
		if (Now(Group::Day)) {
			Store({ .kind = Kind::Slept, .n = Hours(g_layDown), .yes = Read<bool>(a_e, 0) });
		}
	}
	inline void Waited(const std::byte*)
	{
		if (Now(Group::Day)) {
			Store({ .kind = Kind::Waited, .n = Hours(g_satDown) });
		}
	}
	inline void Quest(const std::byte* a_e)
	{
		if (Now(Group::Day)) {
			Store({ .kind = Kind::Quest, .form = Read<std::uint32_t>(a_e, 8) });
		}
	}
	inline void Account(const std::byte* a_e)
	{
		if (!g_valid) {
			return;
		}
		const auto name = reinterpret_cast<const RE::BSFixedString*>(a_e)->c_str();
		if (const auto c = facts::Which(name); c && Now(c->group)) {
			Store({ .kind = Kind::Account, .sentence = c->sentence });
		}
	}

	// The game's own notice that someone changed place: who, from where, to where.
	inline void Arrived(const std::byte* a_e)
	{
		const auto fresh = Read<RE::BGSLocation*>(a_e, 0x10);
		for (auto l = Read<RE::BGSLocation*>(a_e, 8); l; l = l->parentLoc) {
			if (l == fresh) {
				return;  // only left a part of it, as from a house to the town
			}
		}
		if (fresh && Read<void*>(a_e, 0) == RE::PlayerCharacter::GetSingleton() && Now(Group::Arrival)) {
			Store({ .kind = Kind::Arrived, .form = fresh->GetFormID() });
		}
	}

	// The game keeps the list of who listens as pointers: these live until the process ends.
	template <void (*F)(const std::byte*)>
	struct ListenTo
	{
		virtual ~ListenTo() = default;
		virtual std::int32_t Arrive(const std::byte* a_e, void*)
		{
			F(a_e);
			return 0;
		}
	};
	// a_r: the game's own function that puts someone on the list of that notice.
	template <void (*F)(const std::byte*)>
	void Sign(std::uintptr_t a_r)
	{
		static ListenTo<F> e;
		reinterpret_cast<void (*)(void*)>(world::Rva(a_r))(&e);
	}

	// ------------------------------------------------------------ crime and story
	// Everything the game tells itself in order to start a quest goes through a single call, on the main thread.
	struct OfHistory
	{
		std::uint32_t id, position0;
		std::uint64_t member[6];
	};
	static_assert(sizeof(OfHistory) == 0x38 && sizeof(RE::ObjectRefHandle) == 4);
	using Account_t = void(void*, const OfHistory*);
	inline Account_t* g_history = nullptr;
	inline void History(void* a_t, const OfHistory* a_e)
	{
		g_history(a_t, a_e);
		if (!a_e || !g_valid) {
			return;
		}
		const auto e = [&](std::uintptr_t a_r) { return a_e->position0 == *reinterpret_cast<const std::uint32_t*>(world::Rva(a_r)); };
		const auto r = [&](std::size_t a_i) {
			RE::ObjectRefHandle h;
			std::memcpy(static_cast<void*>(&h), &a_e->member[a_i], 4);
			return h;
		};
		if (e(0x374AB18)) {  // CHRR: who, whom, before, after
			if (Now(Group::Relation)) {
				Store({ .kind = Kind::Link, .a = r(0), .b = r(1), .n = static_cast<std::int32_t>(a_e->member[3]) });
			}
			return;
		}
		if (!Now(Group::Crime)) {
			return;
		}
		// a = who it is about. yes: only counts when it is the player. n = 1: the sentence needs the name.
		if (e(0x374AB3C)) {  // TRES: owner, trespasser, place
			Store({ .kind = Kind::Law, .a = r(1), .yes = true, .sentence = "the player was somewhere they had no right to be" });
		} else if (e(0x374AB44)) {  // ARRT: guard, prisoner
			Store({ .kind = Kind::Law, .a = r(1), .yes = true, .sentence = "the player was arrested" });
		} else if (e(0x374AB30)) {  // JAIL
			Store({ .kind = Kind::Law, .sentence = "the player was put in a cell" });
		} else if (e(0x374AB38)) {  // ESJA
			Store({ .kind = Kind::Law, .sentence = "the player broke out of a cell" });
		} else if (e(0x374AB2C)) {  // PFIN: who pays, guard
			Store({ .kind = Kind::Law, .a = r(0), .yes = true, .sentence = "the player paid a fine" });
		} else if (e(0x374AB20)) {  // BRIB
			Store({ .kind = Kind::Law, .a = r(0), .n = 1, .sentence = "the player bribed" });
		} else if (e(0x374AB24)) {  // FLAT
			Store({ .kind = Kind::Law, .a = r(0), .n = 1, .sentence = "the player flattered" });
		} else if (e(0x374AB1C)) {  // INTM
			Store({ .kind = Kind::Law, .a = r(0), .n = 1, .sentence = "the player frightened" });
		} else if (e(0x374AB9C)) {  // DEAD: who found, the dead
			Store({ .kind = Kind::Found, .a = r(0), .b = r(1) });
		}
	}

	inline void TurnOn()
	{
		Sign<Death>(0x4356E0);
		Sign<Dropped>(0x435950);
		Sign<Member>(0x438240);
		Sign<Trap>(0x437A80);
		Sign<Healed>(0x438580);
		Sign<Pocket>(0x436DB0);
		Sign<DressedUp>(0x435C50);
		Sign<LayDown>(0x437560);
		Sign<StoodUp>(0x437660);
		Sign<SatDown>(0x437F60);
		Sign<Waited>(0x437FF0);
		Sign<Quest>(0x436F00);
		Sign<Account>(0x437910);
		Sign<Arrived>(0x434C10);
	}
	// Before the game starts: hooks the call of the story.
	inline bool StartHistory()
	{
		if (*reinterpret_cast<const std::uint8_t*>(world::Rva(0x7ED681)) != 0xE8) {
			return false;
		}
		g_history = reinterpret_cast<Account_t*>(F4SE::GetTrampoline().write_call<5>(world::Rva(0x7ED681), &History));
		return g_history != nullptr;
	}

	// ------------------------------------------------------------ how each one would tell it
	inline std::string Whom(const RE::Actor* a_me, const RE::TESObjectREFR* a_r)
	{
		return !a_r ? ""s : a_r == a_me ? "you"s : a_r == RE::PlayerCharacter::GetSingleton() ? "the player"s : world::Name(a_r->data.objectReference);
	}
	inline std::string OfWhom(const RE::Actor* a_me, const RE::TESObjectREFR* a_r)
	{
		const auto q = Whom(a_me, a_r);
		return q == "you" ? "your" : q.empty() ? "" : q + "'s";
	}
	// They saw it, or it was so close they could not miss it.
	inline bool Perceive(RE::Actor* a_me, RE::TESObjectREFR* a_r)
	{
		if (!a_r || a_r == a_me) {
			return a_r != nullptr;
		}
		const auto farAway = world::DistanceOf(a_me, a_r);
		return world::SamePlace(a_me, a_r) && (farAway < 600 || (farAway < 4200 && a_r->Is(RE::ENUM_FORM_ID::kACHR) && world::See(a_me, static_cast<RE::Actor*>(a_r))));
	}

	inline std::vector<std::uint32_t> g_deadOnes;  // the last ones to fall: finding their body is no news. Main thread only

	struct Spoken
	{
		std::string build, thing{};
		bool sum{ true }, exchange{ false };
		std::string undo{};  // if this just happened with the same thing, one cancels the other
	};

	inline std::optional<Spoken> Say(const Raw& a_c, RE::Actor* a_me, RE::PlayerCharacter* a_j)
	{
		const auto a = a_c.a.get(), b = a_c.b.get();
		const bool together = world::SamePlace(a_me, a_j) && world::DistanceOf(a_me, a_j) < 1800;
		const auto hours = [&] { return a_c.n > 0 ? fmt::format(FMT_STRING(" for {} {}"), a_c.n, a_c.n == 1 ? "hour" : "hours") : ""s; };
		switch (a_c.kind) {
		case Kind::Death: {
			const auto whom = Whom(a_me, a.get());
			if (!a || a.get() == a_j || a.get() == a_me || whom.empty() || !(b.get() == a_me || Perceive(a_me, a.get()))) {
				return {};
			}
			const auto author = Whom(a_me, b.get());
			return Spoken{ author.empty() || a == b ? "these died:" : author + " killed", (Wants(Group::Legendary) && world::Legendary(a.get()) ? "legendary " : "") + whom };
		}
		case Kind::Dropped: {
			const auto whom = Whom(a_me, a.get());
			if (!a || a.get() == a_j || whom.empty() || !Perceive(a_me, a.get())) {
				return {};
			}
			return Spoken{ whom + " went down, too hurt to go on" };
		}
		case Kind::Member: {
			const auto whom = a && a->Is(RE::ENUM_FORM_ID::kACHR) ? static_cast<RE::Actor*>(a.get()) : nullptr;
			const auto part = world::Member(a_c.form);
			const auto v = whom ? world::ValueOf(whom, a_c.form) : std::nullopt;
			if (!whom || !part || !v || *v > 0 || whom->IsDead(false) || OfWhom(a_me, whom).empty() || !Perceive(a_me, whom)) {
				return {};
			}
			return Spoken{ "a blow crippled", OfWhom(a_me, whom) + " " + part, false };
		}
		case Kind::Trap: {
			// The notice brings the trap and who fell into it: the character is one of the two.
			const auto whom = b && b->Is(RE::ENUM_FORM_ID::kACHR) ? b.get() : a && a->Is(RE::ENUM_FORM_ID::kACHR) ? a.get() : nullptr;
			if (!whom || Whom(a_me, whom).empty() || !Perceive(a_me, whom)) {
				return {};
			}
			return Spoken{ Whom(a_me, whom) + " walked into a trap", {}, false };
		}
		case Kind::Healed:
			return a && Perceive(a_me, a.get()) && !Whom(a_me, a.get()).empty() ? std::optional(Spoken{ "the player patched up", Whom(a_me, a.get()) }) : std::nullopt;
		case Kind::Pocket:
			return a && together && !Whom(a_me, a.get()).empty() ? std::optional(Spoken{ "the player was caught with a hand in the pocket of", Whom(a_me, a.get()) }) : std::nullopt;
		case Kind::DressedUp: {
			const auto f = RE::TESForm::GetFormByID(a_c.form);
			const auto name = world::Name(f);
			const bool me = a.get() == a_me;
			if (name.empty() || !together || !(me || a.get() == a_j)) {
				return {};
			}
			if (f->Is(RE::ENUM_FORM_ID::kARMO)) {
				const auto put = me ? "the player had you put on"s : "the player put on"s, takeOut = me ? "the player had you take off"s : "the player took off"s;
				return Spoken{ a_c.yes ? put : takeOut, name, false, false, a_c.yes ? takeOut : put };
			}
			if (!me && a_c.yes && f->Is(RE::ENUM_FORM_ID::kWEAP)) {
				return Spoken{ "the player switched to", name, false, true };
			}
			return {};
		}
		case Kind::Slept:
			return together ? std::optional(Spoken{ "the player slept" + hours() + (a_c.yes ? ", until something woke them" : ""), {}, false }) : std::nullopt;
		case Kind::Waited:
			return together ? std::optional(Spoken{ "the player waited around" + hours(), {}, false }) : std::nullopt;
		case Kind::Quest: {
			const auto q = world::Form<RE::TESQuest>(a_c.form);
			const auto name = world::QuestName(q);
			if (name.empty() || !world::Travels(a_me) || !world::InTheJournal(a_j, q)) {
				return {};
			}
			const bool finished = (q->data.flags >> 1) & 1;  // the same flag as IsQuestCompleted
			return Spoken{ finished ? "the player finished" : "the player got further with", "\"" + name + "\"", false };
		}
		case Kind::Account: {
			if (!together) {
				return {};
			}
			const auto place = a_c.n == 1 && a_j->currentLocation ? world::Name(a_j->currentLocation) : ""s;
			return a_c.n == 1 && place.empty() ? std::nullopt : std::optional(Spoken{ a_c.sentence, place });
		}
		case Kind::Law: {
			if (!together || (a_c.yes && a.get() != a_j)) {
				return {};
			}
			const auto whom = a_c.n ? Whom(a_me, a.get()) : ""s;
			return a_c.n && whom.empty() ? std::nullopt : std::optional(Spoken{ a_c.sentence, whom, false });
		}
		case Kind::Found: {
			// Whoever died a moment ago in front of them was already counted as a death.
			const auto whom = Whom(a_me, a.get()), dead = Whom(a_me, b.get());
			if (!a || !b || std::find(g_deadOnes.begin(), g_deadOnes.end(), b->GetFormID()) != g_deadOnes.end() || whom.empty() || dead.empty() || !Perceive(a_me, a.get()) || (a.get() != a_me && a.get() != a_j && world::Hostile(static_cast<RE::Actor*>(a.get()), a_j))) {
				return {};
			}
			return Spoken{ whom + " came across the body of", dead, false };
		}
		case Kind::Link: {
			constexpr const char* degrees[]{ "a sworn enemy", "an enemy", "a rival", "someone they dislike", "an acquaintance", "a friend", "someone they trust", "an ally", "the love of their life" };
			const auto other = a.get() == a_j ? b : b.get() == a_j ? a : nullptr;
			const auto whom = Whom(a_me, other.get());
			if (!other || whom.empty() || a_c.n < -4 || a_c.n > 4) {
				return {};
			}
			return Spoken{ (whom == "you" ? "you now count the player as "s : whom + " now counts the player as ") + degrees[a_c.n + 4], {}, false };
		}
		case Kind::Arrived: {
			const auto name = world::Name(RE::TESForm::GetFormByID(a_c.form));
			const bool travels = world::Travels(a_me);
			return name.empty() || !(together || travels) ? std::nullopt : std::optional(Spoken{ travels ? "you and the player came to" : "the player came to", name, false });
		}
		case Kind::LevelOf:
			return Spoken{ "the player reached level " + std::to_string(a_c.n), {}, false };
		case Kind::Armor:
			return together ? std::optional(Spoken{ a_c.yes ? "the player climbed into power armor" : "the player stepped out of their power armor", {}, false }) : std::nullopt;
		}
		return {};
	}

	// The notices ready to become a sentence. Changing clothes waits a little: getting into power armor puts on and takes off everything at once.
	inline std::vector<Raw> Collect(RE::PlayerCharacter* a_j)
	{
		static int levelOf = 0;
		static int inside = -1;
		static std::uint64_t changed = 0, session = 0;
		const auto now = GetTickCount64();
		std::vector<Raw> v;
		const int n = reinterpret_cast<std::uint16_t (*)(const RE::Actor*)>(world::Rva(0xD79E90))(a_j);
		const int d = RE::PowerArmor::ActorInPowerArmor(*a_j);
		if (session != g_since) {  // another save: what changed did not happen
			session = g_since;
			levelOf = n;
			inside = d;
		}
		if (n > levelOf && Now(Group::LevelOf)) {
			v.push_back({ .kind = Kind::LevelOf, .n = n });
		}
		if (d != inside) {
			changed = now;
			if (Now(Group::Day)) {
				v.push_back({ .kind = Kind::Armor, .yes = d != 0 });
			}
		}
		levelOf = n;
		inside = d;
		std::scoped_lock l(g_guard);
		std::erase_if(g_rawOnes, [&](const Raw& c) {
			if (c.kind == Kind::DressedUp) {
				if (now - c.when < 1500) {
					return false;
				}
				if (changed && now - changed < 5000) {
					return true;
				}
			}
			if (const auto m = c.kind == Kind::Death ? c.a.get() : nullptr) {
				g_deadOnes.push_back(m->GetFormID());
				if (g_deadOnes.size() > 64) {
					g_deadOnes.erase(g_deadOnes.begin());
				}
			}
			v.push_back(c);
			return true;
		});
		return v;
	}
	inline void Forget()
	{
		g_valid = false;
		std::scoped_lock l(g_guard);
		g_rawOnes.clear();
		g_deadOnes.clear();
	}
	inline void Begin()
	{
		g_since = GetTickCount64() + 5000;
		g_valid = true;
	}
}
