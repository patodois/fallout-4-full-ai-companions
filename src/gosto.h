#pragma once
// "Codsworth gostou disso." Cada ato que mexe com a afinidade passa por FollowersScript.SendAffinityEvent, que marca nele quando podera
// valer de novo. Essa marca mudou = o ato aconteceu agora. O que cada um acha do ato esta no script dele: uma lista de atos e pesos.
// Olhar o numero da afinidade nao serve: com ele no maximo, ou preso num degrau, o jogo diz "gostou" e o numero nao muda.
// Tudo aqui so le os scripts. So no fio principal.
#include "comentario.h"
#include "mundo.h"
#include "opiniao.h"

namespace gosto
{
	using RE::BSScript::Array;
	using RE::BSScript::Object;
	using RE::BSScript::Struct;
	using RE::BSScript::Variable;

	inline RE::BSTSmartPointer<Object> Script(std::size_t a_h, const char* a_nome)
	{
		RE::BSTSmartPointer<Object> o;
		const auto vm = mundo::Maquina();
		if (vm && a_h != vm->GetObjectHandlePolicy().EmptyHandle()) {
			vm->FindBoundObject(a_h, a_nome, false, o, false);
		}
		return o;
	}
	template <class T>
	std::size_t Punho(T* a_f)
	{
		const auto vm = mundo::Maquina();
		return vm && a_f ? vm->GetObjectHandlePolicy().GetHandleForObject(RE::BSScript::GetVMTypeID<T>(), a_f) : 0;
	}

	// A lista do script cujos itens sao deste tipo ("eventdata"). Achar pelo tipo dispensa saber em que posicao ela esta.
	inline RE::BSTSmartPointer<Array> Lista(const RE::BSTSmartPointer<Object>& a_o, std::string_view a_tipo)
	{
		const std::uint32_t n = a_o && a_o->type ? a_o->type->GetVariableCount() : 0;
		for (std::uint32_t i = 0; i < n; ++i) {
			const auto& v = a_o->variables[i];
			const auto a = v.is<Array>() ? RE::BSScript::get<Array>(v) : nullptr;
			if (!a) {
				continue;
			}
			RE::BSAutoLock l(a->elementsLock);
			if (a->elements.empty() || !a->elements[0].is<Struct>()) {
				continue;
			}
			const auto s = RE::BSScript::get<Struct>(a->elements[0]);
			if (s && s->type && comentario::Minuscula(s->type->name.c_str()).ends_with(a_tipo)) {
				return a;
			}
		}
		return nullptr;
	}
	inline const Variable* Campo(const Struct& a_s, const char* a_nome)
	{
		const auto i = a_s.type->varNameIndexMap.find(RE::BSFixedString(a_nome));
		return i == a_s.type->varNameIndexMap.end() || i->second >= a_s.type->variables.size() ? nullptr : &a_s.variables[i->second];
	}
	inline RE::TESForm* Coisa(const Struct& a_s, const char* a_nome)
	{
		const auto v = Campo(a_s, a_nome);
		const auto o = v && v->is<Object>() ? RE::BSScript::get<Object>(*v) : nullptr;
		const auto vm = mundo::Maquina();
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
	void Cada(const RE::BSTSmartPointer<Array>& a_l, F&& a_f)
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

	struct Ato
	{
		RE::BGSKeyword* qual{ nullptr };
		RE::TESForm* traco{ nullptr };  // generoso, violento...: vale para quem nao tem o ato na lista
	};
	// Os atos desde a ultima vez. a_carga: ao carregar um save as marcas sao outras, e nada disso aconteceu agora.
	inline std::vector<Ato> Novos(std::uint32_t a_carga)
	{
		static std::map<std::uint32_t, float> antes;
		static std::uint32_t carga = 0xFFFFFFFF;
		const bool primeira = std::exchange(carga, a_carga) != a_carga;
		if (primeira) {
			antes.clear();
		}
		std::vector<Ato> r;
		Cada(Lista(Script(Punho(mundo::Seguidores()), "FollowersScript"), "affinityeventdata"), [&](const Struct& s) {
			const auto k = Coisa(s, "EventKeyword");
			const auto v = Campo(s, "NextDayAllowed");
			if (!k || !k->Is(RE::ENUM_FORM_ID::kKYWD) || !v || !v->is<float>()) {
				return true;
			}
			const auto dia = RE::BSScript::get<float>(*v);
			const auto [i, novo] = antes.try_emplace(k->GetFormID(), dia);
			if (!novo && std::exchange(i->second, dia) != dia) {
				r.push_back({ static_cast<RE::BGSKeyword*>(k), Coisa(s, "AssociatedActorValue") });
			}
			return true;
		});
		return r;
	}

	// -2 odeia, -1 nao gosta, 0 tanto faz, 1 gosta, 2 adora. A mesma ordem do jogo: o ato na lista dele; se nao esta, o traco.
	inline int Acha(RE::Actor* a_a, const Ato& a_o)
	{
		const auto o = Script(Punho(a_a), "companionactorscript");
		std::optional<float> peso;
		Cada(Lista(o, "eventdata"), [&](const Struct& s) {
			if (Coisa(s, "Event_Keyword") != a_o.qual) {
				return true;
			}
			const auto so = Coisa(s, "ConditionalGlobal"), g = Coisa(s, "Disposition_Global");
			if (so && so->Is(RE::ENUM_FORM_ID::kGLOB) && static_cast<RE::TESGlobal*>(so)->value <= 0) {
				return true;
			}
			peso = g && g->Is(RE::ENUM_FORM_ID::kGLOB) ? static_cast<RE::TESGlobal*>(g)->value : 0.0F;
			return false;
		});
		if (!peso && a_o.traco) {
			Cada(Lista(o, "traitpreference"), [&](const Struct& s) {
				if (Coisa(s, "Trait") != a_o.traco) {
					return true;
				}
				const auto v = Campo(s, "Likes");
				peso = v && v->is<bool>() && RE::BSScript::get<bool>(*v) ? 15.0F : -15.0F;
				return false;
			});
		}
		return !peso ? 0 : Grau(*peso);
	}
}
