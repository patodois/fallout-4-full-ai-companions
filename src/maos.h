#pragma once
// O que ele faz com as maos: entregar uma coisa ao jogador, usar uma coisa no jogador, jogar uma granada, cozinhar.
// Cada uma leva alguns segundos (andar, gesto, item), entao fica uma tarefa por vez, conferida algumas vezes por segundo no fio principal.
// Os itens passam sempre pelas funcoes dos scripts do jogo; so a granada e lancada direto, com o mesmo arco dos inimigos.
#include "arco.h"
#include "corpo.h"
#include "mundo.h"

namespace maos
{
	inline std::atomic<bool> g_entrega{ true }, g_aplica{ true }, g_granada{ true }, g_cozinha{ true };  // no MCM
	inline std::function<void(RE::Actor*)> chama;  // anda ate o jogador
	inline std::function<void()> solta;

	constexpr std::uint32_t FOGAO = 0x102152, STIMPAK = 0xF4AEB;  // WorkbenchCooking, ObjectTypeStimpak
	constexpr int GRANADA = 10;                                   // tipo de arma do jogo

	struct Item
	{
		RE::TESBoundObject* o{ nullptr };
		std::uint32_t n{ 0 };
		std::string nome;
	};
	inline RE::BGSProjectile* Projetil(const RE::TESForm* a_f)
	{
		const auto w = a_f && a_f->Is(RE::ENUM_FORM_ID::kWEAP) ? static_cast<const RE::TESObjectWEAP*>(a_f) : nullptr;
		if (!w || static_cast<int>(w->weaponData.type) != GRANADA || !w->weaponData.rangedData) {
			return nullptr;
		}
		const auto p = w->weaponData.rangedData->overrideProjectile;
		// So as que fazem mal (as de pulso, por encantamento): os sinalizadores de missao tambem sao granadas para o jogo.
		const auto x = p ? p->data.explosionType : nullptr;
		return x && (x->data.damage > 0 || x->formEnchanting) ? p : nullptr;
	}
	inline bool Seringa(const RE::TESForm* a_f)
	{
		const auto k = mundo::Forma<RE::BGSKeyword>(STIMPAK);
		const auto l = a_f->As<RE::BGSKeywordForm>();
		return k && l && l->HasKeyword(k, nullptr);
	}
	// O que ele leva e serve para dar ou usar. A roupa e as armas dele ficam para a troca.
	inline std::vector<Item> Bolso(const RE::TESObjectREFR* a_r)
	{
		std::vector<Item> v;
		if (const auto i = a_r->inventoryList) {
			RE::BSAutoReadLock l(i->rwLock);
			for (const auto& e : i->data) {
				if (!e.object || !(e.object->Is(RE::ENUM_FORM_ID::kALCH) || Projetil(e.object))) {
					continue;
				}
				std::uint32_t n = 0;
				for (auto p = e.stackData.get(); p; p = p->nextStack.get()) {
					n += p->GetCount();
				}
				if (auto nome = mundo::Nome(e.object); n && !nome.empty()) {
					v.push_back({ e.object, n, std::move(nome) });
				}
			}
		}
		std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.nome < b.nome; });
		return v;
	}
	inline RE::BSScript::Variable Coisa(RE::TESForm* a_f)
	{
		using T = RE::ENUM_FORM_ID;
		switch (a_f->GetFormType()) {
		case T::kALCH: return mundo::Var(static_cast<RE::AlchemyItem*>(a_f));
		case T::kWEAP: return mundo::Var(static_cast<RE::TESObjectWEAP*>(a_f));
		case T::kMISC: return mundo::Var(static_cast<RE::TESObjectMISC*>(a_f));
		case T::kINGR: return mundo::Var(static_cast<RE::IngredientItem*>(a_f));
		case T::kAMMO: return mundo::Var(static_cast<RE::TESAmmo*>(a_f));
		default: return {};
		}
	}
	inline bool Tira(RE::Actor* a_de, RE::TESForm* a_f, int a_n, RE::TESObjectREFR* a_para, bool a_calado)
	{
		return mundo::Chama(a_de, "Actor", "RemoveItem", { Coisa(a_f), mundo::Var(a_n), mundo::Var(a_calado), a_para ? mundo::Var(a_para) : RE::BSScript::Variable{} });
	}

	// ------------------------------------------------------------ cozinhar
	struct Prato
	{
		RE::BGSConstructibleObject* r{ nullptr };
		std::string nome;
	};
	inline RE::TESObjectREFR* Fogao(RE::Actor* a_eu)
	{
		RE::TESObjectREFR* m = nullptr;
		float longe = 1400;
		if (const auto c = a_eu->GetParentCell()) {
			RE::BSAutoLock l(c->spinLock);
			for (const auto& r : c->references) {
				if (r && !(r->formFlags & 0x820) && r->data.objectReference && r->data.objectReference->Is(RE::ENUM_FORM_ID::kFURN) && r->Get3D() && mundo::Marca(r.get(), FOGAO)) {
					if (const float d = mundo::Distancia(a_eu, r.get()); d < longe) {
						longe = d;
						m = r.get();
					}
				}
			}
		}
		return m;
	}
	// O que da para fazer com o que os dois levam. As receitas sao as do jogo e dos mods, com as mesmas exigencias.
	inline std::vector<Prato> Cardapio(RE::Actor* a_eu, RE::PlayerCharacter* a_j)
	{
		static const auto receitas = [] {
			std::vector<RE::BGSConstructibleObject*> v;
			const auto k = mundo::Forma<RE::BGSKeyword>(FOGAO);
			if (const auto d = RE::TESDataHandler::GetSingleton(); d && k) {
				for (const auto r : d->GetFormArray<RE::BGSConstructibleObject>()) {
					if (r && r->benchKeyword == k && r->requiredItems && !r->requiredItems->empty() && r->createdItem && r->createdItem->Is(RE::ENUM_FORM_ID::kALCH)) {
						v.push_back(r);
					}
				}
			}
			return v;
		}();
		std::vector<Prato> v;
		for (const auto r : receitas) {
			const bool tem = std::all_of(r->requiredItems->begin(), r->requiredItems->end(), [&](const auto& x) {
				return x.first && Coisa(x.first).template is<RE::BSScript::Object>() && mundo::Quantos(a_eu, x.first->GetFormID()) + mundo::Quantos(a_j, x.first->GetFormID()) >= x.second.i;
			});
			if (!tem || (r->conditions && !reinterpret_cast<bool (*)(const RE::TESCondition*, RE::TESObjectREFR*, RE::TESObjectREFR*)>(mundo::Rva(0x72AF80))(&r->conditions, a_j, a_j))) {
				continue;
			}
			auto n = mundo::Nome(r->createdItem);
			if (!n.empty() && std::none_of(v.begin(), v.end(), [&](const Prato& p) { return p.nome == n; })) {
				v.push_back({ r, std::move(n) });
			}
		}
		std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.nome < b.nome; });
		return v;
	}

	// Para a cena: so o que existe agora.
	inline std::string Diz(RE::Actor* a_eu, RE::PlayerCharacter* a_j)
	{
		if (!mundo::Viaja(a_eu)) {
			return {};
		}
		std::string s;
		if (g_entrega || g_aplica || g_granada) {
			const auto v = Bolso(a_eu);
			for (std::size_t i = 0; i < std::min<std::size_t>(v.size(), 14); ++i) {
				s += fmt::format(FMT_STRING("{}{} {}"), s.empty() ? "" : ", ", v[i].n, v[i].nome);
			}
			s = s.empty() ? " You carry no aid items or grenades." : " Aid items and grenades you carry: " + s + ".";
		}
		if (g_cozinha && Fogao(a_eu)) {
			const auto v = Cardapio(a_eu, a_j);
			std::string p;
			for (std::size_t i = 0; i < std::min<std::size_t>(v.size(), 12); ++i) {
				p += (p.empty() ? "" : ", ") + v[i].nome;
			}
			s += p.empty() ? " There is a cooking station here, but neither of you has the ingredients for anything." : " There is a cooking station here. With what you and the player carry, you can cook: " + p + ".";
		}
		return s;
	}

	// ------------------------------------------------------------ a tarefa
	enum class Faz
	{
		Nada,
		Entrega,
		Aplica,
		Granada,
		Cozinha
	};
	struct Tarefa
	{
		Faz faz{ Faz::Nada };
		std::uint32_t quem{ 0 }, item{ 0 };
		RE::ObjectRefHandle alvo;
		RE::BGSConstructibleObject* receita{ nullptr };
		std::string nome;
		int n{ 1 }, passo{ 0 };
		std::uint32_t antes{ 0 }, antesJ{ 0 };
		std::uint64_t desde{ 0 }, hora{ 0 };
	};
	inline Tarefa g_t;

	inline void Gesto(RE::Actor* a_a, bool a_seringa)
	{
		if (mundo::EmCombate(a_a) && !a_seringa) {
			return;
		}
		// HandyGiveStimpak serve aos robos de tres bracos; nas pessoas, a injecao no outro ou o gesto de entregar.
		const auto idle = mundo::Marca(a_a, 0x2CB73) || !mundo::Marca(a_a, 0x13794) ? 0x1394D0U : a_seringa ? RE::PowerArmor::ActorInPowerArmor(*a_a) ? 0x2167C0U : 0x0C30F9U : 0x0CEA8DU;
		gestos::Peca p;
		p.numero = idle;
		p.arquivo = "Fallout4.esm";
		Corpo::Faz(a_a, p);
	}

	inline float Peso(const RE::BGSProjectile* a_p)
	{
		// Granada (bit 17) cai com o peso inteiro do mundo; o resto, com a fracao do projetil.
		return (a_p->data.flags >> 17 & 1 ? 1.0F : a_p->data.gravity) * *reinterpret_cast<const float*>(mundo::Rva(0x5AD87C0));
	}
	// Vazio = da para jogar. a_lanca: joga mesmo.
	inline std::string Lanca(RE::Actor* a_eu, RE::PlayerCharacter* a_j, RE::Actor* a_alvo, RE::TESObjectWEAP* a_w, bool a_lanca)
	{
		const auto p = Projetil(a_w);
		if (!p || !a_eu->parentCell) {
			return "nothing happened.";
		}
		const auto &de = a_eu->data.location, &ate = a_alvo->data.location;
		const float rumo = std::atan2(ate.x - de.x, ate.y - de.y);
		RE::NiPoint3 mao{ de.x + std::sin(rumo) * 45, de.y + std::cos(rumo) * 45, de.z + 105 }, fim{ ate.x, ate.y, ate.z + 25 };
		const float longe = std::hypot(fim.x - mao.x, fim.y - mao.y), raio = p->data.explosionType->data.outerRadius;
		const auto nome = mundo::Nome(a_alvo->GetNPC());
		if (mundo::Distancia(a_j, a_alvo) < raio * 1.1F + 60) {
			return "you held back: the player is too close to " + nome + " and the blast would hurt them.";
		}
		if (longe < raio * 1.1F + 60) {
			return "you held back: " + nome + " is so close that the blast would hurt you too.";
		}
		const float vel = p->data.speed, peso = Peso(p);
		bool alcanca = false;
		for (const bool alto : { false, true }) {
			const auto a = arco::Angulo(longe, fim.z - mao.z, vel, peso, alto);
			if (!a) {
				continue;
			}
			alcanca = true;
			// A mira que o jogo confere: um ponto na altura para onde se aponta. Ele percorre o arco e diz no que bate.
			const RE::NiPoint3 mira{ fim.x, fim.y, mao.z + std::tan(*a) * longe };
			RE::NiPoint3 bate = fim;
			RE::TESObjectREFR* em = nullptr;
			float parte = 1;
			using livre_t = bool(RE::Actor*, RE::BGSProjectile*, float, const RE::NiPoint3*, const RE::NiPoint3*, RE::NiPoint3*, RE::TESObjectREFR**, float*);
			const bool livre = reinterpret_cast<livre_t*>(mundo::Rva(0x10B0DC0))(a_eu, p, vel, &mao, &mira, &bate, &em, &parte);
			if (!livre && em != a_alvo && std::hypot(bate.x - fim.x, bate.y - fim.y, bate.z - fim.z) > 140) {
				continue;
			}
			if (a_lanca) {
				alignas(16) std::byte cru[sizeof(RE::ProjectileLaunchData)]{};
				const auto d = reinterpret_cast<RE::ProjectileLaunchData*>(cru);
				reinterpret_cast<void* (*)(void*)>(mundo::Rva(0x1241C0))(d);
				d->origin = mao;
				d->projectileBase = p;
				d->shooter = a_eu;
				d->shooterCombatController = a_eu->combatController;
				*reinterpret_cast<RE::TESForm**>(cru + 0x30) = a_w;
				*reinterpret_cast<std::uint32_t*>(cru + 0x48) = 2;  // o lugar das granadas
				d->zAngle = rumo;
				d->xAngle = -*a;
				d->parentCell = a_eu->parentCell;
				std::uint32_t saiu = 0;
				reinterpret_cast<std::uint32_t* (*)(std::uint32_t*, const void*)>(mundo::Rva(0xFCA260))(&saiu, d);
				logger::info("granada: longe {:.0f}, angulo {:.2f}, velocidade {:.0f}, peso {:.0f}, raio {:.0f} -> {:08X}", longe, *a, vel, peso, raio, saiu);
				return saiu ? "" : "nothing happened.";
			}
			return {};
		}
		return alcanca ? "you held back: something stands in the way of a throw at " + nome + "." : "you held back: " + nome + " is too far away for a throw.";
	}

	// Vazio = a ordem nao e daqui.
	inline std::string Pede(RE::Actor* a_eu, RE::PlayerCharacter* a_j, const std::string& a_o)
	{
		const auto corte = a_o.find(' ');
		const auto verbo = a_o.substr(0, corte);
		auto resto = corte == a_o.npos ? std::string{} : a_o.substr(corte + 1);
		if (resto.empty() || (verbo != "give" && verbo != "apply" && verbo != "throw" && verbo != "cook")) {
			return {};
		}
		if (!mundo::Viaja(a_eu)) {
			return "nothing: you only take orders while travelling with the player.";
		}
		if (g_t.faz != Faz::Nada && g_t.quem == a_eu->GetFormID()) {
			return "nothing: you were still busy with the last thing.";
		}
		const auto agora = GetTickCount64();
		Tarefa t;
		t.quem = a_eu->GetFormID();
		t.desde = t.hora = agora;
		const auto nada = "nothing: there is no such action."s;
		if (verbo == "cook") {
			const auto f = g_cozinha ? Fogao(a_eu) : nullptr;
			if (!g_cozinha) {
				return nada;
			}
			if (!f) {
				return "nothing: there is no cooking station close by.";
			}
			if (mundo::EmCombate(a_eu) || mundo::EmCombate(a_j)) {
				return "nothing: this is no time to cook.";
			}
			const auto v = Cardapio(a_eu, a_j);
			std::vector<std::string> nomes;
			for (const auto& p : v) {
				nomes.push_back(p.nome);
			}
			const int i = arco::Qual(nomes, resto);
			if (i < 0) {
				return "nothing: you do not have the ingredients for that.";
			}
			t.faz = Faz::Cozinha;
			t.receita = v[static_cast<std::size_t>(i)].r;
			t.item = t.receita->createdItem->GetFormID();
			t.nome = v[static_cast<std::size_t>(i)].nome;
			t.n = std::max<int>(1, t.receita->data.numConstructed);
			t.alvo = RE::ObjectRefHandle(f);
			if (solta) {
				solta();
			}
			mundo::Ordem(a_eu, f, 5);
			g_t = std::move(t);
			return "you went to the cooking station to make " + g_t.nome + ".";
		}
		std::string onde;
		if (verbo == "throw") {
			const auto e = resto.rfind("at ");
			onde = e == resto.npos ? resto : resto.substr(e + 3);
			resto = e == resto.npos ? "" : resto.substr(0, e);
		}
		const auto v = Bolso(a_eu);
		std::vector<std::string> nomes;
		std::vector<const Item*> quais;
		for (const auto& x : v) {
			if ((verbo == "apply" && !x.o->Is(RE::ENUM_FORM_ID::kALCH)) || (verbo == "throw" && !Projetil(x.o))) {
				continue;
			}
			nomes.push_back(x.nome);
			quais.push_back(&x);
		}
		int i = arco::Qual(nomes, resto);
		if (verbo == "throw") {
			if (!g_granada) {
				return nada;
			}
			i = i < 0 && !nomes.empty() ? 0 : i;
			if (i < 0) {
				return "nothing: you carry no grenades.";
			}
			const auto n = static_cast<std::size_t>(std::strtoul(onde.c_str(), nullptr, 10));
			const auto r = n >= 1 && n <= mundo::g_lista.size() ? mundo::g_lista[n - 1].get() : nullptr;
			const auto alvo = r && r->Is(RE::ENUM_FORM_ID::kACHR) ? static_cast<RE::Actor*>(r.get()) : nullptr;
			if (!alvo || alvo->IsDead(false) || !alvo->Get3D()) {
				return "nothing: that is not something to throw a grenade at.";
			}
			if (!mundo::Hostil(alvo, a_j)) {  // nunca um inocente por engano do modelo
				return "you held back: " + mundo::Nome(alvo->GetNPC()) + " is not hostile.";
			}
			const auto w = static_cast<RE::TESObjectWEAP*>(quais[static_cast<std::size_t>(i)]->o);
			if (auto nao = Lanca(a_eu, a_j, alvo, w, false); !nao.empty()) {
				return nao;
			}
			t.faz = Faz::Granada;
			t.alvo = RE::ObjectRefHandle(alvo);
		} else {
			if (verbo == "give" ? !g_entrega : !g_aplica) {
				return nada;
			}
			if (i < 0) {
				return "nothing: you do not carry that.";
			}
			t.faz = verbo == "give" ? Faz::Entrega : Faz::Aplica;
			const auto o = quais[static_cast<std::size_t>(i)]->o;
			if (t.faz == Faz::Aplica && Seringa(o)) {
				const auto av = RE::ActorValue::GetSingleton();
				const auto m = av && av->health ? a_j->GetPermanentActorValue(*av->health) : 0.0F;
				const bool inteiro = std::all_of(std::begin(mundo::MEMBROS), std::end(mundo::MEMBROS), [&](const auto& x) { const auto q = mundo::Valor(a_j, x.first); return !q || *q > 0; });
				if (m > 0 && a_j->GetActorValue(*av->health) >= m * 0.99F && inteiro) {
					return "nothing: the player is not hurt, so you kept it.";
				}
			}
		}
		const auto& x = *quais[static_cast<std::size_t>(i)];
		t.item = x.o->GetFormID();
		t.nome = x.nome;
		t.antes = x.n;
		g_t = std::move(t);
		if (g_t.faz != Faz::Granada && chama) {
			chama(a_eu);
		}
		return g_t.faz == Faz::Granada ? "you are throwing a " + g_t.nome + "." : g_t.faz == Faz::Entrega ? "you are handing the player a " + g_t.nome + "." : "you are using a " + g_t.nome + " on the player.";
	}

	inline void Acaba(const std::string& a_t)
	{
		logger::info("maos: {}", a_t);
		mundo::g_feito = a_t;
		g_t = {};
	}
	// Outro save, ou o companion foi embora.
	inline void Esquece() { g_t = {}; }

	inline void Passo(RE::PlayerCharacter* j)
	{
		if (g_t.faz == Faz::Nada || !j) {
			return;
		}
		const auto agora = GetTickCount64();
		auto& t = g_t;
		const auto a = mundo::Forma<RE::Actor>(t.quem);
		const auto f = RE::TESForm::GetFormByID(t.item);
		if (!a || !f || !a->currentProcess || !a->Get3D() || a->IsDead(true)) {
			return Esquece();
		}
		if (agora < t.hora) {
			return;
		}
		if (t.faz == Faz::Granada) {
			const auto r = t.alvo.get();
			const auto alvo = r ? static_cast<RE::Actor*>(r.get()) : nullptr;
			if (!alvo || alvo->IsDead(false)) {
				return Acaba("nothing: the target was already down.");
			}
			if (t.passo++ == 0) {
				gestos::Peca p;
				p.numero = 0x0CF927;  // CharacterWeaponGrenadeThrow: so as pessoas tem
				p.arquivo = "Fallout4.esm";
				if (mundo::Marca(a, 0x13794) && mundo::NaMao(a)) {
					Corpo::Faz(a, p);
				}
				t.hora = agora + 700;
				return;
			}
			if (mundo::Quantos(a, t.item) < t.antes) {  // o proprio jogo ja jogou uma, no gesto
				return Acaba("you threw a " + t.nome + ".");
			}
			const auto nao = Lanca(a, j, alvo, static_cast<RE::TESObjectWEAP*>(f), true);
			if (nao.empty()) {
				Tira(a, f, 1, nullptr, true);
			}
			return Acaba(nao.empty() ? "you threw a " + t.nome + " at " + mundo::Nome(alvo->GetNPC()) + "." : nao);
		}
		if (t.faz == Faz::Cozinha) {
			const auto r = t.alvo.get();
			if (!r || !r->Get3D() || agora - t.desde > 45000) {
				mundo::Chama(mundo::Seguidores(), "FollowersScript", "FollowerFollow", { mundo::Var(a) });
				return Acaba("nothing: you could not get to the cooking station.");
			}
			if (mundo::EmCombate(a)) {
				mundo::Chama(mundo::Seguidores(), "FollowersScript", "FollowerFollow", { mundo::Var(a) });
				return Acaba("you had to leave the cooking: a fight broke out.");
			}
			if (t.passo == 0) {
				if (mundo::Distancia(a, r.get()) < 190 || static_cast<int>(a->interactingState) != 0) {
					t.passo = 1;
					t.hora = agora + 6000;
				}
				return;
			}
			const auto v = Cardapio(a, j);
			mundo::Chama(mundo::Seguidores(), "FollowersScript", "FollowerFollow", { mundo::Var(a) });
			if (std::none_of(v.begin(), v.end(), [&](const Prato& p) { return p.r == t.receita; })) {
				return Acaba("nothing: some of the ingredients were gone.");
			}
			for (const auto& x : *t.receita->requiredItems) {
				const auto n = static_cast<int>(x.second.i), meus = std::min(n, static_cast<int>(mundo::Quantos(a, x.first->GetFormID())));
				if (meus) {
					Tira(a, x.first, meus, nullptr, true);
				}
				if (n > meus) {
					Tira(j, x.first, n - meus, nullptr, false);
				}
			}
			t.antes = mundo::Quantos(a, t.item);
			mundo::Chama(a, "Actor", "AddItem", { Coisa(f), mundo::Var(t.n), mundo::Var(true) });
			t.antes += static_cast<std::uint32_t>(t.n);
			t.faz = Faz::Entrega;  // quem cozinhou leva o prato
			t.nome += " you cooked";
			t.passo = 0;
			t.desde = agora;
			t.hora = agora + 1500;
			if (chama) {
				chama(a);
			}
			return;
		}
		// Entregar e usar: perto do jogador. Em combate ele nao para de lutar para vir, entao vale de um pouco mais longe.
		if (t.passo == 0) {
			if (!mundo::MesmoLugar(a, j) || mundo::Distancia(a, j) > (mundo::EmCombate(a) ? 420.0F : 215.0F)) {
				if (agora - t.desde > 14000) {
					Acaba("nothing: you could not reach the player.");
				}
				return;
			}
			Gesto(a, t.faz == Faz::Aplica && Seringa(f));
			t.passo = 1;
			t.hora = agora + 1100;
			return;
		}
		if (t.passo == 1) {
			if (mundo::Quantos(a, t.item) < static_cast<std::uint32_t>(t.n)) {
				return Acaba("nothing: you do not have it any more.");
			}
			t.antesJ = mundo::Quantos(j, t.item);
			Tira(a, f, t.n, j, t.faz == Faz::Aplica);
			t.passo = 2;
			t.desde = agora;
			return;
		}
		if (t.passo == 2) {  // so quando chegou mesmo ao inventario do jogador
			if (mundo::Quantos(j, t.item) <= t.antesJ) {
				if (agora - t.desde > 5000) {
					Acaba("nothing happened.");
				}
				return;
			}
			if (t.faz == Faz::Entrega) {
				return Acaba(fmt::format(FMT_STRING("you gave the player {} {}."), t.n, t.nome));
			}
			mundo::Chama(static_cast<RE::Actor*>(j), "Actor", "EquipItem", { Coisa(f), mundo::Var(false), mundo::Var(false) });
			t.passo = 3;
			t.desde = agora;
			return;
		}
		if (mundo::Quantos(j, t.item) <= t.antesJ) {
			return Acaba("you used a " + t.nome + " on the player.");
		}
		if (agora - t.desde > 5000) {
			Acaba("the player could not take the " + t.nome + " now, so you left it with them.");
		}
	}
}
