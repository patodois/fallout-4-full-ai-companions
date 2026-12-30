#pragma once
// What they do with their hands: hand something to the player, use something on the player, throw a grenade, cook.
// Each takes a few seconds (walk, gesture, item), so there is one task at a time, checked a few times a second on the main thread.
// The items always go through the functions of the game's scripts; only the grenade is launched directly, with the same arc as the enemies.
#include "arc.h"
#include "body.h"
#include "world.h"

namespace hands
{
	inline std::atomic<bool> g_handOver{ true }, g_apply{ true }, g_grenade{ true }, g_cook{ true };  // in the MCM
	inline std::function<void(RE::Actor*)> callOut;  // walks to the player
	inline std::function<void()> release;
	inline std::function<void(std::uint64_t)> still;  // a gesture is playing: they do not turn for this long

	constexpr std::uint32_t STOVE = 0x102152, STIMPAK = 0xF4AEB;  // WorkbenchCooking, ObjectTypeStimpak
	constexpr std::uint32_t WATER = 0xF4AED, FOOD = 0x55ECC;       // ObjectTypeWater, ObjectTypeFood
	constexpr int GRENADE = 10;                                   // the game's weapon type

	enum class Sort
	{
		Aid,  // and grenades
		Ammo,
		Weapon,
		Clothes,
		Other,
		All
	};
	struct Item
	{
		RE::TESBoundObject* o{ nullptr };
		std::uint32_t n{ 0 };
		std::string name;
		Sort sort{ Sort::Aid };
		bool used{ false };  // what they wear or hold
	};
	inline RE::BGSProjectile* Projectile(const RE::TESForm* a_f)
	{
		const auto w = a_f && a_f->Is(RE::ENUM_FORM_ID::kWEAP) ? static_cast<const RE::TESObjectWEAP*>(a_f) : nullptr;
		if (!w || static_cast<int>(w->weaponData.type) != GRENADE || !w->weaponData.rangedData) {
			return nullptr;
		}
		const auto p = w->weaponData.rangedData->overrideProjectile;
		// Only those that do harm (the pulse ones, by enchantment): quest flares are also grenades to the game.
		const auto x = p ? p->data.explosionType : nullptr;
		return x && (x->data.damage > 0 || x->formEnchanting) ? p : nullptr;
	}
	inline bool Kind(const RE::TESForm* a_f, std::uint32_t a_k)
	{
		const auto k = world::Form<RE::BGSKeyword>(a_k);
		const auto l = a_f->As<RE::BGSKeywordForm>();
		return k && l && l->HasKeyword(k, nullptr);
	}
	inline bool Syringe(const RE::TESForm* a_f) { return Kind(a_f, STIMPAK); }
	// What they carry that the player could take from them in the trade. What belongs to a quest or never shows in a list stays out.
	inline std::vector<Item> Pocket(const RE::TESObjectREFR* a_r)
	{
		std::vector<Item> v;
		if (const auto i = a_r->inventoryList) {
			RE::BSAutoReadLock l(i->rwLock);
			for (const auto& e : i->data) {
				using T = RE::ENUM_FORM_ID;
				if (!e.object || !e.stackData) {
					continue;
				}
				const auto type = e.object->GetFormType();
				const auto sort = type == T::kALCH || Projectile(e.object) ? Sort::Aid : type == T::kAMMO ? Sort::Ammo : type == T::kWEAP ? Sort::Weapon : type == T::kARMO ? Sort::Clothes : type == T::kMISC || type == T::kBOOK || type == T::kINGR ? Sort::Other : Sort::All;
				if (sort == Sort::All) {
					continue;
				}
				std::uint32_t n = 0, k = 0;
				bool used = false, quest = false;
				for (auto p = e.stackData.get(); p; p = p->nextStack.get(), ++k) {
					n += p->GetCount();
					used |= sort != Sort::Aid && p->IsEquipped();
					quest |= p->extra && reinterpret_cast<bool (*)(const RE::BGSInventoryItem*, std::uint32_t)>(world::Rva(0x1A6390))(&e, k);  // IsQuestObject
				}
				const auto instance = e.stackData->extra ? reinterpret_cast<void* (*)(const RE::BGSInventoryItem*, std::uint32_t)>(world::Rva(0x1A61F0))(&e, 0) : nullptr;
				if (!n || quest || !reinterpret_cast<bool (*)(void*, RE::TESBoundObject*, void*)>(world::Rva(0x42BA40))(nullptr, e.object, instance)) {  // the game's own test for the lists
					continue;
				}
				// A weapon or a piece of armor has the name of its modifications, the one the player reads.
				const auto shown = (sort == Sort::Weapon || sort == Sort::Clothes) && e.stackData->extra ? reinterpret_cast<const char* (*)(const RE::BGSInventoryItem*, std::uint32_t)>(world::Rva(0x1A6510))(&e, 0) : nullptr;
				if (auto name = shown && *shown ? world::Cleaned(shown) : world::Name(e.object); !name.empty()) {
					v.push_back({ e.object, n, std::move(name), sort, used });
				}
			}
		}
		std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
		return v;
	}
	inline RE::BSScript::Variable Thing(RE::TESForm* a_f)
	{
		using T = RE::ENUM_FORM_ID;
		switch (a_f->GetFormType()) {
		case T::kALCH: return world::As("Form", static_cast<RE::AlchemyItem*>(a_f));
		case T::kWEAP: return world::As("Form", static_cast<RE::TESObjectWEAP*>(a_f));
		case T::kMISC: return world::As("Form", static_cast<RE::TESObjectMISC*>(a_f));
		case T::kINGR: return world::As("Form", static_cast<RE::IngredientItem*>(a_f));
		case T::kAMMO: return world::As("Form", static_cast<RE::TESAmmo*>(a_f));
		case T::kARMO: return world::As("Form", static_cast<RE::TESObjectARMO*>(a_f));
		case T::kBOOK: return world::As("Form", static_cast<RE::TESObjectBOOK*>(a_f));
		default: return {};
		}
	}
	inline bool TakeOut(RE::Actor* a_from, RE::TESForm* a_f, int a_n, RE::TESObjectREFR* a_stop, bool a_silent)
	{
		return world::CallOut(a_from, "Actor", "RemoveItem", { Thing(a_f), world::Var(a_n), world::Var(a_silent), a_stop ? world::As("ObjectReference", a_stop) : RE::BSScript::Variable{} });
	}

	// ------------------------------------------------------------ cooking
	struct Dish
	{
		RE::BGSConstructibleObject* r{ nullptr };
		std::string name;
	};
	inline RE::TESObjectREFR* Stove(RE::Actor* a_me)
	{
		RE::TESObjectREFR* m = nullptr;
		float farAway = 1400;
		if (const auto c = a_me->GetParentCell()) {
			RE::BSAutoLock l(c->spinLock);
			for (const auto& r : c->references) {
				if (r && !(r->formFlags & 0x820) && r->data.objectReference && r->data.objectReference->Is(RE::ENUM_FORM_ID::kFURN) && r->Get3D() && world::Mark(r.get(), STOVE)) {
					if (const float d = world::DistanceOf(a_me, r.get()); d < farAway) {
						farAway = d;
						m = r.get();
					}
				}
			}
		}
		return m;
	}
	// What can be made with what the two carry. The recipes are those of the game and of the mods, with the same requirements.
	inline std::vector<Dish> MenuOf(RE::Actor* a_me, RE::PlayerCharacter* a_j)
	{
		static const auto recipes = [] {
			std::vector<RE::BGSConstructibleObject*> v;
			const auto k = world::Form<RE::BGSKeyword>(STOVE);
			if (const auto d = RE::TESDataHandler::GetSingleton(); d && k) {
				for (const auto r : d->GetFormArray<RE::BGSConstructibleObject>()) {
					if (r && r->benchKeyword == k && r->requiredItems && !r->requiredItems->empty() && r->createdItem && r->createdItem->Is(RE::ENUM_FORM_ID::kALCH)) {
						v.push_back(r);
					}
				}
			}
			return v;
		}();
		std::vector<Dish> v;
		for (const auto r : recipes) {
			const bool has = std::all_of(r->requiredItems->begin(), r->requiredItems->end(), [&](const auto& x) {
				return x.first && Thing(x.first).template is<RE::BSScript::Object>() && world::HowManyOf(a_me, x.first->GetFormID()) + world::HowManyOf(a_j, x.first->GetFormID()) >= x.second.i;
			});
			if (!has || (r->conditions && !reinterpret_cast<bool (*)(const RE::TESCondition*, RE::TESObjectREFR*, RE::TESObjectREFR*)>(world::Rva(0x72AF80))(&r->conditions, a_j, a_j))) {
				continue;
			}
			auto n = world::Name(r->createdItem);
			if (!n.empty() && std::none_of(v.begin(), v.end(), [&](const Dish& p) { return p.name == n; })) {
				v.push_back({ r, std::move(n) });
			}
		}
		std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
		return v;
	}

	// For the scene: only what exists now. The whole pack goes only when the player says something; what they speak of comes first in it.
	inline std::string Say(RE::Actor* a_me, RE::PlayerCharacter* a_j, const std::string& a_saying)
	{
		std::string s;
		if (g_handOver || g_apply || g_grenade) {
			const auto v = Pocket(a_me);
			const auto list = [&](Sort a_sort, std::size_t a_limit) {
				std::vector<std::pair<std::uint32_t, std::string>> r;
				for (const auto& x : v) {
					if (x.sort == a_sort && !x.used) {
						r.emplace_back(x.n, x.name);
					}
				}
				return arc::Listing(std::move(r), a_saying, a_limit);
			};
			s = list(Sort::Aid, 14);
			s = s.empty() ? " You carry no aid items or grenades." : " Aid items and grenades you carry: " + s + ".";
			if (g_handOver && !a_saying.empty()) {
				std::string more;
				for (const auto& [sort, called, limit] : { std::tuple{ Sort::Ammo, "ammo", 8 }, { Sort::Weapon, "weapons", 6 }, { Sort::Clothes, "clothes and armor", 6 }, { Sort::Other, "other things", 8 } }) {
					const auto l = list(sort, static_cast<std::size_t>(limit));
					more += l.empty() ? "" : (more.empty() ? "" : "; ") + std::string(called) + ": " + l;
				}
				s += more.empty() ? "" : " Also in your pack: " + more + ".";
			}
		}
		if (world::Travels(a_me) && g_cook && Stove(a_me)) {
			const auto v = MenuOf(a_me, a_j);
			std::string p;
			for (std::size_t i = 0; i < std::min<std::size_t>(v.size(), 12); ++i) {
				p += (p.empty() ? "" : ", ") + v[i].name;
			}
			s += p.empty() ? " There is a cooking station here, but neither of you has the ingredients for anything." : " There is a cooking station here. With what you and the player carry, you can cook: " + p + ".";
		}
		return s;
	}

	// ------------------------------------------------------------ the task
	enum class Build
	{
		Nothing,
		HandOver,
		Apply,
		Gift,  // what the game itself gives them for the player
		Grenade,
		Cook
	};
	struct Task
	{
		Build build{ Build::Nothing };
		std::uint32_t whom{ 0 }, item{ 0 };
		RE::ObjectRefHandle target;
		RE::BGSConstructibleObject* recipe{ nullptr };
		std::string name;
		int n{ 1 }, step{ 0 };
		std::uint32_t before{ 0 }, playerBefore{ 0 };
		std::uint64_t since{ 0 }, hour{ 0 };
		std::vector<RE::TESForm*> gifts;  // everything the gift may turn out to be
	};
	inline Task g_t;
	inline bool Busy(const RE::Actor* a_it) { return g_t.build != Build::Nothing && g_t.whom == a_it->GetFormID(); }

	inline void Gesture(RE::Actor* a_it, const RE::TESForm* a_f, bool a_syringe)
	{
		if (world::InCombat(a_it) && !a_syringe) {
			return;
		}
		if (still) {
			still(3500);
		}
		const auto arm = Kind(a_f, WATER) ? 0x1394BFU : Kind(a_f, FOOD) ? 0x0666BAU : 0x1394D0U;
		// HandyGiveWater, Food and Stimpak suit the robots with three arms; for people, the injection on someone else or the gesture of handing over.
		const auto idle = world::Mark(a_it, 0x2CB73) || !world::Mark(a_it, 0x13794) ? arm : a_syringe ? RE::PowerArmor::ActorInPowerArmor(*a_it) ? 0x2167C0U : 0x0C30F9U : 0x0CEA8DU;
		gestures::Piece p;
		p.number = idle;
		p.file = "Fallout4.esm";
		Body::Build(a_it, p);
	}

	inline float Weight(const RE::BGSProjectile* a_p)
	{
		// A grenade (bit 17) falls with the whole weight of the world; the rest, with the fraction of the projectile.
		return (a_p->data.flags >> 17 & 1 ? 1.0F : a_p->data.gravity) * *reinterpret_cast<const float*>(world::Rva(0x5AD87C0));
	}
	// Empty = it can be thrown. a_launch: really throws it.
	inline std::string Launch(RE::Actor* a_me, RE::PlayerCharacter* a_j, RE::Actor* a_target, RE::TESObjectWEAP* a_w, bool a_launch)
	{
		const auto p = Projectile(a_w);
		if (!p || !a_me->parentCell) {
			return "nothing happened.";
		}
		const auto &origin = a_me->data.location, &until = a_target->data.location;
		const float heading = std::atan2(until.x - origin.x, until.y - origin.y);
		RE::NiPoint3 hand{ origin.x + std::sin(heading) * 45, origin.y + std::cos(heading) * 45, origin.z + 105 }, finishAt{ until.x, until.y, until.z + 25 };
		const float farAway = std::hypot(finishAt.x - hand.x, finishAt.y - hand.y), radius = p->data.explosionType->data.outerRadius;
		const auto name = world::Name(a_target->GetNPC());
		if (world::DistanceOf(a_j, a_target) < radius * 1.1F + 60) {
			return "you held back: the player is too close to " + name + " and the blast would hurt them.";
		}
		if (farAway < radius * 1.1F + 60) {
			return "you held back: " + name + " is so close that the blast would hurt you too.";
		}
		const float velocity = p->data.speed, weight = Weight(p);
		bool reach = false;
		for (const bool tall : { false, true }) {
			const auto a = arc::AngleOf(farAway, finishAt.z - hand.z, velocity, weight, tall);
			if (!a) {
				continue;
			}
			reach = true;
			// The aim the game checks: a point at the height of where it is pointed. It walks the arc and says what it hits.
			const RE::NiPoint3 aim{ finishAt.x, finishAt.y, hand.z + std::tan(*a) * farAway };
			RE::NiPoint3 matches = finishAt;
			RE::TESObjectREFR* hitRef = nullptr;
			float part = 1;
			using free_t = bool(RE::Actor*, RE::BGSProjectile*, float, const RE::NiPoint3*, const RE::NiPoint3*, RE::NiPoint3*, RE::TESObjectREFR**, float*);
			const bool freeOne = reinterpret_cast<free_t*>(world::Rva(0x10B0DC0))(a_me, p, velocity, &hand, &aim, &matches, &hitRef, &part);
			if (!freeOne && hitRef != a_target && std::hypot(matches.x - finishAt.x, matches.y - finishAt.y, matches.z - finishAt.z) > 140) {
				continue;
			}
			if (a_launch) {
				alignas(16) std::byte raw[sizeof(RE::ProjectileLaunchData)]{};
				const auto d = reinterpret_cast<RE::ProjectileLaunchData*>(raw);
				reinterpret_cast<void* (*)(void*)>(world::Rva(0x1241C0))(d);
				d->origin = hand;
				d->projectileBase = p;
				d->shooter = a_me;
				d->shooterCombatController = a_me->combatController;
				*reinterpret_cast<RE::TESForm**>(raw + 0x30) = a_w;
				*reinterpret_cast<std::uint32_t*>(raw + 0x48) = 2;  // the place of the grenades
				d->zAngle = heading;
				d->xAngle = -*a;
				d->parentCell = a_me->parentCell;
				std::uint32_t left = 0;
				reinterpret_cast<std::uint32_t* (*)(std::uint32_t*, const void*)>(world::Rva(0xFCA260))(&left, d);
				logger::info("grenade: far {:.0f}, angle {:.2f}, speed {:.0f}, weight {:.0f}, radius {:.0f} -> {:08X}", farAway, *a, velocity, weight, radius, left);
				return left ? "" : "nothing happened.";
			}
			return {};
		}
		return reach ? "you held back: something stands in the way of a throw at " + name + "." : "you held back: " + name + " is too far away for a throw.";
	}

	inline std::uint32_t Received(const RE::PlayerCharacter* a_j, const std::vector<RE::TESForm*>& a_v)
	{
		std::uint32_t n = 0;
		for (const auto f : a_v) {
			n += world::HowManyOf(a_j, f->GetFormID());
		}
		return n;
	}
	inline bool IsTheGift(const RE::Actor* a_me, const std::string& a_called)
	{
		const auto i = world::g_gifts.find(a_me->GetFormID());
		if (!world::g_gives || i == world::g_gifts.end()) {
			return false;
		}
		std::vector<std::string> v;
		world::NamesFromList(RE::TESForm::GetFormByID(i->second), v);
		return a_called.empty() || a_called.find("gift") != a_called.npos || arc::Which(v, a_called) >= 0;
	}
	// The gift belongs to the game: its script hands it over and starts the clock of the next one. It does not take travelling together.
	inline std::string AskGift(RE::Actor* a_me)
	{
		const auto o = world::WhatIsGiven(a_me);
		if (o.empty()) {
			return "nothing: you have no gifts to give.";
		}
		if (!world::HasGift(a_me)) {
			return "nothing: the next gift is not ready yet.";
		}
		if (Busy(a_me)) {
			return "nothing: you were still busy with the last thing.";
		}
		Task t;
		world::FormsFromList(RE::TESForm::GetFormByID(world::g_gifts.at(a_me->GetFormID())), t.gifts);
		if (t.gifts.empty()) {
			return "nothing: you have no gifts to give.";
		}
		t.build = Build::Gift;
		t.whom = a_me->GetFormID();
		t.item = t.gifts.front()->GetFormID();
		t.name = o;
		t.since = t.hour = GetTickCount64();
		g_t = std::move(t);
		if (callOut) {
			callOut(a_me);
		}
		return "you are handing the player your gift (" + o + ").";
	}

	// Empty = the order does not belong here.
	inline std::string Ask(RE::Actor* a_me, RE::PlayerCharacter* a_j, const std::string& a_that)
	{
		const auto cutAt = a_that.find(' ');
		const auto verb = a_that.substr(0, cutAt);
		auto restOf = cutAt == a_that.npos ? std::string{} : a_that.substr(cutAt + 1);
		if (verb == "give" && restOf.empty()) {
			return AskGift(a_me);
		}
		if (restOf.empty() || (verb != "give" && verb != "apply" && verb != "throw" && verb != "cook")) {
			return {};
		}
		if (!world::Travels(a_me) && (verb == "throw" || verb == "cook")) {  // what they carry is within the player's reach at any time, as in the game's trade
			return "nothing: you only do that while travelling with the player.";
		}
		if (g_t.build != Build::Nothing && g_t.whom == a_me->GetFormID()) {
			return "nothing: you were still busy with the last thing.";
		}
		const auto now = GetTickCount64();
		Task t;
		t.whom = a_me->GetFormID();
		t.since = t.hour = now;
		const auto nothing = "nothing: there is no such action."s;
		if (verb == "cook") {
			const auto f = g_cook ? Stove(a_me) : nullptr;
			if (!g_cook) {
				return nothing;
			}
			if (!f) {
				return "nothing: there is no cooking station close by.";
			}
			if (world::InCombat(a_me) || world::InCombat(a_j)) {
				return "nothing: this is no time to cook.";
			}
			const auto v = MenuOf(a_me, a_j);
			std::vector<std::string> names;
			for (const auto& p : v) {
				names.push_back(p.name);
			}
			const int i = arc::Which(names, restOf);
			if (i < 0) {
				return "nothing: you do not have the ingredients for that.";
			}
			t.build = Build::Cook;
			t.recipe = v[static_cast<std::size_t>(i)].r;
			t.item = t.recipe->createdItem->GetFormID();
			t.name = v[static_cast<std::size_t>(i)].name;
			t.n = std::max<int>(1, t.recipe->data.numConstructed);
			t.target = RE::ObjectRefHandle(f);
			if (release) {
				release();
			}
			world::Order(a_me, f, 5);
			g_t = std::move(t);
			return "you went to the cooking station to make " + g_t.name + ".";
		}
		std::string where;
		if (verb == "throw") {
			const auto e = restOf.rfind("at ");
			where = e == restOf.npos ? restOf : restOf.substr(e + 3);
			restOf = e == restOf.npos ? "" : restOf.substr(0, e);
		}
		const auto v = Pocket(a_me);
		std::vector<std::string> names;
		std::vector<const Item*> whichOnes;
		for (const auto& x : v) {
			if ((verb == "apply" && !x.o->Is(RE::ENUM_FORM_ID::kALCH)) || (verb == "throw" && !Projectile(x.o))) {
				continue;
			}
			names.push_back(x.name);
			whichOnes.push_back(&x);
		}
		int i = arc::Which(names, restOf);
		std::uint32_t howMany = 0;
		if (const auto [n, what] = arc::Amount(restOf); n && verb == "give" && (i < 0 || !(arc::Simple(names[static_cast<std::size_t>(i)]) + " ").starts_with(restOf.substr(0, restOf.find(' ') + 1)))) {
			howMany = n;
			restOf = what;
			i = arc::Which(names, restOf);
		}
		if (i < 0 && verb == "give") {  // asked for by kind
			const auto kind = restOf == "water" ? WATER : restOf == "food" ? FOOD : 0U;
			const auto k = std::find_if(whichOnes.begin(), whichOnes.end(), [&](const Item* x) { return kind && Kind(x->o, kind); });
			i = k == whichOnes.end() ? -1 : static_cast<int>(k - whichOnes.begin());
		}
		if (verb == "throw") {
			if (!g_grenade) {
				return nothing;
			}
			i = i < 0 && !names.empty() ? 0 : i;
			if (i < 0) {
				return "nothing: you carry no grenades.";
			}
			const auto n = static_cast<std::size_t>(std::strtoul(where.c_str(), nullptr, 10));
			const auto r = n >= 1 && n <= world::g_list.size() ? world::g_list[n - 1].get() : nullptr;
			const auto target = r && r->Is(RE::ENUM_FORM_ID::kACHR) ? static_cast<RE::Actor*>(r.get()) : nullptr;
			if (!target || target->IsDead(false) || !target->Get3D()) {
				return "nothing: that is not something to throw a grenade at.";
			}
			if (!world::Hostile(target, a_j)) {  // never an innocent by a mistake of the model
				return "you held back: " + world::Name(target->GetNPC()) + " is not hostile.";
			}
			const auto w = static_cast<RE::TESObjectWEAP*>(whichOnes[static_cast<std::size_t>(i)]->o);
			if (auto notThis = Launch(a_me, a_j, target, w, false); !notThis.empty()) {
				return notThis;
			}
			t.build = Build::Grenade;
			t.target = RE::ObjectRefHandle(target);
		} else {
			if (verb == "give" && (i < 0 || !g_handOver) && IsTheGift(a_me, restOf)) {
				return AskGift(a_me);
			}
			if (verb == "give" ? !g_handOver : !g_apply) {
				return nothing;
			}
			if (i < 0) {
				return "nothing: you do not carry that.";
			}
			if (whichOnes[static_cast<std::size_t>(i)]->used) {
				return "nothing: that is what you are wearing or holding yourself.";
			}
			t.build = verb == "give" ? Build::HandOver : Build::Apply;
			const auto o = whichOnes[static_cast<std::size_t>(i)]->o;
			if (t.build == Build::Apply && Syringe(o)) {
				const auto value = RE::ActorValue::GetSingleton();
				const auto m = value && value->health ? a_j->GetPermanentActorValue(*value->health) : 0.0F;
				const bool whole = std::all_of(std::begin(world::MEMBERS), std::end(world::MEMBERS), [&](const auto& x) { const auto q = world::ValueOf(a_j, x.first); return !q || *q > 0; });
				if (m > 0 && a_j->GetActorValue(*value->health) >= m * 0.99F && whole) {
					return "nothing: the player is not hurt, so you kept it.";
				}
			}
		}
		const auto& x = *whichOnes[static_cast<std::size_t>(i)];
		t.item = x.o->GetFormID();
		t.name = x.name;
		t.before = x.n;
		if (t.build == Build::HandOver) {  // ammunition goes by the handful, the rest one at a time
			t.n = static_cast<int>(std::min(howMany ? howMany : x.sort == Sort::Ammo ? x.n : 1U, x.n));
		}
		g_t = std::move(t);
		if (g_t.build != Build::Grenade && callOut) {
			callOut(a_me);
		}
		return g_t.build == Build::Grenade ? "you are throwing a " + g_t.name + "." : g_t.build == Build::HandOver ? "you are handing the player " + std::to_string(g_t.n) + " " + g_t.name + "." : "you are using a " + g_t.name + " on the player.";
	}

	inline void Finish(const std::string& a_t)
	{
		logger::info("hands: {}", a_t);
		world::g_done = a_t;
		g_t = {};
	}
	// Another save, or the companion left.
	inline void Forget() { g_t = {}; }

	inline void Step(RE::PlayerCharacter* j)
	{
		if (g_t.build == Build::Nothing || !j) {
			return;
		}
		const auto now = GetTickCount64();
		auto& t = g_t;
		const auto a = world::Form<RE::Actor>(t.whom);
		const auto f = RE::TESForm::GetFormByID(t.item);
		if (!a || !f || !a->currentProcess || !a->Get3D() || a->IsDead(true)) {
			return Forget();
		}
		if (now < t.hour) {
			return;
		}
		if (t.build == Build::Grenade) {
			const auto r = t.target.get();
			const auto target = r ? static_cast<RE::Actor*>(r.get()) : nullptr;
			if (!target || target->IsDead(false)) {
				return Finish("nothing: the target was already down.");
			}
			if (t.step++ == 0) {
				gestures::Piece p;
				p.number = 0x0CF927;  // CharacterWeaponGrenadeThrow: only people have it
				p.file = "Fallout4.esm";
				if (world::Mark(a, 0x13794) && world::InTheHand(a)) {
					Body::Build(a, p);
				}
				t.hour = now + 700;
				return;
			}
			if (world::HowManyOf(a, t.item) < t.before) {  // the game itself already threw one, in the gesture
				return Finish("you threw a " + t.name + ".");
			}
			const auto notThis = Launch(a, j, target, static_cast<RE::TESObjectWEAP*>(f), true);
			if (notThis.empty()) {
				TakeOut(a, f, 1, nullptr, true);
			}
			return Finish(notThis.empty() ? "you threw a " + t.name + " at " + world::Name(target->GetNPC()) + "." : notThis);
		}
		if (t.build == Build::Cook) {
			const auto r = t.target.get();
			if (!r || !r->Get3D() || now - t.since > 45000) {
				world::CallOut(world::Followers(), "FollowersScript", "FollowerFollow", { world::As("Actor", a) });
				return Finish("nothing: you could not get to the cooking station.");
			}
			if (world::InCombat(a)) {
				world::CallOut(world::Followers(), "FollowersScript", "FollowerFollow", { world::As("Actor", a) });
				return Finish("you had to leave the cooking: a fight broke out.");
			}
			if (t.step == 0) {
				if (world::DistanceOf(a, r.get()) < 190 || static_cast<int>(a->interactingState) != 0) {
					t.step = 1;
					t.hour = now + 6000;
				}
				return;
			}
			const auto v = MenuOf(a, j);
			world::CallOut(world::Followers(), "FollowersScript", "FollowerFollow", { world::As("Actor", a) });
			if (std::none_of(v.begin(), v.end(), [&](const Dish& p) { return p.r == t.recipe; })) {
				return Finish("nothing: some of the ingredients were gone.");
			}
			for (const auto& x : *t.recipe->requiredItems) {
				const auto n = static_cast<int>(x.second.i), myOnes = std::min(n, static_cast<int>(world::HowManyOf(a, x.first->GetFormID())));
				if (myOnes) {
					TakeOut(a, x.first, myOnes, nullptr, true);
				}
				if (n > myOnes) {
					TakeOut(j, x.first, n - myOnes, nullptr, false);
				}
			}
			t.before = world::HowManyOf(a, t.item);
			world::CallOut(a, "Actor", "AddItem", { Thing(f), world::Var(t.n), world::Var(true) });
			t.before += static_cast<std::uint32_t>(t.n);
			t.build = Build::HandOver;  // whoever cooked takes the dish
			t.name += " you cooked";
			t.step = 0;
			t.since = now;
			t.hour = now + 1500;
			if (callOut) {
				callOut(a);
			}
			return;
		}
		// Handing over and using: near the player. In combat they do not stop fighting to come, so it counts from a little farther away.
		if (t.step == 0) {
			if (!world::SamePlace(a, j) || world::DistanceOf(a, j) > (world::InCombat(a) ? 420.0F : 215.0F)) {
				if (now - t.since <= 14000) {
					return;
				}
				if (t.build != Build::Gift || !world::SamePlace(a, j) || world::DistanceOf(a, j) > 700) {
					return Finish("nothing: you could not reach the player.");
				}
			}
			Gesture(a, f, t.build == Build::Apply && Syringe(f));
			t.step = 1;
			t.hour = now + 1100;
			return;
		}
		if (t.build == Build::Gift && t.step == 1) {
			t.playerBefore = Received(j, t.gifts);
			if (!world::CallOut(a, "companionactorscript", "GivePlayerItem", {})) {
				return Finish("nothing happened.");
			}
			t.step = 2;
			t.since = now;
			return;
		}
		if (t.build == Build::Gift) {  // only when it really reached the player's inventory
			if (Received(j, t.gifts) > t.playerBefore) {
				world::GaveGift(a);
				return Finish("you gave the player your gift (" + t.name + ").");
			}
			if (now - t.since > 5000) {
				Finish("nothing happened.");
			}
			return;
		}
		if (t.step == 1) {
			if (world::HowManyOf(a, t.item) < static_cast<std::uint32_t>(t.n)) {
				return Finish("nothing: you do not have it any more.");
			}
			t.playerBefore = world::HowManyOf(j, t.item);
			TakeOut(a, f, t.n, j, t.build == Build::Apply);
			t.step = 2;
			t.since = now;
			return;
		}
		if (t.step == 2) {  // only when it really reached the player's inventory
			if (world::HowManyOf(j, t.item) <= t.playerBefore) {
				if (now - t.since > 5000) {
					Finish("nothing happened.");
				}
				return;
			}
			if (t.build == Build::HandOver) {
				return Finish(fmt::format(FMT_STRING("you gave the player {} {}."), t.n, t.name));
			}
			world::CallOut(static_cast<RE::Actor*>(j), "Actor", "EquipItem", { Thing(f), world::Var(false), world::Var(false) });
			t.step = 3;
			t.since = now;
			return;
		}
		if (world::HowManyOf(j, t.item) <= t.playerBefore) {
			return Finish("you used a " + t.name + " on the player.");
		}
		if (now - t.since > 5000) {
			Finish("the player could not take the " + t.name + " now, so you left it with them.");
		}
	}
}
