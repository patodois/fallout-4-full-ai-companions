#pragma once
// "Codsworth liked that." Each act that touches the affinity goes through FollowersScript.SendAffinityEvent, which marks on it when it can
// count again. That mark changed = the act happened now. What each one thinks of the act is in their script: a list of acts and weights.
// Watching the affinity number does not work: with it at the maximum, or held at a step, the game says "liked" and the number does not change.
// Everything here only reads the scripts. Main thread only.
#include "remarks.h"
#include "world.h"
#include "opinion.h"

namespace taste
{
	using RE::BSScript::Array;
	using RE::BSScript::Object;
	using RE::BSScript::Struct;
	using RE::BSScript::Variable;

	inline RE::BSTSmartPointer<Object> Script(std::size_t a_h, const char* a_called)
	{
		RE::BSTSmartPointer<Object> o;
		const auto vm = world::Machine();
		if (vm && a_h != vm->GetObjectHandlePolicy().EmptyHandle()) {
			vm->FindBoundObject(a_h, a_called, false, o, false);
		}
		return o;
	}
	template <class T>
	std::size_t Fist(T* a_f)
	{
		const auto vm = world::Machine();
		return vm && a_f ? vm->GetObjectHandlePolicy().GetHandleForObject(RE::BSScript::GetVMTypeID<T>(), a_f) : 0;
	}

	// The list of the script whose items are of this type ("eventdata"). Finding it by type avoids having to know in which position it is.
	inline RE::BSTSmartPointer<Array> List(const RE::BSTSmartPointer<Object>& a_that, std::string_view a_kind)
	{
		const std::uint32_t n = a_that && a_that->type ? a_that->type->GetVariableCount() : 0;
		for (std::uint32_t i = 0; i < n; ++i) {
			const auto& v = a_that->variables[i];
			const auto a = v.is<Array>() ? RE::BSScript::get<Array>(v) : nullptr;
			if (!a) {
				continue;
			}
			RE::BSAutoLock l(a->elementsLock);
			if (a->elements.empty() || !a->elements[0].is<Struct>()) {
				continue;
			}
			const auto s = RE::BSScript::get<Struct>(a->elements[0]);
			if (s && s->type && remarks::Lowercase(s->type->name.c_str()).ends_with(a_kind)) {
				return a;
			}
		}
		return nullptr;
	}
	inline const Variable* Field(const Struct& a_s, const char* a_called)
	{
		const auto i = a_s.type->varNameIndexMap.find(RE::BSFixedString(a_called));
		return i == a_s.type->varNameIndexMap.end() || i->second >= a_s.type->variables.size() ? nullptr : &a_s.variables[i->second];
	}
	inline RE::TESForm* Thing(const Struct& a_s, const char* a_called)
	{
		const auto v = Field(a_s, a_called);
		const auto o = v && v->is<Object>() ? RE::BSScript::get<Object>(*v) : nullptr;
		const auto vm = world::Machine();
		if (!o || !vm) {
			return nullptr;
		}
		const auto h = o->GetHandle();
		for (const auto t : { RE::ENUM_FORM_ID::kKYWD, RE::ENUM_FORM_ID::kGLOB, RE::ENUM_FORM_ID::kAVIF }) {
			if (vm->GetObjectHandlePolicy().HandleIsType(static_cast<std::uint32_t>(t), h)) {
				return static_cast<RE::TESForm*>(vm->GetObjectHandlePolicy().GetObjectForHandle(static_cast<std::uint32_t>(t), h));
			}
		}
		return nullptr;
	}
	template <class F>
	void Every(const RE::BSTSmartPointer<Array>& a_l, F&& a_f)
	{
		std::vector<RE::BSTSmartPointer<Struct>> v;
		if (a_l) {
			RE::BSAutoLock l(a_l->elementsLock);
			for (const auto& x : a_l->elements) {
				if (auto s = x.is<Struct>() ? RE::BSScript::get<Struct>(x) : nullptr; s && s->type) {
					v.push_back(std::move(s));
				}
			}
		}
		for (const auto& s : v) {
			if (!a_f(*s)) {
				return;
			}
		}
	}

	struct Deed
	{
		RE::BGSKeyword* which{ nullptr };
		RE::TESForm* pen{ nullptr };  // generous, violent...: counts for whoever does not have the act in the list
	};
	// The acts since the last time. a_loadId: when a save is loaded the marks are different, and none of this happened now.
	inline std::vector<Deed> FreshOnes(std::uint32_t a_loadId)
	{
		static std::map<std::uint32_t, float> before;
		static std::uint32_t loadId = 0xFFFFFFFF;
		const bool firstOne = std::exchange(loadId, a_loadId) != a_loadId;
		if (firstOne) {
			before.clear();
		}
		std::vector<Deed> r;
		Every(List(Script(Fist(world::Followers()), "FollowersScript"), "affinityeventdata"), [&](const Struct& s) {
			const auto k = Thing(s, "EventKeyword");
			const auto v = Field(s, "NextDayAllowed");
			if (!k || !k->Is(RE::ENUM_FORM_ID::kKYWD) || !v || !v->is<float>()) {
				return true;
			}
			const auto day = RE::BSScript::get<float>(*v);
			const auto [i, fresh] = before.try_emplace(k->GetFormID(), day);
			if (!fresh && std::exchange(i->second, day) != day) {
				r.push_back({ static_cast<RE::BGSKeyword*>(k), Thing(s, "AssociatedActorValue") });
			}
			return true;
		});
		return r;
	}

	// -2 hates, -1 dislikes, 0 does not care, 1 likes, 2 loves. The same order as the game: the act in their list; if it is not there, the trait.
	inline int Find(RE::Actor* a_it, const Deed& a_that)
	{
		const auto o = Script(Fist(a_it), "companionactorscript");
		std::optional<float> weight;
		Every(List(o, "eventdata"), [&](const Struct& s) {
			if (Thing(s, "Event_Keyword") != a_that.which) {
				return true;
			}
			const auto bare = Thing(s, "ConditionalGlobal"), g = Thing(s, "Disposition_Global");
			if (bare && bare->Is(RE::ENUM_FORM_ID::kGLOB) && static_cast<RE::TESGlobal*>(bare)->value <= 0) {
				return true;
			}
			weight = g && g->Is(RE::ENUM_FORM_ID::kGLOB) ? static_cast<RE::TESGlobal*>(g)->value : 0.0F;
			return false;
		});
		if (!weight && a_that.pen) {
			Every(List(o, "traitpreference"), [&](const Struct& s) {
				if (Thing(s, "Trait") != a_that.pen) {
					return true;
				}
				const auto v = Field(s, "Likes");
				weight = v && v->is<bool>() && RE::BSScript::get<bool>(*v) ? 15.0F : -15.0F;
				return false;
			});
		}
		return !weight ? 0 : Degree(*weight);
	}
}
