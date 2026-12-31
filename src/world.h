#pragma once
// What the companion notices of the game and what they can do in it. All on the main thread.
// The actions use the game's own scripts and functions, with its rules: affinity with the tastes and the wait of each
// companion, dismissal, distance, orders. Addresses: Fallout 4 1.10.163.
#include "game.h"
#include "lock.h"
#include "pointing.h"
#include "trail.h"
#include <cmath>
#include <cstddef>
#include <set>

namespace world
{
	namespace fs = std::filesystem;
	using Handle = RE::ObjectRefHandle;

	// Positions checked with the game's rebuilt code: if the library changes, it does not compile.
	static_assert(offsetof(RE::PlayerCharacter, objectives) == 0x7D8);
	static_assert(offsetof(RE::TESObjectCELL, references) == 0x70 && offsetof(RE::TESObjectCELL, spinLock) == 0xC0);
	static_assert(offsetof(RE::MiddleHighProcessData, equippedItems) == 0x288 && offsetof(RE::Actor, currentCombatTarget) == 0x380 && offsetof(RE::Actor, currentProcess) == 0x300);

	inline std::uintptr_t Rva(std::uintptr_t a_r) { return REL::Module::get().base() + a_r; }

	// ------------------------------------------------------------ calling the game's scripts
	using Variables = std::vector<RE::BSScript::Variable>;

	// The game expects a std::function from the old compiler: pointer at +18, call in the third function of the table.
	class Arguments
	{
	public:
		explicit Arguments(Variables a_v) :
			target(std::move(a_v)) { fn = &target; }
		Arguments(const Arguments&) = delete;
		const RE::BSTThreadScrapFunction<bool(RE::BSScrapArray<RE::BSScript::Variable>&)>& Stop() const { return *reinterpret_cast<const RE::BSTThreadScrapFunction<bool(RE::BSScrapArray<RE::BSScript::Variable>&)>*>(this); }

	private:
		struct Target
		{
			explicit Target(Variables a_v) :
				v(std::move(a_v)) {}
			virtual void* CopyOf(void*) { return nullptr; }
			virtual void* Move(void*) { return nullptr; }
			virtual bool CallOut(RE::BSScrapArray<RE::BSScript::Variable>& a_s)
			{
				for (const auto& x : v) {
					a_s.push_back(x);
				}
				return true;
			}
			virtual const void* Kind() const { return nullptr; }
			virtual void Erase(bool) {}
			virtual const void* PickUp() const { return nullptr; }
			Variables v;
		};
		std::byte blank[0x18]{};
		void* fn{ nullptr };  // 18
		Target target;
	};

	// With no notice back: an empty pointer in the format the game expects.
	inline const RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor>& NoReturn()
	{
		static void* const nothing = nullptr;
		return reinterpret_cast<const RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor>&>(nothing);
	}

	template <class T>
	RE::BSScript::Variable Var(T a_v)
	{
		RE::BSScript::Variable v;
		RE::BSScript::PackVariable(v, a_v);
		return v;
	}

	inline RE::BSScript::IVirtualMachine* Machine()
	{
		const auto g = RE::GameVM::GetSingleton();
		return g ? g->GetVM().get() : nullptr;
	}

	inline bool CallStatic(const char* a_script, const char* a_f, Variables a_v)
	{
		const auto vm = Machine();
		const Arguments a(std::move(a_v));
		return vm && vm->DispatchStaticCall(a_script, a_f, a.Stop(), NoReturn());
	}

	// A character, place or item handed to a script. The game refuses the whole call, with nothing but a line in its script log, unless the value
	// carries exactly the type the function declares: Codsworth is a "CodsworthReferenceScript", and "Actor" is what they ask for.
	template <class T>
	RE::BSScript::Variable As(const char* a_type, T* a_v)
	{
		static_assert(sizeof(RE::BSScript::Variable) == 16);  // type, then value
		auto v = Var(a_v);
		const auto vm = Machine();
		RE::BSTSmartPointer<RE::BSScript::ObjectTypeInfo> type;
		if (vm && v.is<RE::BSScript::Object>() && vm->GetScriptObjectType(a_type, type) && type) {
			*reinterpret_cast<const void**>(&v) = type.get();
		}
		return v;
	}

	// Function of a script already attached to a character or to a quest.
	template <class T>
	bool CallOut(T* a_whom, const char* a_script, const char* a_f, Variables a_v)
	{
		const auto vm = Machine();
		if (!vm || !a_whom) {
			return false;
		}
		const auto& p = vm->GetObjectHandlePolicy();
		const auto h = p.GetHandleForObject(RE::BSScript::GetVMTypeID<T>(), a_whom);
		RE::BSTSmartPointer<RE::BSScript::Object> o;
		if (h == p.EmptyHandle()) {
			return false;
		}
		if (!vm->FindBoundObject(h, a_script, false, o, false) || !o) {
			// Only the functions of the game itself can be attached now; a mod's script has to be there already.
			if (std::string_view(a_script) != "Actor" || !vm->CreateObject(a_script, o) || !o) {
				return false;
			}
			vm->GetObjectBindPolicy().BindObject(o, h);
		}
		const Arguments a(std::move(a_v));
		return vm->DispatchMethodCall(o, a_f, a.Stop(), NoReturn());
	}

	// ------------------------------------------------------------ readings
	template <class T>
	T* Form(std::uint32_t a_id)
	{
		const auto f = RE::TESForm::GetFormByID(a_id);
		return f ? f->As<T>() : nullptr;
	}

	inline std::optional<float> ValueOf(const RE::Actor* a_it, std::uint32_t a_value)
	{
		const auto v = Form<RE::ActorValueInfo>(a_value);
		return v ? std::optional(a_it->GetActorValue(*v)) : std::nullopt;
	}
	inline bool InTheFaction(const RE::Actor* a_it, std::uint32_t a_f)
	{
		const auto f = Form<RE::TESFaction>(a_f);
		return f && a_it->IsInFaction(f);
	}
	// 0x2D0 bit 26: travelling companion (the same check as the GetPlayerTeammate condition)
	inline bool Travels(const RE::Actor* a_it) { return (*reinterpret_cast<const std::uint32_t*>(reinterpret_cast<const std::byte*>(a_it) + 0x2D0) >> 26) & 1; }
	inline bool Hostile(RE::Actor* a_it, RE::PlayerCharacter* a_j) { return a_it->GetHostileToActor(a_j); }
	inline bool InCombat(const RE::Actor* a_it) { return a_it->IsInCombat(); }
	inline bool OfSomeone(RE::TESObjectREFR* a_r) { return reinterpret_cast<bool (*)(RE::TESObjectREFR*)>(Rva(0x410140))(a_r); }  // IsCrimeToActivate
	inline float DistanceOf(const RE::TESObjectREFR* a_it, const RE::TESObjectREFR* a_b)
	{
		const auto &p = a_it->data.location, &o = a_b->data.location;
		return std::hypot(p.x - o.x, p.y - o.y, p.z - o.z);
	}
	// Outdoors the cells are pieces of the same map; indoors, each one is a place.
	inline bool SamePlace(const RE::TESObjectREFR* a_it, const RE::TESObjectREFR* a_b)
	{
		const auto a = a_it->parentCell, b = a_b->parentCell;
		return a == b || (a && b && !a->IsInterior() && !b->IsInterior());
	}
	inline bool Mark(const RE::TESObjectREFR* a_r, std::uint32_t a_k)
	{
		const auto k = Form<RE::BGSKeyword>(a_k);
		return k && a_r->HasKeywordHelper(k, nullptr);
	}
	inline bool Legendary(const RE::TESObjectREFR* a_r) { return Mark(a_r, 0x1CF26C); }  // EncTypeLegendary
	constexpr std::pair<std::uint32_t, const char*> MEMBERS[]{ { 0x36C, "head" }, { 0x36D, "torso" }, { 0x36E, "left arm" }, { 0x36F, "right arm" }, { 0x370, "left leg" }, { 0x371, "right leg" } };
	inline const char* Member(std::uint32_t a_value)
	{
		for (const auto& [value, name] : MEMBERS) {
			if (value == a_value) {
				return name;
			}
		}
		return nullptr;
	}
	// Intimidation, Animal Friend and Wasteland Whisperer leave marks on whoever yielded, and take them away when it ends.
	inline std::atomic<bool> g_surrenderedOnes{ true }, g_legendary{ false }, g_caps{ false }, g_settlement{ false }, g_counts{ false }, g_levelOf{ false };
	inline const char* Surrendered(const RE::Actor* a_it)
	{
		const auto has = [&](std::uint32_t a_value) { const auto v = ValueOf(a_it, a_value); return v && *v >= 1; };
		return !g_surrenderedOnes ? nullptr : has(0xF362A) ? "gave in to the player and now does as the player says" : has(0x1C5050) ? "turned on its own side by the player" : has(0xE7726) ? "gave in to the player, standing down" : nullptr;
	}
	// Name without line breaks or signs that would confuse the list or the tags.
	inline std::string Cleaned(std::string_view a_t)
	{
		std::string s(a_t);
		std::erase_if(s, [](unsigned char c) { return c < 0x20 || c == '<' || c == '>' || c == '[' || c == ']' || c == '|'; });
		return s.substr(0, 60);
	}
	inline std::string Name(const RE::TESForm* a_f)
	{
		return Cleaned(a_f ? RE::TESFullName::GetFullName(*a_f) : ""sv);
	}

	inline std::string Race(const RE::Actor* a_it)
	{
		auto s = Name(a_it->race);
		std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(c < 0x80 ? std::tolower(c) : c); });
		return s;
	}

	inline std::string Weapon(const RE::Actor* a_it)
	{
		const auto m = a_it->currentProcess ? a_it->currentProcess->middleHigh : nullptr;
		if (!m) {
			return {};
		}
		RE::BSAutoLock l(m->equippedItemsLock);
		for (const auto& e : m->equippedItems) {
			if (e.item.object && e.equipIndex.index != 2 && e.item.object->Is(RE::ENUM_FORM_ID::kWEAP)) {  // 2 = the grenade, which is not in the hand
				return Name(e.item.object);
			}
		}
		return {};
	}

	// Drawing or already drawn; putting away and put away count as out of the hand.
	inline bool InTheHand(const RE::Actor* a_it)
	{
		return a_it->weaponState >= RE::WEAPON_STATE::kWantToDraw && a_it->weaponState <= RE::WEAPON_STATE::kDrawn;
	}

	// The clothes and armor on the body, without repeating.
	inline std::string Dress(const RE::TESObjectREFR* a_r, int a_max = 8)
	{
		std::string s;
		int n = 0;
		if (const auto i = a_r->inventoryList) {
			RE::BSAutoReadLock l(i->rwLock);
			for (const auto& e : i->data) {
				if (!e.object || !e.object->Is(RE::ENUM_FORM_ID::kARMO) || n == a_max) {
					continue;
				}
				for (auto p = e.stackData.get(); p; p = p->nextStack.get()) {
					if (p->IsEquipped()) {
						if (const auto t = Name(e.object); !t.empty() && s.find(t) == s.npos) {
							s += (n++ ? ", " : "") + t;
						}
						break;
					}
				}
			}
		}
		return s;
	}

	// The parts of a robot, as the workbench left them. Empty for whoever is not a robot.
	inline std::string Pieces(const RE::Actor* a_it)
	{
		const auto x = a_it->extraList ? a_it->extraList->GetByType<RE::BGSObjectInstanceExtra>() : nullptr;
		std::string s;
		int n = 0;
		if (x && x->values) {
			for (const auto& o : x->GetIndexData()) {
				const auto m = RE::TESForm::GetFormByID(o.objectID);
				const auto t = m && !o.disabled && m->Is(RE::ENUM_FORM_ID::kOMOD) ? Name(m) : ""s;
				if (n < 12 && !t.empty() && !t.starts_with("No ") && !t.starts_with("Empty") && s.find(t) == s.npos) {
					s += (n++ ? ", " : "") + t;
				}
			}
		}
		return s;
	}

	// Radiation, power armor and, in Survival, sleep. Hunger and thirst stay out: decision of the owner.
	inline std::atomic<bool> g_states{ true };

	// "a, b and c"
	inline std::string Join(const std::vector<std::string>& a_v)
	{
		std::string s;
		for (std::size_t i = 0; i < a_v.size(); ++i) {
			s += (i == 0 ? "" : i + 1 == a_v.size() ? " and " : ", ") + a_v[i];
		}
		return s;
	}

	// Only what can be seen from outside. Addictions, parasites and insomnia stay out: nobody sees that in others.
	inline std::string Visible(const RE::PlayerCharacter* a_j)
	{
		std::string s;
		std::vector<std::string> broken, woundedOnes;
		for (const auto& [value, name] : MEMBERS) {
			const auto f = Form<RE::ActorValueInfo>(value);
			const auto filled = f ? a_j->GetPermanentActorValue(*f) : 0.0F;
			if (filled > 0) {
				const auto v = a_j->GetActorValue(*f) / filled;
				(v <= 0.001F ? broken : woundedOnes).push_back(name);
				if (v > 0.4F) {
					woundedOnes.pop_back();
				}
			}
		}
		s += broken.empty() ? "" : " Crippled on the player: " + Join(broken) + ".";
		s += woundedOnes.empty() ? "" : " Badly hurt on the player: " + Join(woundedOnes) + ".";

		// ActiveEffect: 48 = which item or spell it came from, 84 = flags (bit 15 stopped, bit 18 already removed).
		const auto alcohol = Form<RE::BGSKeyword>(0x10C416), drug = Form<RE::BGSKeyword>(0xF4AE7);
		constexpr std::pair<std::uint32_t, const char*> diseases[]{ { 0x890, "feverish, with a wound that has gone bad" }, { 0x88F, "weak and pale" }, { 0x88C, "slow and listless" }, { 0x88D, "out of breath too soon" } };
		std::vector<std::string> drinks, drugs, sick;
		const auto put = [](std::vector<std::string>& a_v, std::string a_t) {
			if (!a_t.empty() && a_v.size() < 3 && std::find(a_v.begin(), a_v.end(), a_t) == a_v.end()) {
				a_v.push_back(std::move(a_t));
			}
		};
		const auto list = const_cast<RE::PlayerCharacter*>(a_j)->GetActiveEffectList();
		static const RE::BSTArray<const std::byte*> noneOfThem;
		for (const auto p : list ? *reinterpret_cast<const RE::BSTArray<const std::byte*>*>(&list->data) : noneOfThem) {
			const auto item = p ? *reinterpret_cast<RE::TESForm* const*>(p + 0x48) : nullptr;
			if (!item || (*reinterpret_cast<const std::uint32_t*>(p + 0x84) & 0x48000)) {
				continue;
			}
			const auto a = item->As<RE::AlchemyItem>();
			if (!a) {
				continue;
			}
			for (const auto& [id, t] : diseases) {
				if (a->GetFormID() == id) {
					put(sick, t);
				}
			}
			// The chance of addiction separates drinks and drugs from food, Stimpak and RadAway.
			if (a->data.addictionChance > 0) {
				if (alcohol && a->HasKeyword(alcohol, nullptr)) {
					put(drinks, Name(a));
				} else if (drug && a->HasKeyword(drug, nullptr)) {
					put(drugs, Name(a));
				}
			}
		}
		s += drinks.empty() ? "" : " The player has been drinking: " + Join(drinks) + ".";
		s += drugs.empty() ? "" : " The player is under the effect of " + Join(drugs) + ".";
		s += sick.empty() ? "" : " The player looks ill: " + Join(sick) + ".";
		return s;
	}

	inline std::string Body(const RE::PlayerCharacter* a_j)
	{
		std::string s;
		if (const auto r = ValueOf(a_j, 0x2E1); r && *r >= 50) {
			s += fmt::format(FMT_STRING(" The player's radiation: {}%."), static_cast<int>(*r / 10.0F));
		}
		if (RE::PowerArmor::ActorInPowerArmor(*a_j)) {
			s += " The player is inside power armor.";
		}
		if (const auto g = Form<RE::TESGlobal>(0x854); g && g->value > 0) {  // HC_Rule_SustenanceEffects
			constexpr const char* sleep[]{ "", "", "tired", "overtired", "weary", "exhausted", "about to collapse from lack of sleep" };
			std::string q;
			const auto join = [&](std::uint32_t a_value, const auto& a_t) {
				const auto v = ValueOf(a_j, a_value);
				const int k = v ? static_cast<int>(*v + 0.5F) : 0;
				if (k > 0 && k < static_cast<int>(std::size(a_t)) && *a_t[k]) {
					q += (q.empty() ? "" : ", ") + std::string(a_t[k]);
				}
			};
			join(0x828, sleep);
			s += q.empty() ? "" : " The player is " + q + ".";
		}
		return g_states ? s + Visible(a_j) : s;
	}

	inline std::uint32_t HowManyOf(const RE::TESObjectREFR* a_r, std::uint32_t a_item)
	{
		std::uint32_t n = 0;
		if (const auto i = a_r->inventoryList) {
			RE::BSAutoReadLock l(i->rwLock);
			for (const auto& e : i->data) {
				if (e.object && e.object->GetFormID() == a_item) {
					for (auto p = e.stackData.get(); p; p = p->nextStack.get()) {
						n += p->GetCount();
					}
				}
			}
		}
		return n;
	}

	inline bool Speech(const std::string& a_t, std::initializer_list<const char*> a_p)
	{
		std::string t = a_t;
		std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return static_cast<char>(c < 0x80 ? std::tolower(c) : c); });
		return std::any_of(a_p.begin(), a_p.end(), [&](const char* p) { return t.find(p) != t.npos; });
	}

	// What the character has already been told and has not changed stays out of the next lines: sent every time, they take it for news and
	// comment on it again and again (measured: 67% of the replies went back to the same subjects, 28% without it). It comes back when it
	// changes, when the player speaks of it, and after a while without being told. Main thread only.
	class News
	{
	public:
		// Another session, or another companion: each has their own.
		void Begin(std::uint32_t a_whom, std::uint32_t a_loadId)
		{
			if (loadId != a_loadId) {
				loadId = a_loadId;
				told.clear();
			}
			whom = a_whom;
		}
		// a_subject: the player spoke of it. a_value and a_step: a number only counts as changed from that much on.
		std::string Tell(const std::string& a_what, std::string a_text, bool a_subject, int a_value = 0, int a_step = 0)
		{
			const auto now = GetTickCount64();
			auto& t = told[{ whom, a_what }];
			const bool changed = a_step ? std::abs(a_value - t.value) >= a_step : a_text != t.text;
			if (t.when && !changed && !a_subject && now - t.when < 600000) {
				return {};
			}
			t = { a_text, a_value, now };
			return a_text;
		}

	private:
		struct Told
		{
			std::string text;
			int value{ 0 };
			std::uint64_t when{ 0 };
		};
		std::map<std::pair<std::uint32_t, std::string>, Told> told;
		std::uint32_t whom{ 0 }, loadId{ 0 };
	};
	inline News g_news;

	inline const char* TimeOf()
	{
		const auto sky = *reinterpret_cast<std::byte**>(Rva(0x59DB980));
		const auto t = sky ? *reinterpret_cast<std::byte**>(sky + 0x48) : nullptr;
		const auto k = t ? std::to_integer<int>(t[0xA77]) : 0;
		// The game files its radiation storms, the fog of the Glowing Sea and the dust of Nuka-World under "snow". What tells them apart: snow has
		// something falling (precipitation), and a radiation storm has an effect of its own when the lightning strikes.
		const auto has = [&](std::size_t a_where) { return t && *reinterpret_cast<void**>(t + a_where); };
		if (k & 0xC && has(0xDA8)) {
			return "a radiation storm, with lightning";
		}
		return k & 1 ? "clear" : k & 2 ? "cloudy" : k & 4 ? "raining" : k & 8 && has(0xFB8) ? "snowing" : "";
	}

	inline std::string Affinity(const RE::Actor* a_it)
	{
		if (!InTheFaction(a_it, 0xA1B85)) {  // HasBeenCompanionFaction
			return {};
		}
		const auto v = ValueOf(a_it, 0xA1B80);  // CA_Affinity: -1000 to 1000
		if (!v) {
			return {};
		}
		const char* s = *v >= 1000 ? "you idolize them" : *v >= 750 ? "you trust them deeply" : *v >= 500 ? "you admire them" : *v >= 250 ? "you like them" :
		                *v > -250  ? "neutral" : *v > -500 ? "you are annoyed with them" : *v > -1000 ? "you disdain them" : "you hate them";
		const auto r = ValueOf(a_it, 0x148DF6);
		return fmt::format(FMT_STRING(" How you feel about the player: {}{}."), s, r && *r > 0 ? ", and you are a couple" : "");
	}

	inline std::atomic<bool> g_journal{ true };  // also sends the description of the quest, as in the Pip-Boy

	inline std::string QuestText(std::string a_t)
	{
		a_t = a_t.substr(0, a_t.find('\0'));
		if (a_t.starts_with("<ID=")) {
			const auto f = a_t.find('>');
			a_t = f == a_t.npos ? "" : a_t.substr(f + 1);
		}
		for (auto& c : a_t) {
			c = static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
		}
		return a_t.find_first_of("<>[]") == a_t.npos ? a_t : "";  // a name the game did not fill in would come out half done
	}
	// What the Pip-Boy shows on opening the quest, with the names in place (0x5DD770).
	inline std::string Journal(RE::TESQuest* a_q)
	{
		RE::BSStringT<char> t;
		reinterpret_cast<void (*)(RE::TESQuest*, RE::BSStringT<char>*)>(Rva(0x5DD770))(a_q, &t);
		return t.data() ? QuestText(t.data()) : "";
	}

	// A text of a quest with the name of whom or of the place put in by the game itself.
	inline std::string Filled(const std::string& a_t, RE::TESQuest* a_q)
	{
		RE::BSStringT<char> b;
		reinterpret_cast<void (*)(RE::BSStringT<char>*, const char*, std::uint32_t)>(Rva(0x44040))(&b, a_t.c_str(), 0);
		reinterpret_cast<void (*)(RE::BSStringT<char>*, RE::TESQuest*, std::uint32_t)>(Rva(0x575430))(&b, a_q, a_q->currentInstanceID);
		return b.data() ? b.data() : "";
	}
	// Empty when the game does not know yet what goes in the blank.
	inline std::string QuestName(RE::TESQuest* a_q)
	{
		std::string t(a_q ? RE::TESFullName::GetFullName(*a_q) : ""sv);
		if (t.find("<Alias") != t.npos) {
			t = Filled(t, a_q);
		}
		return t.find("<Alias") != t.npos ? std::string{} : Cleaned(t);
	}

	// It is among the quests the player has on the screen or has had: the game's internal ones stay out.
	inline bool InTheJournal(const RE::PlayerCharacter* a_j, const RE::TESQuest* a_q)
	{
		return std::any_of(a_j->objectives.begin(), a_j->objectives.end(), [&](const auto& o) { return o.objective && *reinterpret_cast<const RE::TESQuest* const*>(reinterpret_cast<const std::byte*>(o.objective) + 8) == a_q; });
	}

	// Only for whoever turns on the unreal ones: numbers only the player's screen shows.
	inline std::string Unreals(const RE::PlayerCharacter* a_j)
	{
		std::string s;
		if (g_levelOf) {
			s += fmt::format(FMT_STRING(" The player is level {}."), reinterpret_cast<std::uint16_t (*)(const RE::Actor*)>(Rva(0xD79E90))(a_j));
		}
		if (g_caps) {
			s += fmt::format(FMT_STRING(" The player carries {} caps."), HowManyOf(a_j, 0xF));
		}
		if (g_settlement) {
			int stateOf = 0;
			const auto w = reinterpret_cast<RE::TESObjectREFR* (*)(int&)>(Rva(0x1EE670))(stateOf);  // the workbench of the settlement where the player is
			const auto n = [&](std::uint32_t a_value) { const auto v = Form<RE::ActorValueInfo>(a_value); return v ? static_cast<int>(w->GetActorValue(*v) + 0.5F) : 0; };
			if (const int people = w ? n(0x12723E) : 0; people > 0) {
				s += fmt::format(FMT_STRING(" This settlement has {} people, happiness {} of 100, food {}, water {} and defense {}."), people, n(0x129157), n(0x127243), n(0x127246), n(0x127245));
			}
		}
		if (g_counts) {
			constexpr std::pair<const char*, const char*> allOf[]{ { "Days Passed", "days" }, { "Quests Completed", "quests finished" }, { "Locations Discovered", "places discovered" }, { "People Killed", "people killed" }, { "Creatures Killed", "creatures killed" }, { "Locks Picked", "locks picked" } };
			std::string c;
			for (const auto& [id, t] : allOf) {
				const RE::BSFixedString k(id);
				int v = 0;
				if (reinterpret_cast<bool (*)(const RE::BSFixedString&, int&)>(Rva(0x1E1440))(k, v) && v > 0) {
					c += fmt::format(FMT_STRING("{}{} {}"), c.empty() ? "" : ", ", v, t);
				}
			}
			s += c.empty() ? "" : " The player's record so far: " + c + ".";
		}
		return s;
	}

	inline std::string Quests(const RE::PlayerCharacter* a_j)
	{
		struct Goal
		{
			RE::BGSLocalizedString text;  // 00
			RE::TESQuest* quest;          // 08
		};
		std::string s;
		std::vector<const RE::TESQuest*> views;
		int n = 0;
		for (const auto& o : a_j->objectives) {
			if (o.enstanceState.underlying() != 1 || !o.objective || n == 3) {  // 1 = on the screen and still to do
				continue;
			}
			const auto q = reinterpret_cast<const Goal*>(o.objective);
			auto t = std::string(static_cast<std::string_view>(q->text));
			if (t.find("<Alias") != t.npos && q->quest) {  // the name of whom or of the place, put there by the game itself (0x575430)
				t = Filled(t, q->quest);
			}
			t = QuestText(t);
			if (!t.empty() && t.size() < 160) {
				s += (n++ ? "; " : " The player's current goals: ") + (q->quest && !QuestName(q->quest).empty() ? QuestName(q->quest) + ": " : ""s) + t;
				if (g_journal && q->quest && std::find(views.begin(), views.end(), q->quest) == views.end()) {
					views.push_back(q->quest);
					if (const auto d = Journal(q->quest); !d.empty()) {
						s += " (the player's own journal: \"" + d + "\")";
					}
				}
			}
		}
		return n ? s + "." : s;
	}

	// ------------------------------------------------------------ what they see
	// The game keeps, for each pair of characters, whether one has the other in sight (the same data as GetLineOfSight, DAA460). It does the sums,
	// in the background: here we only ask for it to be up to date and read the last answer. No recent answer = does not see.
	inline bool See(RE::Actor* a_me, RE::Actor* a_target)
	{
		const auto p = *reinterpret_cast<std::byte**>(reinterpret_cast<std::byte*>(a_me) + 0x300);
		if (!p || p[0xDF] != std::byte{ 0 }) {
			return false;
		}
		const auto k = reinterpret_cast<std::byte* (*)(void*, RE::Actor*, RE::Actor*)>(Rva(0xE46390))(p, a_me, a_target);
		if (!k) {
			return false;
		}
		reinterpret_cast<void* (*)(void*, int)>(Rva(0xF5D620))(k, 3);
		const auto r = *reinterpret_cast<const std::byte* const*>(k + 0x28);
		const auto now = *reinterpret_cast<const float*>(Rva(0x5AC7A08));
		return r && now - *reinterpret_cast<const float*>(r + 0x48) < 8.0F && (*reinterpret_cast<const std::uint32_t*>(r + 0x50) >> 2 & 1);
	}
	inline std::atomic<bool> g_positions{ true };
	inline std::string Position(const RE::TESObjectREFR* a_r, const RE::TESObjectREFR* a_j)
	{
		const auto &p = a_r->data.location, &o = a_j->data.location;
		return Trail::PairOf({ p.x, p.y, p.z }, { o.x, o.y, o.z });
	}

	// ------------------------------------------------------------ what is nearby, numbered
	inline std::vector<Handle> g_list;  // the same numbering the model saw; redone at every line of the player
	inline std::string g_done;          // how the last order ended; goes in the next situation

	struct Nearby
	{
		float farAway;
		RE::NiPointer<RE::TESObjectREFR> r;
		std::string text;
		std::string worn, held;
	};

	// Who fits in power armor: people, and not a robot, an animal or a super mutant.
	inline std::atomic<bool> g_dress{ true }, g_destination{ true }, g_reach{ true };
	inline bool FitsPowerArmor(const RE::Actor* a_it) { return a_it && g_dress && Mark(a_it, 0x13794) && !Mark(a_it, 0x6D7B6) && !Mark(a_it, 0x2CB73); }
	constexpr std::uint32_t EMPTY_ARMOR = 0x3430B;  // FurnitureTypePowerArmor

	// ------------------------------------------------------------ where the player looks
	inline std::atomic<bool> g_gaze{ true };
	inline Handle g_before;                  // what they were looking at when the conversation opened...
	inline std::uint64_t g_hourBefore = 0;   // ...and when

	// What is marked to activate, including the target chosen by selection mods (they write in the same place).
	inline RE::NiPointer<RE::TESObjectREFR> Marked()
	{
		const auto v = *reinterpret_cast<void**>(Rva(0x58E2B30));
		RE::ObjectRefHandle h;
		if (v) {
			reinterpret_cast<void* (*)(void*, RE::ObjectRefHandle*)>(Rva(0x9DDDF0))(v, &h);
		}
		return h.get();
	}

	struct Gaze
	{
		pointTo::Radius radius;
		RE::NiPointer<RE::TESObjectREFR> insideOf;  // where the view landed, if it is something of the game and not a wall or the floor
	};
	// A ray through the center of the screen, with the same layers as the game's crosshair (UpdatePickRef, 9DE450). Main thread only.
	inline std::optional<Gaze> WhereLooking(RE::PlayerCharacter* a_j)
	{
		const auto screen = *reinterpret_cast<const RE::NiAVObject* const*>(Rva(0x6723238));
		const auto world = a_j && a_j->parentCell ? reinterpret_cast<void* (*)(void*)>(Rva(0x3B49A0))(a_j->parentCell) : nullptr;
		if (!screen || !world) {
			return std::nullopt;
		}
		const auto& c = screen->world.translate;
		const auto& p = a_j->data.location;
		const auto& f = screen->world.rotate.entry[0].v;
		Gaze o;
		o.radius.heading = { f.x, f.y, f.z };
		if (std::abs(pointTo::Measure(o.radius.heading) - 1) > 0.05F) {
			return std::nullopt;
		}
		// In third person the view starts at the player: what is between them and the camera does not matter.
		const float advanceBy = std::clamp(pointTo::Times({ p.x - c.x, p.y - c.y, p.z + 100 - c.z }, o.radius.heading), 0.0F, 1000.0F);
		o.radius.origin = { c.x + f.x * advanceBy, c.y + f.y * advanceBy, c.z + f.z * advanceBy };
		o.radius.until = 10000;  // about 140 meters
		const auto finishAt = o.radius.Period();
		const RE::NiPoint3 origin{ o.radius.origin.x, o.radius.origin.y, o.radius.origin.z }, until{ finishAt.x, finishAt.y, finishAt.z };
		std::uint32_t group = 6;
		if (reinterpret_cast<void* (*)(RE::Actor*)>(Rva(0xD73A00))(a_j)) {  // it has a body in the physics: the ray goes through it
			std::uint32_t filter = 0;
			reinterpret_cast<std::uint32_t* (*)(const RE::Actor*, std::uint32_t*)>(Rva(0xD961B0))(a_j, &filter);
			group = filter >> 16;
		}
		alignas(16) std::byte q[0xE0]{};  // bhkPickData
		reinterpret_cast<void* (*)(void*)>(Rva(0x1F760))(q);
		reinterpret_cast<void (*)(void*, const RE::NiPoint3&, const RE::NiPoint3&)>(Rva(0x266C0))(q, origin, until);
		*reinterpret_cast<std::uint32_t*>(q + 0x0C) = group << 16;
		*reinterpret_cast<std::uint64_t*>(q + 0xC8) = 0x37C0EEF7EULL;
		q[0xDD] = std::byte{ 0 };  // it cannot give up for lack of time in the frame
		if (reinterpret_cast<bool (*)(void*, void*)>(Rva(0x1D70640))(world, q)) {
			o.radius.hitIt = true;
			o.radius.until *= std::clamp(*reinterpret_cast<const float*>(q + 0x80), 0.0F, 1.0F);
			if (const auto n = reinterpret_cast<void* (*)(const void*, const void*)>(Rva(0x1D72D40))(q, q + 0x60)) {
				o.insideOf.reset(reinterpret_cast<RE::TESObjectREFR* (*)(void*)>(Rva(0x408580))(n));
			}
		}
		reinterpret_cast<void (*)(void*)>(Rva(0x203F0))(q);
		return o;
	}

	// Only what can be seen on them: the clothes, and the weapon when it is in the hand. Never what they carry.
	inline std::string Worn(const RE::Actor* a_it)
	{
		const auto clothes = Dress(a_it, 5);
		return clothes.empty() ? "" : ", wearing " + clothes;
	}
	inline std::string Held(const RE::Actor* a_it, bool a_dead)
	{
		const auto weapon = !a_dead && InTheHand(a_it) ? Weapon(a_it) : ""s;
		return weapon.empty() ? "" : ", in hand: " + weapon;
	}

	// The game's lock: level, key (+8) and whether it is locked (+10). On a door to another place, the one of the other side.
	inline const std::byte* Lock(RE::TESObjectREFR* a_r)
	{
		using T = RE::ENUM_FORM_ID;
		const auto b = a_r->data.objectReference;
		if (!a_r->extraList || !b || !(b->Is(T::kCONT) || b->Is(T::kDOOR) || b->Is(T::kTERM))) {
			return nullptr;
		}
		const auto f = reinterpret_cast<const std::byte* (*)(RE::TESObjectREFR*)>(Rva(0x47FEE0))(a_r);
		return f && (std::to_integer<int>(f[0x10]) & 1) ? f : nullptr;
	}
	// -1 = open; the rest as in lockOf::StateOf.
	inline int LockOf(RE::TESObjectREFR* a_r)
	{
		const auto f = Lock(a_r);
		return !f ? -1 : a_r->data.objectReference->Is(RE::ENUM_FORM_ID::kTERM) ? reinterpret_cast<int (*)(void*, RE::TESObjectREFR*)>(Rva(0x3080B0))(a_r->data.objectReference, a_r) :
		                                                                           reinterpret_cast<int (*)(const std::byte*, RE::TESObjectREFR*)>(Rva(0xB7D40))(f, a_r);
	}

	// What the game itself lets this companion do: Cait's keyword and Nick's, or the part of an Automatron robot.
	inline std::uint32_t g_robotLock = 0, g_robotTerminal = 0;  // the values of the DLC, already with the load order
	inline bool GameAllows(const RE::Actor* a_it, bool a_terminal)
	{
		const auto v = a_terminal ? g_robotTerminal : g_robotLock;
		return Mark(a_it, a_terminal ? 0x1760E4 : 0xF4B91) || (v && ValueOf(a_it, v).value_or(0.0F) == 1.0F);
	}

	// A person or thing as it enters the list. Empty = does not enter; a_hiddenOne = it is an enemy they do not see from there.
	inline std::optional<Nearby> Describe(RE::Actor* a_me, RE::PlayerCharacter* a_j, RE::TESObjectREFR* a_r, bool* a_hiddenOne = nullptr)
	{
		using T = RE::ENUM_FORM_ID;
		if (!a_r || a_r == a_me || a_r == a_j || (a_r->formFlags & 0x820) || !a_r->data.objectReference || !a_r->Get3D()) {
			return std::nullopt;
		}
		const float d = DistanceOf(a_me, a_r);
		if (const auto a = a_r->As<RE::Actor>()) {
			const auto n = Name(a->GetNPC());
			if (n.empty()) {
				return std::nullopt;
			}
			const bool dead = a->IsDead(false);
			const bool enemy = !dead && Hostile(a, a_j);
			const auto yielded = dead ? nullptr : Surrendered(a);
			if (enemy && !See(a_me, a)) {
				if (a_hiddenOne) {
					*a_hiddenOne = true;
				}
				return std::nullopt;
			}
			// The race only when the name does not already tell. A synth in disguise has a human race in the game, so the secret is kept.
			auto race = Race(a);
			std::string low = n;
			std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(c < 0x80 ? std::tolower(c) : c); });
			race = race.empty() || low.find(race) != low.npos ? "" : race + ", ";
			return Nearby{ d, RE::NiPointer<RE::TESObjectREFR>(a_r), n + " (" + race + (!dead && g_legendary && Legendary(a) ? "legendary, " : "") + (dead ? "dead" : yielded ? yielded : enemy ? "hostile" : Travels(a) ? "travels with you" : "peaceful"), Worn(a), Held(a, dead) };
		}
		const char* kind = "";
		switch (a_r->data.objectReference->GetFormType()) {
		case T::kCONT: kind = "container"; break;
		case T::kDOOR: kind = "door"; break;
		case T::kTERM: kind = "terminal"; break;
		case T::kACTI: case T::kTACT: kind = "device"; break;
		case T::kFLOR: case T::kTREE: kind = "plant"; break;
		case T::kWEAP: kind = "weapon"; break;
		case T::kARMO: kind = "clothing"; break;
		case T::kALCH: kind = "aid"; break;
		case T::kAMMO: kind = "ammo"; break;
		case T::kBOOK: case T::kNOTE: kind = "reading"; break;
		case T::kKEYM: case T::kMISC: kind = "item"; break;
		case T::kFURN:
			if (Mark(a_r, 0x102152)) {
				kind = "cooking station";
				break;
			}
			kind = Mark(a_r, EMPTY_ARMOR) ? FitsPowerArmor(a_me) ? "empty power armor" : "empty power armor, not made for you" : "furniture";
			break;
		default: return std::nullopt;
		}
		const auto n = Name(a_r->data.objectReference);
		return n.empty() ? std::nullopt : std::optional(Nearby{ d, RE::NiPointer<RE::TESObjectREFR>(a_r), n + " (" + kind + lockOf::StateOf(LockOf(a_r)) });
	}

	inline pointTo::Thing Middle(const RE::TESObjectREFR* a_r)
	{
		const auto& p = a_r->data.location;
		if (const auto o = a_r->Get3D()) {
			const auto& b = o->worldBound;
			if (std::hypot(b.center.x - p.x, b.center.y - p.y, b.center.z - p.z) < 300) {
				return { { b.center.x, b.center.y, b.center.z }, b.fRadius };
			}
		}
		return { { p.x, p.y, p.z + 40 }, 40 };
	}

	// What they look at this moment: what the game marked, or where the view lands, or what goes closest to the center of the screen.
	inline RE::NiPointer<RE::TESObjectREFR> LookedAt(RE::Actor* a_me, RE::PlayerCharacter* a_j, const Gaze& a_that, const std::vector<Nearby>& a_v, bool& a_hiddenOne)
	{
		for (const auto& r : { Marked(), a_that.insideOf }) {
			if (r && (r.get() == a_me || Describe(a_me, a_j, r.get(), &a_hiddenOne))) {
				return r;
			}
			if (a_hiddenOne) {
				return nullptr;
			}
		}
		std::vector<pointTo::Thing> c;
		for (const auto& p : a_v) {
			c.push_back(Middle(p.r.get()));
		}
		c.push_back(Middle(a_me));
		const auto i = static_cast<std::size_t>(pointTo::Which(a_that.radius, c));
		return i < a_v.size() ? a_v[i].r : i == a_v.size() ? RE::NiPointer<RE::TESObjectREFR>(a_me) : nullptr;
	}

	inline void NearHim(RE::Actor* a_me, RE::PlayerCharacter* a_j, std::vector<Nearby>& a_people, std::vector<Nearby>& a_things)
	{
		if (const auto processes = *reinterpret_cast<std::byte**>(Rva(0x58CEE98))) {
			for (const auto& h : *reinterpret_cast<RE::BSTArray<RE::ActorHandle>*>(processes + 0x40)) {
				const auto a = h.get();
				if (a && DistanceOf(a_me, a.get()) < 4200) {
					if (auto p = Describe(a_me, a_j, a.get())) {
						a_people.push_back(std::move(*p));
					}
				}
			}
		}
		if (const auto c = a_me->GetParentCell()) {
			RE::BSAutoLock l(c->spinLock);
			for (const auto& r : c->references) {
				if (r && !r->As<RE::Actor>() && DistanceOf(a_me, r.get()) <= 1400) {
					if (auto p = Describe(a_me, a_j, r.get())) {
						a_things.push_back(std::move(*p));
					}
				}
			}
		}
		for (const auto v : { &a_people, &a_things }) {
			std::sort(v->begin(), v->end(), [](const auto& a, const auto& b) { return a.farAway < b.farAway; });
		}
	}

	// On opening the conversation: with the voice and no pause, they may turn their head before finishing the sentence.
	inline void StoreGaze(RE::Actor* a_me, RE::PlayerCharacter* a_j)
	{
		g_before = {};
		if (!g_gaze || !a_me || !a_j) {
			return;
		}
		if (const auto o = WhereLooking(a_j)) {
			std::vector<Nearby> v, things;
			NearHim(a_me, a_j, v, things);
			v.insert(v.end(), things.begin(), things.end());
			bool hiddenOne = false;
			if (const auto r = LookedAt(a_me, a_j, *o, v, hiddenOne); r && r.get() != a_me) {
				g_before = Handle(r.get());
				g_hourBefore = GetTickCount64();
			}
		}
	}

	// a_gaze: the line is the player's, so "that one" needs a target.
	// a_clothes: the list goes to the character, who is told once what each one wears (true = the player speaks of clothes: tell it anyway).
	// Empty = nobody is being told, and the text comes whole.
	inline std::string List(RE::Actor* a_me, RE::PlayerCharacter* a_j, bool a_gaze = false, std::optional<bool> a_clothes = {})
	{
		std::vector<Nearby> people, things;
		NearHim(a_me, a_j, people, things);
		g_list.clear();
		std::vector<Nearby> were;
		std::string s;
		const auto put = [&](const Nearby& a_p) {
			g_list.emplace_back(a_p.r.get());
			were.push_back(a_p);
			const auto worn = a_p.worn.empty() || !a_clothes ? a_p.worn : g_news.Tell(fmt::format(FMT_STRING("worn {:X}"), a_p.r->GetFormID()), a_p.worn, *a_clothes);
			s += fmt::format(FMT_STRING("{}{} {}{}{}, {} m{}{})"), s.empty() ? "" : ", ", g_list.size(), a_p.text, worn, a_p.held, static_cast<int>(a_p.farAway / 70.0F + 0.5F), g_positions ? "," : "", g_positions ? Position(a_p.r.get(), a_j) : "");
		};
		constexpr std::size_t ROOM_FOR_LIST = 2600;  // with many dressed people the list would grow too much; the farthest stay out
		for (std::size_t i = 0; i < std::min<std::size_t>(people.size(), 10) && s.size() < ROOM_FOR_LIST; ++i) {
			put(people[i]);
		}
		for (std::size_t i = 0; i < std::min<std::size_t>(things.size(), 16) && s.size() < ROOM_FOR_LIST; ++i) {
			put(things[i]);
		}
		// What they look at enters the list even far from the companion or after the cut.
		const auto number = [&](RE::TESObjectREFR* a_r) {
			for (std::size_t i = 0; a_r && i < were.size(); ++i) {
				if (were[i].r.get() == a_r) {
					return static_cast<int>(i + 1);
				}
			}
			const auto p = Describe(a_me, a_j, a_r);
			if (!p) {
				return 0;
			}
			put(*p);
			return static_cast<int>(were.size());
		};
		std::string look;
		if (const auto o = a_gaze && g_gaze ? WhereLooking(a_j) : std::nullopt) {
			auto everyone = people;
			everyone.insert(everyone.end(), things.begin(), things.end());
			pointTo::Spoken d;
			const auto r = LookedAt(a_me, a_j, *o, everyone, d.hiddenOne);
			d.inHim = r.get() == a_me;
			d.n = d.inHim ? 0 : number(r.get());
			if (const auto a = GetTickCount64() - g_hourBefore < 60000 ? g_before.get() : nullptr) {
				d.before = number(a.get());
			}
			d.nearby = d.n || o->radius.hitIt;
			d.heading = Trail::Heading(o->radius.heading.x, o->radius.heading.y) + (o->radius.heading.z > 0.35F ? ", upwards"s : o->radius.heading.z < -0.35F ? ", downwards"s : ""s);
			const auto period = d.n ? Middle(r.get()).middle : o->radius.Period();
			d.insideOf = d.n ? Name(r->As<RE::Actor>() ? static_cast<const RE::TESForm*>(r->As<RE::Actor>()->GetNPC()) : r->data.objectReference) : o->insideOf && !d.hiddenOne && !o->insideOf->As<RE::Actor>() ? Name(o->insideOf->data.objectReference) : ""s;
			if (g_positions) {
				const auto& p = a_j->data.location;
				d.period = Trail::PairOf({ period.x, period.y, period.z }, { p.x, p.y, p.z });
			}
			std::vector<pointTo::Thing> c;
			for (const auto& p : were) {
				c.push_back(Middle(p.r.get()));
			}
			for (const auto& [i, m] : pointTo::Neighbors(period, c, d.n - 1, 2, 350)) {
				d.neighbors.emplace_back(i + 1, m / 70.0F);
			}
			look = pointTo::Text(d);
			logger::info("the player's gaze: number {}, {} m, {} neighbors{}{}", d.n, static_cast<int>(o->radius.until / 70.0F), d.neighbors.size(), d.inHim ? ", no companion" : "", d.hiddenOne ? ", on someone they do not see" : "");
		}
		if (s.empty()) {
			return look + " Nothing of note nearby.";
		}
		if (!g_positions) {
			return look + " Nearby: " + s + ".";
		}
		const auto g = a_j->data.angle.z;
		return look + " Nearby, each with its distance from you and its position, as (east, north, up) in meters from the player, who is facing "s + Trail::Heading(std::sin(g), std::cos(g)) + "; you are at" + Position(a_me, a_j) + ": " + s + ".";
	}

	inline bool OfHealth(const std::string& a_saying)
	{
		return Speech(a_saying, { "health", "hurt", "wound", "bleed", "injur", "heal", "stimpak", "sick", "ill", "tired", "radiation", "rads", "do i look" });
	}

	inline bool OfClothes(const std::string& a_saying)
	{
		return Speech(a_saying, { "wear", "cloth", "outfit", "dress", "armor", "armour", "suit", "hat", "look", "naked", "roupa", "vest" });
	}

	// What changes little. Clothes and pocket only enter when they changed or when the subject asks: the rest of the time they distract the model.
	inline std::atomic<bool> g_mayJoin{ true };  // orders and joining are on in the menu
	std::string MayNotJoin(const RE::Actor* a_me);
	inline std::string Fixed(RE::Actor* a_me, RE::PlayerCharacter* a_j, const std::string& a_saying, std::uint32_t a_loadId)
	{
		static std::map<std::uint32_t, std::string> before;  // per companion
		static std::uint32_t loadId = 0;
		if (loadId != a_loadId) {
			loadId = a_loadId;
			before.clear();
		}
		std::string s = g_news.Tell("feeling", Affinity(a_me), Speech(a_saying, { "feel", "love", "friend", "of me", "trust", "like me" }));
		if (Travels(a_me)) {
			const auto f = ValueOf(a_me, 0x344);  // FollowerState: 1 follows, 2 waits
			s += f && *f == 2 ? " You are travelling with the player, but waiting here as told." : " You are travelling with the player and following them.";
		} else {
			s += MayNotJoin(a_me).empty() ? " You are not travelling with the player at the moment"s + (g_mayJoin ? game::TAKES_JOIN : ".") : " You are not travelling with the player at the moment, and the time to join them has not come.";
		}
		if (const auto a = Pieces(a_me); !a.empty()) {
			s += fmt::format(FMT_STRING(" Your robot body has: {}."), a);
		} else if (const auto r = Race(a_me); !r.empty()) {
			s += fmt::format(FMT_STRING(" Your body: {}."), r);
		}
		if (const auto a = Weapon(a_me); !a.empty()) {
			s += fmt::format(FMT_STRING(" Your weapon: {}."), a);
		}
		if (InTheHand(a_j)) {  // put away it cannot be seen
			const auto a = Weapon(a_j);
			s += a.empty() ? " The player has bare fists raised."s : fmt::format(FMT_STRING(" The player has a weapon in hand: {}."), a);
		}
		std::string clothes;
		if (const auto a = Dress(a_j); !a.empty()) {
			clothes += fmt::format(FMT_STRING(" The player wears: {}."), a);
		}
		if (const auto a = Dress(a_me); !a.empty()) {
			clothes += fmt::format(FMT_STRING(" You wear: {}."), a);
		}
		auto& r = before[a_me->GetFormID()];
		if (r != clothes || OfClothes(a_saying)) {
			s += clothes;
			r = clothes;
		}
		if (RE::PowerArmor::ActorInPowerArmor(*a_me)) {
			s += " You are inside power armor.";
		}
		return s;
	}

	// The four states the game shows when crouching, by the same sums as PlayerCharacter::ShowStealthMeter.
	enum class Alert
	{
		Hidden,
		Detected,
		Caution,
		Danger
	};
	inline Alert LevelOf(RE::PlayerCharacter* a_j)
	{
		if (InCombat(a_j)) {
			const auto c = *reinterpret_cast<void**>(Rva(0x59D9DC8));  // CombatManager: how much the enemies have lost the trail
			return c && reinterpret_cast<float (*)(void*, RE::Actor*)>(Rva(0x1084F90))(c, a_j) >= 1.0F ? Alert::Caution : Alert::Danger;
		}
		const auto p = *reinterpret_cast<void**>(Rva(0x58CEE98));
		std::uint32_t seeing = 0;
		return p && reinterpret_cast<int (*)(void*, RE::Actor*, std::uint32_t&)>(Rva(0xF0F190))(p, a_j, seeing) > 0 ? Alert::Detected : Alert::Hidden;
	}
	// Living enemies nearby and how far (from the player) the closest is. The same reach as the list of who is near.
	inline std::pair<int, float> Enemies(RE::Actor* a_me, RE::PlayerCharacter* a_j)
	{
		int n = 0;
		float nearby = 1.0e9F;
		if (const auto p = *reinterpret_cast<std::byte**>(Rva(0x58CEE98))) {
			for (const auto& h : *reinterpret_cast<RE::BSTArray<RE::ActorHandle>*>(p + 0x40)) {
				const auto a = h.get();
				if (a && a.get() != a_me && a.get() != a_j && !(a->formFlags & 0x820) && a->Get3D() && !a->IsDead(false) && DistanceOf(a_me, a.get()) < 4200 && Hostile(a.get(), a_j) && See(a_me, a.get()) && !Surrendered(a.get())) {
					++n;
					nearby = std::min(nearby, DistanceOf(a.get(), a_j));
				}
			}
		}
		return { n, nearby };
	}
	inline bool Crouched(RE::PlayerCharacter* a_j) { return reinterpret_cast<bool (*)(RE::Actor*)>(Rva(0x243E0))(a_j); }

	// ------------------------------------------------------------ gifts
	// The game already has this in companionactorscript: HasItemForPlayer (16FBC6) goes to 1 between 12 and 24 game hours after the last
	// gift, and GivePlayerItem gives the item, clears the mark and restarts the count. We only choose the time.
	inline std::atomic<bool> g_gives{ true };
	inline std::map<std::uint32_t, std::uint32_t> g_gifts;  // reference of the companion -> list (LVLI) of what they give

	// The clock of the gift only starts when they first join the player. Whoever never did has one gift to give before that, kept in the save as given.
	inline std::mutex g_firstGuard;
	inline std::set<std::uint32_t> g_firstGiven;

	// Everything that may come out of the list.
	inline void FormsFromList(const RE::TESForm* a_f, std::vector<RE::TESForm*>& a_v, int a_background = 0)
	{
		const auto l = a_f && a_background < 3 ? a_f->As<RE::TESLevItem>() : nullptr;
		for (int i = 0; l && l->leveledLists && i < static_cast<std::uint8_t>(l->baseListCount); ++i) {
			const auto f = l->leveledLists[i].form;
			if (f && f->Is(RE::ENUM_FORM_ID::kLVLI)) {
				FormsFromList(f, a_v, a_background + 1);
			} else if (f) {
				a_v.push_back(f);
			}
		}
	}
	inline void NamesFromList(const RE::TESForm* a_f, std::vector<std::string>& a_v, int a_background = 0)
	{
		const auto l = a_f && a_background < 3 ? a_f->As<RE::TESLevItem>() : nullptr;
		for (int i = 0; l && l->leveledLists && i < static_cast<std::uint8_t>(l->baseListCount) && a_v.size() < 5; ++i) {
			const auto f = l->leveledLists[i].form;
			if (f && f->Is(RE::ENUM_FORM_ID::kLVLI)) {
				NamesFromList(f, a_v, a_background + 1);
			} else if (const auto n = Name(f); !n.empty() && std::find(a_v.begin(), a_v.end(), n) == a_v.end()) {
				a_v.push_back(n);
			}
		}
	}
	inline std::string WhatIsGiven(const RE::Actor* a_me)
	{
		const auto i = g_gifts.find(a_me->GetFormID());
		if (!g_gives || i == g_gifts.end()) {
			return {};
		}
		std::vector<std::string> v;
		NamesFromList(RE::TESForm::GetFormByID(i->second), v);
		std::string s;
		for (std::size_t k = 0; k < v.size(); ++k) {
			s += (k ? k + 1 == v.size() ? " or " : ", " : "") + v[k];
		}
		return s;
	}
	inline bool HasGift(const RE::Actor* a_me)
	{
		const auto v = ValueOf(a_me, 0x16FBC6);
		if (!v || *v >= 1) {
			return v.has_value();
		}
		if (Travels(a_me) || InTheFaction(a_me, 0xA1B85)) {
			return false;
		}
		std::scoped_lock l(g_firstGuard);
		return !g_firstGiven.contains(a_me->GetFormID());
	}
	// The gift was handed over: whoever never joined the player does not have a second one until the game's clock says so.
	inline void GaveGift(const RE::Actor* a_me)
	{
		if (!InTheFaction(a_me, 0xA1B85)) {
			std::scoped_lock l(g_firstGuard);
			g_firstGiven.insert(a_me->GetFormID());
		}
	}
	inline std::function<std::string(RE::Actor*, RE::PlayerCharacter*, const std::string&)> g_hands;  // what they carry and can cook (hands.h)
	inline std::string Gift(const RE::Actor* a_me)
	{
		if (!g_gives) {
			return {};
		}
		const auto o = WhatIsGiven(a_me);
		return o.empty() ? "" : HasGift(a_me) ? " Ready to hand over as a gift: " + o + ", with <do:give> alone." : " Your next gift for the player (" + o + ") is not ready yet.";
	}

	// What always changes.
	inline std::string StateOf(RE::Actor* a_me, RE::PlayerCharacter* a_j, const std::string& a_saying)
	{
		const bool a_gaze = !a_saying.empty();
		std::string s;
		if (const auto t = TimeOf(); *t && a_j->GetParentCell() && !a_j->GetParentCell()->IsInterior()) {
			s += g_news.Tell("weather", fmt::format(FMT_STRING(" Weather: {}."), t), Speech(a_saying, { "weather", "storm", "rain", "sky", "sun", "cloud", "thunder", "lightning", "snow", "fog" }));
		}
		s += g_news.Tell("body", Body(a_j), OfHealth(a_saying));
		s += fmt::format(FMT_STRING(" The player is {} m from you."), std::max(1, static_cast<int>(DistanceOf(a_me, a_j) / 70.0F + 0.5F)));
		const bool crouched = Crouched(a_j);
		s += crouched ? " The player is sneaking." : "";
		switch (LevelOf(a_j)) {
		case Alert::Danger: s += " Alert level: DANGER. Enemies have found the player and are attacking."; break;
		case Alert::Caution: s += " Alert level: CAUTION. Enemies have lost sight of the player and are searching."; break;
		default: {
			// Hidden with enemies nearby is stealth; with none, it is only being crouched.
			const auto [n, farAway] = Enemies(a_me, a_j);
			const auto howManyOf = n == 1 ? "One enemy is"s : fmt::format(FMT_STRING("{} enemies are"), n);
			const auto meters = std::max(1, static_cast<int>(farAway / 70.0F + 0.5F));
			if (!n && crouched && LevelOf(a_j) == Alert::Detected) {
				s += " Alert level: DETECTED. Someone has noticed the player, but you see no enemy.";
			} else if (!n) {
				s += crouched ? " Alert level: none. You see no enemies, so nobody to hide from." : " Alert level: none. You see no enemies.";
			} else if (LevelOf(a_j) == Alert::Hidden) {
				s += fmt::format(FMT_STRING(" Alert level: HIDDEN, STEALTH. {} close, the nearest {} m from the player, and they do not know you are here. A loud word could give you both away."), howManyOf, meters);
			} else {
				s += fmt::format(FMT_STRING(" Alert level: DETECTED. {} close, the nearest {} m from the player. Someone has noticed the player, but nobody is attacking yet."), howManyOf, meters);
			}
		}
		}
		if (InCombat(a_me)) {
			const auto target = a_me->currentCombatTarget.get();
			s += target && !Name(target->GetNPC()).empty() ? fmt::format(FMT_STRING(" You are fighting {}."), Name(target->GetNPC())) : " You are in a fight.";
		}
		const auto has = Gift(a_me) + (g_hands ? g_hands(a_me, a_j, a_saying) : ""s);
		s += Unreals(a_j) + has + fmt::format(FMT_STRING(" You have nothing {}to give the player, whatever they ask for."), has.empty() ? "" : "else ") + Quests(a_j) + List(a_me, a_j, a_gaze, OfClothes(a_saying));
		if (!g_done.empty()) {
			s += " What came of your last action: " + std::exchange(g_done, {});
		}
		return s;
	}

	// How to speak now, by the same four states the game shows when crouching. Empty = as usual.
	inline std::string Manner(RE::Actor* a_me, RE::PlayerCharacter* a_j)
	{
		const auto level = LevelOf(a_j);
		if (level == Alert::Caution) {
			return "a few words in a low voice, while the enemies search for the player";
		}
		if (level == Alert::Danger || InCombat(a_me)) {
			return "a few quick words, called out in the middle of the fight";
		}
		if (!Enemies(a_me, a_j).first) {
			return {};
		}
		return level == Alert::Hidden ? "a whisper of a few words, because the enemies close by do not know you are here" : "a few quiet, wary words, because someone has noticed the player";
	}

	// The scene for an animal: only what they see, hear and smell. No names of places, quests, money or hours.
	inline std::string OfAnimal(RE::Actor* a_me, RE::PlayerCharacter* a_j, bool a_gaze)
	{
		const auto meters = [](float a_d) { return std::max(1, static_cast<int>(a_d / 70.0F + 0.5F)); };
		const auto wounded = [](RE::Actor* a_it) {
			const auto value = RE::ActorValue::GetSingleton();
			const auto m = value && value->health ? a_it->GetPermanentActorValue(*value->health) : 0.0F;
			return m > 0 && a_it->GetActorValue(*value->health) < m * 0.6F;
		};
		std::string s = fmt::format(FMT_STRING("The player is {} m from you{}."), meters(DistanceOf(a_me, a_j)), Crouched(a_j) ? ", crouching low" : "");
		s += wounded(a_j) ? " You smell the player's blood: they are hurt." : "";
		s += InTheHand(a_j) ? " The player holds a weapon." : "";
		s += wounded(a_me) ? " You are hurt." : "";
		if (Travels(a_me)) {
			const auto f = ValueOf(a_me, 0x344);
			s += f && *f == 2 ? " You were told to wait here." : " You are going along with the player.";
		} else {
			s += " You are not going along with the player now.";
		}
		const auto cell = a_j->GetParentCell();
		const bool outside = cell && !cell->IsInterior();
		const auto k = RE::Calendar::GetSingleton();
		const auto h = k && k->gameHour ? k->gameHour->value : 12.0F;
		s += !outside ? " You are indoors." : h < 5.5F || h > 20.0F ? " You are outside, at night." : " You are outside, in daylight.";
		if (const auto t = outside ? TimeOf() : ""; *t) {
			s += fmt::format(FMT_STRING(" Weather: {}."), t);
		}
		if (InCombat(a_me)) {
			const auto target = a_me->currentCombatTarget.get();
			s += target && !Name(target->GetNPC()).empty() ? fmt::format(FMT_STRING(" You are fighting {}."), Name(target->GetNPC())) : " You are in a fight.";
		} else if (const auto [n, farAway] = Enemies(a_me, a_j); n) {
			s += fmt::format(FMT_STRING(" You smell danger: {} close, the nearest {} m from the player."), n == 1 ? "one enemy is"s : fmt::format(FMT_STRING("{} enemies are"), n), meters(farAway));
			s += LevelOf(a_j) == Alert::Hidden ? " They have not noticed you. Any noise would give you away." : "";
		}
		s += List(a_me, a_j, a_gaze);
		if (!g_done.empty()) {
			s += " What came of your last action: " + std::exchange(g_done, {});
		}
		return s;
	}

	// ------------------------------------------------------------ actions
	inline RE::TESQuest* Followers() { return Form<RE::TESQuest>(0x289E4); }

	// InitiateFavorPackage: the same order as the game's command mode (4 attack, 5 use, 6 pick up).
	inline void Order(RE::Actor* a_me, RE::TESObjectREFR* a_target, int a_kind)
	{
		reinterpret_cast<void (*)(RE::Actor*, RE::TESObjectREFR*, int)>(Rva(0xD81F50))(a_me, a_target, a_kind);
	}

	// The game only picks a lock and hacks a terminal through a scene of its own. Whoever the game already allows receives the same notice command mode sends,
	// and the scripts of the game (or of another mod) take care of the rest. Whoever only knows it from companion.ini gets the same scene, started here as the script does.
	inline void Pick(RE::Actor* a_me, RE::TESObjectREFR* a_target, bool a_terminal)
	{
		if (GameAllows(a_me, a_terminal)) {
			const RE::NiPointer<RE::TESObjectREFR> me(a_me), target(a_target);
			reinterpret_cast<void (*)(const RE::NiPointer<RE::TESObjectREFR>&, const RE::NiPointer<RE::TESObjectREFR>&, std::uint32_t)>(Rva(0x435400))(me, target, 5);
			return;
		}
		const auto q = Followers();
		const auto scene = RE::TESForm::GetFormByID(a_terminal ? 0x1760E5 : 0xF4B92);
		if (!q || !scene) {
			return;
		}
		CallOut(a_me, "Actor", "EvaluatePackage", { Var(true) });
		CallOut(scene, "Scene", "Stop", {});
		const auto put = reinterpret_cast<void (*)(RE::TESQuest*, std::uint32_t, RE::TESObjectREFR*)>(Rva(0x5DB0B0));
		put(q, 10, a_me);    // CommandActor
		put(q, 11, a_target);  // CommandTarget
		CallOut(scene, "Scene", "Start", {});
	}

	inline bool OfDogmeat(const RE::Actor* a_it) { return a_it->race && a_it->race->GetFormID() == 0x1D698; }

	// The same three checks the game's own dialogue makes before it lets someone be picked up: the story released them, nothing forbids it now,
	// and they are not the companion already. Empty = they may join.
	inline std::string MayNotJoin(const RE::Actor* a_me)
	{
		if (Travels(a_me) || InTheFaction(a_me, 0x23C01)) {
			return "you were already travelling together.";
		}
		return !InTheFaction(a_me, 0xA1B85) || InTheFaction(a_me, 0x75D56) ? "you could not join: the time for that has not come yet." : "";
	}
	// Who the game sends home when someone new joins: the companion and the dog, each in their own place of the Followers quest.
	inline std::string WhoGivesWay(const RE::Actor* a_me)
	{
		const auto q = Followers();
		std::string s;
		for (const std::uint32_t alias : { 0U, 5U }) {
			RE::ObjectRefHandle h;
			if (q) {
				reinterpret_cast<RE::ObjectRefHandle* (*)(const RE::TESQuest*, RE::ObjectRefHandle*, std::uint32_t)>(Rva(0x5DCF60))(q, &h, alias);
			}
			const auto r = h.get();
			if (const auto n = r && r.get() != a_me ? Name(r->data.objectReference) : ""s; !n.empty()) {
				s += (s.empty() ? "" : " and ") + n;
			}
		}
		return s;
	}
	// The game's own way in: it says goodbye to the previous one, lets the player choose their settlement and tells every script about the change.
	inline std::string Join(RE::Actor* a_me, bool a_asked)
	{
		if (auto s = MayNotJoin(a_me); !s.empty()) {
			return s;
		}
		const auto q = Followers();
		const bool ok = OfDogmeat(a_me) ? CallOut(q, "FollowersScript", "SetDogmeatCompanion", { As("Actor", a_me) }) :
		                                  CallOut(q, "FollowersScript", "SetCompanion", { As("Actor", a_me), Var(true), Var(true), Var(false) });
		return !ok ? "nothing happened." : a_asked ? "you asked the player to travel together and they said yes." : "you joined the player: you are travelling together now.";
	}

	// Returns what happened, so the model knows. a_that comes from the model: only what is here exists.
	inline std::string Build(RE::Actor* a_me, RE::PlayerCharacter* a_j, const std::string& a_that, const lockOf::Knows& a_knows = {})
	{
		const auto cutAt = a_that.find(' ');
		auto verb = a_that.substr(0, cutAt);
		const auto restOf = cutAt == a_that.npos ? ""s : a_that.substr(cutAt + 1);
		const auto q = Followers();
		if (verb == "trade") {  // as in the game, it does not take travelling together; the script has to be told to open it anyway
			return CallOut(a_me, "Actor", "OpenInventory", { Var(!Travels(a_me)) }) ? "you showed the player what you carry." : "nothing happened.";
		}
		if (!Travels(a_me)) {
			return "nothing: you only take orders while travelling with the player.";
		}
		if (verb == "leave" && restOf == "settlement" && g_destination) {
			// The same list as the game's when dismissing someone; with no settlement to take them, the script itself sends them home.
			return CallOut(q, "FollowersScript", "DismissCompanion", { As("Actor", a_me), Var(true), Var(false) }) ? "you stopped travelling with the player, who is choosing where you will live." : "nothing happened.";
		}
		if (verb == "leave" && OfDogmeat(a_me)) {  // they have a place of their own in the game's list
			return CallOut(q, "FollowersScript", "DismissDogmeatCompanion", { Var(false), Var(false) }) ? "you stopped going along with the player and headed home." : "nothing happened.";
		}
		if (verb == "leave") {
			return CallOut(q, "FollowersScript", "DismissCompanion", { As("Actor", a_me), Var(false), Var(false) }) ? "you stopped travelling with the player and headed home." : "nothing happened.";
		}
		if (a_that == "get out") {
			if (!RE::PowerArmor::ActorInPowerArmor(*a_me)) {
				return "nothing: you are not in power armor.";
			}
			return CallOut(a_me, "Actor", "SwitchToPowerArmor", { RE::BSScript::Variable{} }) ? "you are climbing out of the power armor." : "nothing happened.";
		}
		if (a_that == "catch up" && g_reach) {
			if (DistanceOf(a_me, a_j) < 500 && SamePlace(a_me, a_j)) {
				return "nothing: you are already beside the player.";
			}
			if (InCombat(a_me)) {
				return "nothing: you cannot slip away from a fight.";
			}
			// A step behind the player, where they are not looking, and from there to the nearest firm ground.
			const auto g = a_j->data.angle.z;
			const auto target = static_cast<RE::TESObjectREFR*>(a_j);
			const bool went = CallOut(a_me, "Actor", "MoveTo", { As("ObjectReference", target), Var(std::sin(g) * -120.0F), Var(std::cos(g) * -120.0F), Var(0.0F), Var(false) });
			return went && CallOut(a_me, "Actor", "MoveToNearestNavmeshLocation", {}) ? "you found another way round and are beside the player again." : "nothing happened.";
		}
		if (a_that == "stop fighting") {
			return CallOut(a_me, "Actor", "StopCombat", {}) ? "you stopped fighting." : "nothing happened.";
		}
		const auto simple = [&](const char* a_f, const char* a_r) { return CallOut(q, "FollowersScript", a_f, { As("Actor", a_me) }) ? a_r : "nothing happened."; };
		if (a_that == "follow") {
			return simple("FollowerFollow", "you are following the player.");
		}
		if (a_that == "wait") {
			return simple("FollowerWait", "you are waiting where you were told.");
		}
		if (a_that == "stay close") {
			return simple("FollowerSetDistanceNear", "you keep close to the player.");
		}
		if (a_that == "stay near") {
			return simple("FollowerSetDistanceMedium", "you keep a normal distance.");
		}
		if (a_that == "stay far") {
			return simple("FollowerSetDistanceFar", "you keep well behind the player.");
		}
		const bool unlock = verb == "unlock" || verb == "hack";
		if (unlock || verb == "search" || verb == "use") {
			verb = "open";
		}
		if (verb != "attack" && verb != "take" && verb != "open" && verb != "wear") {
			return "nothing: there is no such action.";
		}
		std::size_t n = 0;
		for (const char c : restOf) {
			n = c >= '0' && c <= '9' && n < 1000 ? n * 10 + static_cast<std::size_t>(c - '0') : 0xFFFF;
		}
		const auto target = n >= 1 && n <= g_list.size() ? g_list[n - 1].get() : nullptr;
		if (!target || (target->formFlags & 0x820) || !target->Get3D() || !a_me->currentProcess) {
			return "nothing: it was not there any more.";
		}
		const auto name = Name(target->data.objectReference);
		const auto people = target->Is(RE::ENUM_FORM_ID::kACHR) ? static_cast<RE::Actor*>(target.get()) : nullptr;
		if (verb == "attack") {
			if (!people || people->IsDead(false)) {
				return "nothing: that is not something to fight.";
			}
			if (!Hostile(people, a_j)) {  // never an innocent by a mistake of the model
				return "you held back: " + name + " is not hostile.";
			}
			Order(a_me, target.get(), 4);
			return "you went after " + name + ".";
		}
		if (Mark(target.get(), EMPTY_ARMOR)) {
			if (!FitsPowerArmor(a_me)) {
				return "nothing: power armor is not made for you.";
			}
			if (OfSomeone(target.get())) {
				return "you did not touch the power armor: it belongs to someone.";
			}
			Order(a_me, target.get(), 5);
			return "you went to climb into the power armor.";
		}
		if (verb == "wear") {
			return "nothing: " + name + " is not power armor.";
		}
		const auto form = target->data.objectReference->GetFormType();
		if (form == RE::ENUM_FORM_ID::kFURN) {
			return "nothing: " + name + " is for the player to use.";
		}
		if (people && !people->IsDead(false)) {
			return "nothing: " + name + " is alive and would object.";
		}
		if (OfSomeone(target.get())) {
			return "you did not touch " + name + ": it belongs to someone.";
		}
		if (const auto f = people ? nullptr : Lock(target.get())) {
			const bool terminal = form == RE::ENUM_FORM_ID::kTERM;
			const auto key = *reinterpret_cast<RE::TESForm* const*>(f + 8);
			if (!terminal && key && HowManyOf(a_me, key->GetFormID())) {
				Order(a_me, target.get(), 5);
				return "you went to open " + name + " with the key you carry.";
			}
			if (const auto notThis = lockOf::Refuse(a_knows, LockOf(target.get()), terminal, name); !notThis.empty()) {
				return notThis;
			}
			if (!terminal && !HowManyOf(a_me, 0xA) && !(g_robotLock && ValueOf(a_me, g_robotLock).value_or(0.0F) == 1.0F)) {
				return "nothing: " + name + " is locked and you have no bobby pins.";
			}
			Pick(a_me, target.get(), terminal);
			return terminal ? "you went to hack " + name + "." : "you went to pick the lock of " + name + ".";
		}
		if (unlock) {
			return "nothing: " + name + " is not locked.";
		}
		// Container and body: the game sends them to fetch what is inside. The rest is use (5).
		const bool uses = form == RE::ENUM_FORM_ID::kFLOR || form == RE::ENUM_FORM_ID::kTREE || (verb == "open" && !people && form != RE::ENUM_FORM_ID::kCONT);
		Order(a_me, target.get(), uses ? 5 : 6);
		return "you went to " + verb + " " + name + ".";
	}

	// The game decides how much it is worth: each companion's taste, with their waiting time.
	inline bool Feel(const std::string& a_t)
	{
		constexpr std::pair<std::string_view, const char*> everyone[]{ { "nice", "PlayerSaidNice" }, { "mean", "PlayerSaidMean" }, { "generous", "PlayerSaidGenerous" },
			{ "selfish", "PlayerSaidSelfish" }, { "peaceful", "PlayerSaidPeaceful" }, { "violent", "PlayerSaidViolent" } };
		for (const auto& [t, f] : everyone) {
			if (t == a_t) {
				return CallStatic("FollowersScript", f, { RE::BSScript::Variable{} });
			}
		}
		return false;
	}
}
