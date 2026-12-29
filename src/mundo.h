#pragma once
// O que o companion percebe do jogo e o que ele consegue fazer nele. Tudo no fio principal.
// As acoes usam os proprios scripts e funcoes do jogo, com as regras dele: afinidade com os gostos e a espera de cada
// companion, dispensa, distancia, ordens. Enderecos: Fallout 4 1.10.163.
#include "tranca.h"
#include "aponta.h"
#include "rastro.h"
#include <cmath>
#include <cstddef>

namespace mundo
{
	namespace fs = std::filesystem;
	using Handle = RE::ObjectRefHandle;

	// Posicoes conferidas com o codigo refeito do jogo: se a biblioteca mudar, nao compila.
	static_assert(offsetof(RE::PlayerCharacter, objectives) == 0x7D8);
	static_assert(offsetof(RE::TESObjectCELL, references) == 0x70 && offsetof(RE::TESObjectCELL, spinLock) == 0xC0);
	static_assert(offsetof(RE::MiddleHighProcessData, equippedItems) == 0x288 && offsetof(RE::Actor, currentCombatTarget) == 0x380 && offsetof(RE::Actor, currentProcess) == 0x300);

	inline std::uintptr_t Rva(std::uintptr_t a_r) { return REL::Module::get().base() + a_r; }

	// ------------------------------------------------------------ chamar os scripts do jogo
	using Variaveis = std::vector<RE::BSScript::Variable>;

	// O jogo espera um std::function do compilador antigo: ponteiro em +18, chamada na terceira funcao da tabela.
	class Argumentos
	{
	public:
		explicit Argumentos(Variaveis a_v) :
			alvo(std::move(a_v)) { fn = &alvo; }
		Argumentos(const Argumentos&) = delete;
		const RE::BSTThreadScrapFunction<bool(RE::BSScrapArray<RE::BSScript::Variable>&)>& Para() const { return *reinterpret_cast<const RE::BSTThreadScrapFunction<bool(RE::BSScrapArray<RE::BSScript::Variable>&)>*>(this); }

	private:
		struct Alvo
		{
			explicit Alvo(Variaveis a_v) :
				v(std::move(a_v)) {}
			virtual void* Copia(void*) { return nullptr; }
			virtual void* Move(void*) { return nullptr; }
			virtual bool Chama(RE::BSScrapArray<RE::BSScript::Variable>& a_s)
			{
				for (const auto& x : v) {
					a_s.push_back(x);
				}
				return true;
			}
			virtual const void* Tipo() const { return nullptr; }
			virtual void Apaga(bool) {}
			virtual const void* Pega() const { return nullptr; }
			Variaveis v;
		};
		std::byte vazio[0x18]{};
		void* fn{ nullptr };  // 18
		Alvo alvo;
	};

	// Sem aviso de volta: um ponteiro vazio no formato que o jogo espera.
	inline const RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor>& SemVolta()
	{
		static void* const nada = nullptr;
		return reinterpret_cast<const RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor>&>(nada);
	}

	template <class T>
	RE::BSScript::Variable Var(T a_v)
	{
		RE::BSScript::Variable v;
		RE::BSScript::PackVariable(v, a_v);
		return v;
	}

	inline RE::BSScript::IVirtualMachine* Maquina()
	{
		const auto g = RE::GameVM::GetSingleton();
		return g ? g->GetVM().get() : nullptr;
	}

	inline bool ChamaEstatica(const char* a_script, const char* a_f, Variaveis a_v)
	{
		const auto vm = Maquina();
		const Argumentos a(std::move(a_v));
		return vm && vm->DispatchStaticCall(a_script, a_f, a.Para(), SemVolta());
	}

	// Funcao de um script ja preso a um personagem ou a uma missao.
	template <class T>
	bool Chama(T* a_quem, const char* a_script, const char* a_f, Variaveis a_v)
	{
		const auto vm = Maquina();
		if (!vm || !a_quem) {
			return false;
		}
		const auto& p = vm->GetObjectHandlePolicy();
		const auto h = p.GetHandleForObject(RE::BSScript::GetVMTypeID<T>(), a_quem);
		RE::BSTSmartPointer<RE::BSScript::Object> o;
		if (h == p.EmptyHandle()) {
			return false;
		}
		if (!vm->FindBoundObject(h, a_script, false, o, false) || !o) {
			// So as funcoes do proprio jogo podem ser presas agora; um script de mod tem de ja estar la.
			if (std::string_view(a_script) != "Actor" || !vm->CreateObject(a_script, o) || !o) {
				return false;
			}
			vm->GetObjectBindPolicy().BindObject(o, h);
		}
		const Argumentos a(std::move(a_v));
		return vm->DispatchMethodCall(o, a_f, a.Para(), SemVolta());
	}

	// ------------------------------------------------------------ leituras
	template <class T>
	T* Forma(std::uint32_t a_id)
	{
		const auto f = RE::TESForm::GetFormByID(a_id);
		return f ? f->As<T>() : nullptr;
	}

	inline std::optional<float> Valor(const RE::Actor* a_a, std::uint32_t a_av)
	{
		const auto v = Forma<RE::ActorValueInfo>(a_av);
		return v ? std::optional(a_a->GetActorValue(*v)) : std::nullopt;
	}
	inline bool NaFaccao(const RE::Actor* a_a, std::uint32_t a_f)
	{
		const auto f = Forma<RE::TESFaction>(a_f);
		return f && a_a->IsInFaction(f);
	}
	// 0x2D0 bit 26: companheiro de viagem (a mesma conferencia da condicao GetPlayerTeammate)
	inline bool Viaja(const RE::Actor* a_a) { return (*reinterpret_cast<const std::uint32_t*>(reinterpret_cast<const std::byte*>(a_a) + 0x2D0) >> 26) & 1; }
	inline bool Hostil(RE::Actor* a_a, RE::PlayerCharacter* a_j) { return a_a->GetHostileToActor(a_j); }
	inline bool EmCombate(const RE::Actor* a_a) { return a_a->IsInCombat(); }
	inline bool DeAlguem(RE::TESObjectREFR* a_r) { return reinterpret_cast<bool (*)(RE::TESObjectREFR*)>(Rva(0x410140))(a_r); }  // IsCrimeToActivate
	inline float Distancia(const RE::TESObjectREFR* a_a, const RE::TESObjectREFR* a_b)
	{
		const auto &p = a_a->data.location, &o = a_b->data.location;
		return std::hypot(p.x - o.x, p.y - o.y, p.z - o.z);
	}
	// Ao ar livre as celulas sao pedacos do mesmo mapa; dentro, cada uma e um lugar.
	inline bool MesmoLugar(const RE::TESObjectREFR* a_a, const RE::TESObjectREFR* a_b)
	{
		const auto a = a_a->parentCell, b = a_b->parentCell;
		return a == b || (a && b && !a->IsInterior() && !b->IsInterior());
	}
	inline bool Marca(const RE::TESObjectREFR* a_r, std::uint32_t a_k)
	{
		const auto k = Forma<RE::BGSKeyword>(a_k);
		return k && a_r->HasKeywordHelper(k, nullptr);
	}
	inline bool Lendario(const RE::TESObjectREFR* a_r) { return Marca(a_r, 0x1CF26C); }  // EncTypeLegendary
	constexpr std::pair<std::uint32_t, const char*> MEMBROS[]{ { 0x36C, "head" }, { 0x36D, "torso" }, { 0x36E, "left arm" }, { 0x36F, "right arm" }, { 0x370, "left leg" }, { 0x371, "right leg" } };
	inline const char* Membro(std::uint32_t a_av)
	{
		for (const auto& [av, nome] : MEMBROS) {
			if (av == a_av) {
				return nome;
			}
		}
		return nullptr;
	}
	// Intimidation, Animal Friend e Wasteland Whisperer deixam marcas em quem cedeu, e as tiram quando acaba.
	inline std::atomic<bool> g_rendidos{ true }, g_lendario{ false }, g_tampinhas{ false }, g_colonia{ false }, g_contas{ false }, g_nivel{ false };
	inline const char* Rendido(const RE::Actor* a_a)
	{
		const auto tem = [&](std::uint32_t a_av) { const auto v = Valor(a_a, a_av); return v && *v >= 1; };
		return !g_rendidos ? nullptr : tem(0xF362A) ? "gave in to the player and now does as the player says" : tem(0x1C5050) ? "turned on its own side by the player" : tem(0xE7726) ? "gave in to the player, standing down" : nullptr;
	}
	// Nome sem quebras nem sinais que confundiriam a lista ou as etiquetas.
	inline std::string Nome(const RE::TESForm* a_f)
	{
		std::string s(a_f ? RE::TESFullName::GetFullName(*a_f) : ""sv);
		std::erase_if(s, [](unsigned char c) { return c < 0x20 || c == '<' || c == '>' || c == '[' || c == ']' || c == '|'; });
		return s.substr(0, 60);
	}

	inline std::string Raca(const RE::Actor* a_a)
	{
		auto s = Nome(a_a->race);
		std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(c < 0x80 ? std::tolower(c) : c); });
		return s;
	}

	inline std::string Arma(const RE::Actor* a_a)
	{
		const auto m = a_a->currentProcess ? a_a->currentProcess->middleHigh : nullptr;
		if (!m) {
			return {};
		}
		RE::BSAutoLock l(m->equippedItemsLock);
		for (const auto& e : m->equippedItems) {
			if (e.item.object && e.equipIndex.index != 2 && e.item.object->Is(RE::ENUM_FORM_ID::kWEAP)) {  // 2 = a granada, que nao esta na mao
				return Nome(e.item.object);
			}
		}
		return {};
	}

	// Sacando ou ja sacada; guardar e guardada contam como fora da mao.
	inline bool NaMao(const RE::Actor* a_a)
	{
		return a_a->weaponState >= RE::WEAPON_STATE::kWantToDraw && a_a->weaponState <= RE::WEAPON_STATE::kDrawn;
	}

	// As roupas e armaduras no corpo, sem repetir.
	inline std::string Veste(const RE::TESObjectREFR* a_r, int a_max = 8)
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
						if (const auto t = Nome(e.object); !t.empty() && s.find(t) == s.npos) {
							s += (n++ ? ", " : "") + t;
						}
						break;
					}
				}
			}
		}
		return s;
	}

	// As pecas de um robo, como a bancada as deixou. Vazio para quem nao e robo.
	inline std::string Pecas(const RE::Actor* a_a)
	{
		const auto x = a_a->extraList ? a_a->extraList->GetByType<RE::BGSObjectInstanceExtra>() : nullptr;
		std::string s;
		int n = 0;
		if (x && x->values) {
			for (const auto& o : x->GetIndexData()) {
				const auto m = RE::TESForm::GetFormByID(o.objectID);
				const auto t = m && !o.disabled && m->Is(RE::ENUM_FORM_ID::kOMOD) ? Nome(m) : ""s;
				if (n < 12 && !t.empty() && !t.starts_with("No ") && !t.starts_with("Empty") && s.find(t) == s.npos) {
					s += (n++ ? ", " : "") + t;
				}
			}
		}
		return s;
	}

	// Radiacao, armadura de energia e, no Survival, o sono. Fome e sede ficam de fora: decisao do dono.
	inline std::atomic<bool> g_estados{ true };

	// "a, b and c"
	inline std::string Junta(const std::vector<std::string>& a_v)
	{
		std::string s;
		for (std::size_t i = 0; i < a_v.size(); ++i) {
			s += (i == 0 ? "" : i + 1 == a_v.size() ? " and " : ", ") + a_v[i];
		}
		return s;
	}

	// So o que se ve de fora. Vicios, parasitas e insonia ficam de fora: ninguem enxerga isso nos outros.
	inline std::string Visivel(const RE::PlayerCharacter* a_j)
	{
		std::string s;
		std::vector<std::string> quebrados, feridos;
		for (const auto& [av, nome] : MEMBROS) {
			const auto f = Forma<RE::ActorValueInfo>(av);
			const auto cheio = f ? a_j->GetPermanentActorValue(*f) : 0.0F;
			if (cheio > 0) {
				const auto v = a_j->GetActorValue(*f) / cheio;
				(v <= 0.001F ? quebrados : feridos).push_back(nome);
				if (v > 0.4F) {
					feridos.pop_back();
				}
			}
		}
		s += quebrados.empty() ? "" : " Crippled on the player: " + Junta(quebrados) + ".";
		s += feridos.empty() ? "" : " Badly hurt on the player: " + Junta(feridos) + ".";

		// ActiveEffect: 48 = de que item ou magia veio, 84 = sinais (bit 15 parado, bit 18 ja tirado).
		const auto alcool = Forma<RE::BGSKeyword>(0x10C416), droga = Forma<RE::BGSKeyword>(0xF4AE7);
		constexpr std::pair<std::uint32_t, const char*> doencas[]{ { 0x890, "feverish, with a wound that has gone bad" }, { 0x88F, "weak and pale" }, { 0x88C, "slow and listless" }, { 0x88D, "out of breath too soon" } };
		std::vector<std::string> bebidas, drogas, doente;
		const auto poe = [](std::vector<std::string>& a_v, std::string a_t) {
			if (!a_t.empty() && a_v.size() < 3 && std::find(a_v.begin(), a_v.end(), a_t) == a_v.end()) {
				a_v.push_back(std::move(a_t));
			}
		};
		const auto lista = const_cast<RE::PlayerCharacter*>(a_j)->GetActiveEffectList();
		static const RE::BSTArray<const std::byte*> nenhum;
		for (const auto p : lista ? *reinterpret_cast<const RE::BSTArray<const std::byte*>*>(&lista->data) : nenhum) {
			const auto item = p ? *reinterpret_cast<RE::TESForm* const*>(p + 0x48) : nullptr;
			if (!item || (*reinterpret_cast<const std::uint32_t*>(p + 0x84) & 0x48000)) {
				continue;
			}
			const auto a = item->As<RE::AlchemyItem>();
			if (!a) {
				continue;
			}
			for (const auto& [id, t] : doencas) {
				if (a->GetFormID() == id) {
					poe(doente, t);
				}
			}
			// A chance de viciar separa bebida e droga de comida, Stimpak e RadAway.
			if (a->data.addictionChance > 0) {
				if (alcool && a->HasKeyword(alcool, nullptr)) {
					poe(bebidas, Nome(a));
				} else if (droga && a->HasKeyword(droga, nullptr)) {
					poe(drogas, Nome(a));
				}
			}
		}
		s += bebidas.empty() ? "" : " The player has been drinking: " + Junta(bebidas) + ".";
		s += drogas.empty() ? "" : " The player is under the effect of " + Junta(drogas) + ".";
		s += doente.empty() ? "" : " The player looks ill: " + Junta(doente) + ".";
		return s;
	}

	inline std::string Corpo(const RE::PlayerCharacter* a_j)
	{
		std::string s;
		if (const auto r = Valor(a_j, 0x2E1); r && *r >= 50) {
			s += fmt::format(FMT_STRING(" The player's radiation: {}%."), static_cast<int>(*r / 10.0F));
		}
		if (RE::PowerArmor::ActorInPowerArmor(*a_j)) {
			s += " The player is inside power armor.";
		}
		if (const auto g = Forma<RE::TESGlobal>(0x854); g && g->value > 0) {  // HC_Rule_SustenanceEffects
			constexpr const char* sono[]{ "", "", "tired", "overtired", "weary", "exhausted", "about to collapse from lack of sleep" };
			std::string q;
			const auto junta = [&](std::uint32_t a_av, const auto& a_t) {
				const auto v = Valor(a_j, a_av);
				const int k = v ? static_cast<int>(*v + 0.5F) : 0;
				if (k > 0 && k < static_cast<int>(std::size(a_t)) && *a_t[k]) {
					q += (q.empty() ? "" : ", ") + std::string(a_t[k]);
				}
			};
			junta(0x828, sono);
			s += q.empty() ? "" : " The player is " + q + ".";
		}
		return g_estados ? s + Visivel(a_j) : s;
	}

	inline std::uint32_t Quantos(const RE::TESObjectREFR* a_r, std::uint32_t a_item)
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

	inline const char* Tempo()
	{
		const auto ceu = *reinterpret_cast<std::byte**>(Rva(0x59DB980));
		const auto t = ceu ? *reinterpret_cast<std::byte**>(ceu + 0x48) : nullptr;
		const auto k = t ? std::to_integer<int>(t[0xA77]) : 0;
		return k & 1 ? "clear" : k & 2 ? "cloudy" : k & 4 ? "raining" : k & 8 ? "snowing" : "";
	}

	inline std::string Afinidade(const RE::Actor* a_a)
	{
		if (!NaFaccao(a_a, 0xA1B85)) {  // HasBeenCompanionFaction
			return {};
		}
		const auto v = Valor(a_a, 0xA1B80);  // CA_Affinity: -1000 a 1000
		if (!v) {
			return {};
		}
		const char* s = *v >= 1000 ? "you idolize them" : *v >= 750 ? "you trust them deeply" : *v >= 500 ? "you admire them" : *v >= 250 ? "you like them" :
		                *v > -250  ? "neutral" : *v > -500 ? "you are annoyed with them" : *v > -1000 ? "you disdain them" : "you hate them";
		const auto r = Valor(a_a, 0x148DF6);
		return fmt::format(FMT_STRING(" How you feel about the player: {}{}."), s, r && *r > 0 ? ", and you are a couple" : "");
	}

	inline std::atomic<bool> g_diario{ true };  // manda tambem a descricao da missao, como no Pip-Boy

	inline std::string TextoDaMissao(std::string a_t)
	{
		a_t = a_t.substr(0, a_t.find('\0'));
		if (a_t.starts_with("<ID=")) {
			const auto f = a_t.find('>');
			a_t = f == a_t.npos ? "" : a_t.substr(f + 1);
		}
		for (auto& c : a_t) {
			c = static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
		}
		return a_t.find_first_of("<>[]") == a_t.npos ? a_t : "";  // um nome que o jogo nao preencheu sairia pela metade
	}
	// O que o Pip-Boy mostra ao abrir a missao, com os nomes no lugar (0x5DD770).
	inline std::string Diario(RE::TESQuest* a_q)
	{
		RE::BSStringT<char> t;
		reinterpret_cast<void (*)(RE::TESQuest*, RE::BSStringT<char>*)>(Rva(0x5DD770))(a_q, &t);
		return t.data() ? TextoDaMissao(t.data()) : "";
	}

	// Esta entre as missoes que o jogador tem na tela ou ja teve: as internas do jogo ficam de fora.
	inline bool NoDiario(const RE::PlayerCharacter* a_j, const RE::TESQuest* a_q)
	{
		return std::any_of(a_j->objectives.begin(), a_j->objectives.end(), [&](const auto& o) { return o.objective && *reinterpret_cast<const RE::TESQuest* const*>(reinterpret_cast<const std::byte*>(o.objective) + 8) == a_q; });
	}

	// So para quem ligar os irreais: numeros que so a tela do jogador mostra.
	inline std::string Irreais(const RE::PlayerCharacter* a_j)
	{
		std::string s;
		if (g_nivel) {
			s += fmt::format(FMT_STRING(" The player is level {}."), reinterpret_cast<std::uint16_t (*)(const RE::Actor*)>(Rva(0xD79E90))(a_j));
		}
		if (g_tampinhas) {
			s += fmt::format(FMT_STRING(" The player carries {} caps."), Quantos(a_j, 0xF));
		}
		if (g_colonia) {
			int estado = 0;
			const auto w = reinterpret_cast<RE::TESObjectREFR* (*)(int&)>(Rva(0x1EE670))(estado);  // a bancada da colonia onde o jogador esta
			const auto n = [&](std::uint32_t a_av) { const auto v = Forma<RE::ActorValueInfo>(a_av); return v ? static_cast<int>(w->GetActorValue(*v) + 0.5F) : 0; };
			if (const int gente = w ? n(0x12723E) : 0; gente > 0) {
				s += fmt::format(FMT_STRING(" This settlement has {} people, happiness {} of 100, food {}, water {} and defense {}."), gente, n(0x129157), n(0x127243), n(0x127246), n(0x127245));
			}
		}
		if (g_contas) {
			constexpr std::pair<const char*, const char*> todas[]{ { "Days Passed", "days" }, { "Quests Completed", "quests finished" }, { "Locations Discovered", "places discovered" }, { "People Killed", "people killed" }, { "Creatures Killed", "creatures killed" }, { "Locks Picked", "locks picked" } };
			std::string c;
			for (const auto& [id, t] : todas) {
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

	inline std::string Missoes(const RE::PlayerCharacter* a_j)
	{
		struct Objetivo
		{
			RE::BGSLocalizedString texto;  // 00
			RE::TESQuest* missao;          // 08
		};
		std::string s;
		std::vector<const RE::TESQuest*> vistas;
		int n = 0;
		for (const auto& o : a_j->objectives) {
			if (o.enstanceState.underlying() != 1 || !o.objective || n == 3) {  // 1 = na tela e por fazer
				continue;
			}
			const auto q = reinterpret_cast<const Objetivo*>(o.objective);
			auto t = std::string(static_cast<std::string_view>(q->texto));
			if (t.find("<Alias") != t.npos && q->missao) {  // o nome de quem ou do lugar, posto pelo proprio jogo (0x575430)
				RE::BSStringT<char> b;
				reinterpret_cast<void (*)(RE::BSStringT<char>*, const char*, std::uint32_t)>(Rva(0x44040))(&b, t.c_str(), 0);
				reinterpret_cast<void (*)(RE::BSStringT<char>*, RE::TESQuest*, std::uint32_t)>(Rva(0x575430))(&b, q->missao, q->missao->currentInstanceID);
				t = b.data() ? b.data() : "";
			}
			t = TextoDaMissao(t);
			if (!t.empty() && t.size() < 160) {
				s += (n++ ? "; " : " The player's current goals: ") + (q->missao && !Nome(q->missao).empty() ? Nome(q->missao) + ": " : ""s) + t;
				if (g_diario && q->missao && std::find(vistas.begin(), vistas.end(), q->missao) == vistas.end()) {
					vistas.push_back(q->missao);
					if (const auto d = Diario(q->missao); !d.empty()) {
						s += " (the player's own journal: \"" + d + "\")";
					}
				}
			}
		}
		return n ? s + "." : s;
	}

	// ------------------------------------------------------------ o que ele ve
	// O jogo guarda, para cada par de personagens, se um tem o outro a vista (o mesmo dado de GetLineOfSight, DAA460). A conta e feita por ele,
	// em segundo plano: aqui so se pede que fique em dia e se le a ultima resposta. Sem resposta recente = nao ve.
	inline bool Ve(RE::Actor* a_eu, RE::Actor* a_alvo)
	{
		const auto p = *reinterpret_cast<std::byte**>(reinterpret_cast<std::byte*>(a_eu) + 0x300);
		if (!p || p[0xDF] != std::byte{ 0 }) {
			return false;
		}
		const auto k = reinterpret_cast<std::byte* (*)(void*, RE::Actor*, RE::Actor*)>(Rva(0xE46390))(p, a_eu, a_alvo);
		if (!k) {
			return false;
		}
		reinterpret_cast<void* (*)(void*, int)>(Rva(0xF5D620))(k, 3);
		const auto r = *reinterpret_cast<const std::byte* const*>(k + 0x28);
		const auto agora = *reinterpret_cast<const float*>(Rva(0x5AC7A08));
		return r && agora - *reinterpret_cast<const float*>(r + 0x48) < 8.0F && (*reinterpret_cast<const std::uint32_t*>(r + 0x50) >> 2 & 1);
	}
	inline std::atomic<bool> g_posicoes{ true };
	inline std::string Posicao(const RE::TESObjectREFR* a_r, const RE::TESObjectREFR* a_j)
	{
		const auto &p = a_r->data.location, &o = a_j->data.location;
		return Rastro::Par({ p.x, p.y, p.z }, { o.x, o.y, o.z });
	}

	// ------------------------------------------------------------ o que ha por perto, numerado
	inline std::vector<Handle> g_lista;  // a mesma numeracao que o modelo viu; refeita a cada fala do jogador
	inline std::string g_feito;          // como terminou a ultima ordem; vai na proxima situacao

	struct Perto
	{
		float longe;
		RE::NiPointer<RE::TESObjectREFR> r;
		std::string texto;
	};

	// Quem cabe numa armadura de energia: gente, e nao robo, bicho ou supermutante.
	inline std::atomic<bool> g_veste{ true }, g_destino{ true }, g_alcanca{ true };
	inline bool CabeNaArmadura(const RE::Actor* a_a) { return a_a && g_veste && Marca(a_a, 0x13794) && !Marca(a_a, 0x6D7B6) && !Marca(a_a, 0x2CB73); }
	constexpr std::uint32_t ARMADURA_VAZIA = 0x3430B;  // FurnitureTypePowerArmor

	// ------------------------------------------------------------ para onde o jogador olha
	inline std::atomic<bool> g_olhar{ true };
	inline Handle g_antes;                  // o que ele olhava ao abrir a conversa...
	inline std::uint64_t g_antesHora = 0;   // ...e quando

	// O que esta marcado para ativar, inclusive o alvo escolhido por mods de selecao (eles gravam no mesmo lugar).
	inline RE::NiPointer<RE::TESObjectREFR> Marcado()
	{
		const auto v = *reinterpret_cast<void**>(Rva(0x58E2B30));
		RE::ObjectRefHandle h;
		if (v) {
			reinterpret_cast<void* (*)(void*, RE::ObjectRefHandle*)>(Rva(0x9DDDF0))(v, &h);
		}
		return h.get();
	}

	struct Olhar
	{
		aponta::Raio raio;
		RE::NiPointer<RE::TESObjectREFR> em;  // onde a vista bateu, se for algo do jogo e nao parede ou chao
	};
	// Um raio pelo centro da tela, com as mesmas camadas da mira do jogo (UpdatePickRef, 9DE450). So no fio principal.
	inline std::optional<Olhar> OndeOlha(RE::PlayerCharacter* a_j)
	{
		const auto tela = *reinterpret_cast<const RE::NiAVObject* const*>(Rva(0x6723238));
		const auto mundo = a_j && a_j->parentCell ? reinterpret_cast<void* (*)(void*)>(Rva(0x3B49A0))(a_j->parentCell) : nullptr;
		if (!tela || !mundo) {
			return std::nullopt;
		}
		const auto& c = tela->world.translate;
		const auto& p = a_j->data.location;
		const auto& f = tela->world.rotate.entry[0].v;
		Olhar o;
		o.raio.rumo = { f.x, f.y, f.z };
		if (std::abs(aponta::Mede(o.raio.rumo) - 1) > 0.05F) {
			return std::nullopt;
		}
		// Em terceira pessoa a vista comeca na altura do jogador: o que esta entre ele e a camera nao interessa.
		const float adianta = std::clamp(aponta::Vezes({ p.x - c.x, p.y - c.y, p.z + 100 - c.z }, o.raio.rumo), 0.0F, 1000.0F);
		o.raio.de = { c.x + f.x * adianta, c.y + f.y * adianta, c.z + f.z * adianta };
		o.raio.ate = 10000;  // uns 140 metros
		const auto fim = o.raio.Ponto();
		const RE::NiPoint3 de{ o.raio.de.x, o.raio.de.y, o.raio.de.z }, ate{ fim.x, fim.y, fim.z };
		std::uint32_t grupo = 6;
		if (reinterpret_cast<void* (*)(RE::Actor*)>(Rva(0xD73A00))(a_j)) {  // tem corpo na fisica: o raio passa por ele
			std::uint32_t filtro = 0;
			reinterpret_cast<std::uint32_t* (*)(const RE::Actor*, std::uint32_t*)>(Rva(0xD961B0))(a_j, &filtro);
			grupo = filtro >> 16;
		}
		alignas(16) std::byte q[0xE0]{};  // bhkPickData
		reinterpret_cast<void* (*)(void*)>(Rva(0x1F760))(q);
		reinterpret_cast<void (*)(void*, const RE::NiPoint3&, const RE::NiPoint3&)>(Rva(0x266C0))(q, de, ate);
		*reinterpret_cast<std::uint32_t*>(q + 0x0C) = grupo << 16;
		*reinterpret_cast<std::uint64_t*>(q + 0xC8) = 0x37C0EEF7EULL;
		q[0xDD] = std::byte{ 0 };  // nao pode desistir por falta de tempo no quadro
		if (reinterpret_cast<bool (*)(void*, void*)>(Rva(0x1D70640))(mundo, q)) {
			o.raio.bateu = true;
			o.raio.ate *= std::clamp(*reinterpret_cast<const float*>(q + 0x80), 0.0F, 1.0F);
			if (const auto n = reinterpret_cast<void* (*)(const void*, const void*)>(Rva(0x1D72D40))(q, q + 0x60)) {
				o.em.reset(reinterpret_cast<RE::TESObjectREFR* (*)(void*)>(Rva(0x408580))(n));
			}
		}
		reinterpret_cast<void (*)(void*)>(Rva(0x203F0))(q);
		return o;
	}

	// So o que se ve nela: a roupa, e a arma quando esta na mao. Nunca o que carrega.
	inline std::string EmUso(const RE::Actor* a_a, bool a_morto)
	{
		const std::string roupa = Veste(a_a, 5), arma = !a_morto && NaMao(a_a) ? Arma(a_a) : ""s;
		return (roupa.empty() ? "" : ", wearing " + roupa) + (arma.empty() ? "" : ", in hand: " + arma);
	}

	// A fechadura do jogo: nivel, chave (+8) e se esta fechada (+10). Numa porta para outro lugar, a do outro lado.
	inline const std::byte* Fechadura(RE::TESObjectREFR* a_r)
	{
		using T = RE::ENUM_FORM_ID;
		const auto b = a_r->data.objectReference;
		if (!a_r->extraList || !b || !(b->Is(T::kCONT) || b->Is(T::kDOOR) || b->Is(T::kTERM))) {
			return nullptr;
		}
		const auto f = reinterpret_cast<const std::byte* (*)(RE::TESObjectREFR*)>(Rva(0x47FEE0))(a_r);
		return f && (std::to_integer<int>(f[0x10]) & 1) ? f : nullptr;
	}
	// -1 = aberta; o resto como em tranca::Estado.
	inline int Tranca(RE::TESObjectREFR* a_r)
	{
		const auto f = Fechadura(a_r);
		return !f ? -1 : a_r->data.objectReference->Is(RE::ENUM_FORM_ID::kTERM) ? reinterpret_cast<int (*)(void*, RE::TESObjectREFR*)>(Rva(0x3080B0))(a_r->data.objectReference, a_r) :
		                                                                           reinterpret_cast<int (*)(const std::byte*, RE::TESObjectREFR*)>(Rva(0xB7D40))(f, a_r);
	}

	// O que o proprio jogo deixa este companion fazer: a palavra-chave da Cait e a do Nick, ou a peca de um robo do Automatron.
	inline std::uint32_t g_roboFechadura = 0, g_roboTerminal = 0;  // os valores do DLC, ja com a ordem dos mods
	inline bool JogoDeixa(const RE::Actor* a_a, bool a_terminal)
	{
		const auto v = a_terminal ? g_roboTerminal : g_roboFechadura;
		return Marca(a_a, a_terminal ? 0x1760E4 : 0xF4B91) || (v && Valor(a_a, v).value_or(0.0F) == 1.0F);
	}

	// Uma pessoa ou coisa como ela entra na lista. Vazio = nao entra; a_escondido = e um inimigo que ele nao ve dali.
	inline std::optional<Perto> Descreve(RE::Actor* a_eu, RE::PlayerCharacter* a_j, RE::TESObjectREFR* a_r, bool* a_escondido = nullptr)
	{
		using T = RE::ENUM_FORM_ID;
		if (!a_r || a_r == a_eu || a_r == a_j || (a_r->formFlags & 0x820) || !a_r->data.objectReference || !a_r->Get3D()) {
			return std::nullopt;
		}
		const float d = Distancia(a_eu, a_r);
		if (const auto a = a_r->As<RE::Actor>()) {
			const auto n = Nome(a->GetNPC());
			if (n.empty()) {
				return std::nullopt;
			}
			const bool morto = a->IsDead(false);
			const bool inimigo = !morto && Hostil(a, a_j);
			const auto cedeu = morto ? nullptr : Rendido(a);
			if (inimigo && !Ve(a_eu, a)) {
				if (a_escondido) {
					*a_escondido = true;
				}
				return std::nullopt;
			}
			// A raca so quando o nome ja nao diz. Um sintetico disfarcado tem raca humana no jogo, entao o segredo fica guardado.
			auto raca = Raca(a);
			std::string baixo = n;
			std::transform(baixo.begin(), baixo.end(), baixo.begin(), [](unsigned char c) { return static_cast<char>(c < 0x80 ? std::tolower(c) : c); });
			raca = raca.empty() || baixo.find(raca) != baixo.npos ? "" : raca + ", ";
			return Perto{ d, RE::NiPointer<RE::TESObjectREFR>(a_r), n + " (" + raca + (!morto && g_lendario && Lendario(a) ? "legendary, " : "") + (morto ? "dead" : cedeu ? cedeu : inimigo ? "hostile" : Viaja(a) ? "travels with you" : "peaceful") + EmUso(a, morto) };
		}
		const char* tipo = "";
		switch (a_r->data.objectReference->GetFormType()) {
		case T::kCONT: tipo = "container"; break;
		case T::kDOOR: tipo = "door"; break;
		case T::kTERM: tipo = "terminal"; break;
		case T::kACTI: case T::kTACT: tipo = "device"; break;
		case T::kFLOR: case T::kTREE: tipo = "plant"; break;
		case T::kWEAP: tipo = "weapon"; break;
		case T::kARMO: tipo = "clothing"; break;
		case T::kALCH: tipo = "aid"; break;
		case T::kAMMO: tipo = "ammo"; break;
		case T::kBOOK: case T::kNOTE: tipo = "reading"; break;
		case T::kKEYM: case T::kMISC: tipo = "item"; break;
		case T::kFURN:
			if (Marca(a_r, 0x102152)) {
				tipo = "cooking station";
				break;
			}
			tipo = Marca(a_r, ARMADURA_VAZIA) ? CabeNaArmadura(a_eu) ? "empty power armor" : "empty power armor, not made for you" : "furniture";
			break;
		default: return std::nullopt;
		}
		const auto n = Nome(a_r->data.objectReference);
		return n.empty() ? std::nullopt : std::optional(Perto{ d, RE::NiPointer<RE::TESObjectREFR>(a_r), n + " (" + tipo + tranca::Estado(Tranca(a_r)) });
	}

	inline aponta::Coisa Meio(const RE::TESObjectREFR* a_r)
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

	// O que ele olha neste momento: o que o jogo marcou, senao onde a vista bate, senao o que passa mais perto do centro da tela.
	inline RE::NiPointer<RE::TESObjectREFR> Olhado(RE::Actor* a_eu, RE::PlayerCharacter* a_j, const Olhar& a_o, const std::vector<Perto>& a_v, bool& a_escondido)
	{
		for (const auto& r : { Marcado(), a_o.em }) {
			if (r && (r.get() == a_eu || Descreve(a_eu, a_j, r.get(), &a_escondido))) {
				return r;
			}
			if (a_escondido) {
				return nullptr;
			}
		}
		std::vector<aponta::Coisa> c;
		for (const auto& p : a_v) {
			c.push_back(Meio(p.r.get()));
		}
		c.push_back(Meio(a_eu));
		const auto i = static_cast<std::size_t>(aponta::Qual(a_o.raio, c));
		return i < a_v.size() ? a_v[i].r : i == a_v.size() ? RE::NiPointer<RE::TESObjectREFR>(a_eu) : nullptr;
	}

	inline void PertoDele(RE::Actor* a_eu, RE::PlayerCharacter* a_j, std::vector<Perto>& a_gente, std::vector<Perto>& a_coisas)
	{
		if (const auto processos = *reinterpret_cast<std::byte**>(Rva(0x58CEE98))) {
			for (const auto& h : *reinterpret_cast<RE::BSTArray<RE::ActorHandle>*>(processos + 0x40)) {
				const auto a = h.get();
				if (a && Distancia(a_eu, a.get()) < 4200) {
					if (auto p = Descreve(a_eu, a_j, a.get())) {
						a_gente.push_back(std::move(*p));
					}
				}
			}
		}
		if (const auto c = a_eu->GetParentCell()) {
			RE::BSAutoLock l(c->spinLock);
			for (const auto& r : c->references) {
				if (r && !r->As<RE::Actor>() && Distancia(a_eu, r.get()) <= 1400) {
					if (auto p = Descreve(a_eu, a_j, r.get())) {
						a_coisas.push_back(std::move(*p));
					}
				}
			}
		}
		for (const auto v : { &a_gente, &a_coisas }) {
			std::sort(v->begin(), v->end(), [](const auto& a, const auto& b) { return a.longe < b.longe; });
		}
	}

	// Ao abrir a conversa: com a voz e sem pausa, ele pode virar a cabeca antes de terminar a frase.
	inline void GuardaOlhar(RE::Actor* a_eu, RE::PlayerCharacter* a_j)
	{
		g_antes = {};
		if (!g_olhar || !a_eu || !a_j) {
			return;
		}
		if (const auto o = OndeOlha(a_j)) {
			std::vector<Perto> v, coisas;
			PertoDele(a_eu, a_j, v, coisas);
			v.insert(v.end(), coisas.begin(), coisas.end());
			bool escondido = false;
			if (const auto r = Olhado(a_eu, a_j, *o, v, escondido); r && r.get() != a_eu) {
				g_antes = Handle(r.get());
				g_antesHora = GetTickCount64();
			}
		}
	}

	// a_olhar: a fala e do jogador, entao "aquele" precisa de um alvo.
	inline std::string Lista(RE::Actor* a_eu, RE::PlayerCharacter* a_j, bool a_olhar = false)
	{
		std::vector<Perto> gente, coisas;
		PertoDele(a_eu, a_j, gente, coisas);
		g_lista.clear();
		std::vector<Perto> foram;
		std::string s;
		const auto poe = [&](const Perto& a_p) {
			g_lista.emplace_back(a_p.r.get());
			foram.push_back(a_p);
			s += fmt::format(FMT_STRING("{}{} {}, {} m{}{})"), s.empty() ? "" : ", ", g_lista.size(), a_p.texto, static_cast<int>(a_p.longe / 70.0F + 0.5F), g_posicoes ? "," : "", g_posicoes ? Posicao(a_p.r.get(), a_j) : "");
		};
		constexpr std::size_t CABE = 2600;  // com muita gente vestida a lista cresceria demais; os mais longe ficam de fora
		for (std::size_t i = 0; i < std::min<std::size_t>(gente.size(), 10) && s.size() < CABE; ++i) {
			poe(gente[i]);
		}
		for (std::size_t i = 0; i < std::min<std::size_t>(coisas.size(), 16) && s.size() < CABE; ++i) {
			poe(coisas[i]);
		}
		// O que ele olha entra na lista mesmo longe do companion ou depois do corte.
		const auto numero = [&](RE::TESObjectREFR* a_r) {
			for (std::size_t i = 0; a_r && i < foram.size(); ++i) {
				if (foram[i].r.get() == a_r) {
					return static_cast<int>(i + 1);
				}
			}
			const auto p = Descreve(a_eu, a_j, a_r);
			if (!p) {
				return 0;
			}
			poe(*p);
			return static_cast<int>(foram.size());
		};
		std::string olha;
		if (const auto o = a_olhar && g_olhar ? OndeOlha(a_j) : std::nullopt) {
			auto todos = gente;
			todos.insert(todos.end(), coisas.begin(), coisas.end());
			aponta::Dito d;
			const auto r = Olhado(a_eu, a_j, *o, todos, d.escondido);
			d.nele = r.get() == a_eu;
			d.n = d.nele ? 0 : numero(r.get());
			if (const auto a = GetTickCount64() - g_antesHora < 60000 ? g_antes.get() : nullptr) {
				d.antes = numero(a.get());
			}
			d.perto = d.n || o->raio.bateu;
			d.rumo = Rastro::Rumo(o->raio.rumo.x, o->raio.rumo.y) + (o->raio.rumo.z > 0.35F ? ", upwards"s : o->raio.rumo.z < -0.35F ? ", downwards"s : ""s);
			const auto ponto = d.n ? Meio(r.get()).meio : o->raio.Ponto();
			d.em = d.n ? Nome(r->As<RE::Actor>() ? static_cast<const RE::TESForm*>(r->As<RE::Actor>()->GetNPC()) : r->data.objectReference) : o->em && !d.escondido && !o->em->As<RE::Actor>() ? Nome(o->em->data.objectReference) : ""s;
			if (g_posicoes) {
				const auto& p = a_j->data.location;
				d.ponto = Rastro::Par({ ponto.x, ponto.y, ponto.z }, { p.x, p.y, p.z });
			}
			std::vector<aponta::Coisa> c;
			for (const auto& p : foram) {
				c.push_back(Meio(p.r.get()));
			}
			for (const auto& [i, m] : aponta::Vizinhas(ponto, c, d.n - 1, 2, 350)) {
				d.vizinhas.emplace_back(i + 1, m / 70.0F);
			}
			olha = aponta::Texto(d);
			logger::info("olhar do jogador: numero {}, {} m, {} vizinhas{}{}", d.n, static_cast<int>(o->raio.ate / 70.0F), d.vizinhas.size(), d.nele ? ", no companion" : "", d.escondido ? ", em quem ele nao ve" : "");
		}
		if (s.empty()) {
			return olha + " Nothing of note nearby.";
		}
		if (!g_posicoes) {
			return olha + " Nearby: " + s + ".";
		}
		const auto g = a_j->data.angle.z;
		return olha + " Nearby, each with its distance from you and its position, as (east, north, up) in meters from the player, who is facing "s + Rastro::Rumo(std::sin(g), std::cos(g)) + "; you are at" + Posicao(a_eu, a_j) + ": " + s + ".";
	}

	inline bool Fala(const std::string& a_t, std::initializer_list<const char*> a_p)
	{
		std::string t = a_t;
		std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return static_cast<char>(c < 0x80 ? std::tolower(c) : c); });
		return std::any_of(a_p.begin(), a_p.end(), [&](const char* p) { return t.find(p) != t.npos; });
	}

	// O que muda pouco. Roupa e bolso so entram quando mudaram ou quando o assunto pede: o resto do tempo distraem o modelo.
	inline std::string Fixo(RE::Actor* a_eu, RE::PlayerCharacter* a_j, const std::string& a_dito, std::uint32_t a_carga)
	{
		static std::map<std::uint32_t, std::string> antes;  // por companion
		static std::uint32_t carga = 0;
		if (carga != a_carga) {
			carga = a_carga;
			antes.clear();
		}
		std::string s = Afinidade(a_eu);
		if (Viaja(a_eu)) {
			const auto f = Valor(a_eu, 0x344);  // FollowerState: 1 segue, 2 espera
			s += f && *f == 2 ? " You are travelling with the player, but waiting here as told." : " You are travelling with the player and following them.";
		} else {
			s += " You are not travelling with the player at the moment.";
		}
		if (const auto a = Pecas(a_eu); !a.empty()) {
			s += fmt::format(FMT_STRING(" Your robot body has: {}."), a);
		} else if (const auto r = Raca(a_eu); !r.empty()) {
			s += fmt::format(FMT_STRING(" Your body: {}."), r);
		}
		if (const auto a = Arma(a_eu); !a.empty()) {
			s += fmt::format(FMT_STRING(" Your weapon: {}."), a);
		}
		if (NaMao(a_j)) {  // guardada nao se ve
			const auto a = Arma(a_j);
			s += a.empty() ? " The player has bare fists raised."s : fmt::format(FMT_STRING(" The player has a weapon in hand: {}."), a);
		}
		std::string roupa;
		if (const auto a = Veste(a_j); !a.empty()) {
			roupa += fmt::format(FMT_STRING(" The player wears: {}."), a);
		}
		if (const auto a = Veste(a_eu); !a.empty()) {
			roupa += fmt::format(FMT_STRING(" You wear: {}."), a);
		}
		auto& r = antes[a_eu->GetFormID()];
		if (r != roupa || Fala(a_dito, { "wear", "cloth", "outfit", "dress", "armor", "armour", "suit", "hat", "look", "naked", "roupa", "vest" })) {
			s += roupa;
			r = roupa;
		}
		if (RE::PowerArmor::ActorInPowerArmor(*a_eu)) {
			s += " You are inside power armor.";
		}
		return s;
	}

	// Os quatro estados que o jogo mostra ao agachar, pelas mesmas contas de PlayerCharacter::ShowStealthMeter.
	enum class Alerta
	{
		Hidden,
		Detected,
		Caution,
		Danger
	};
	inline Alerta Nivel(RE::PlayerCharacter* a_j)
	{
		if (EmCombate(a_j)) {
			const auto c = *reinterpret_cast<void**>(Rva(0x59D9DC8));  // CombatManager: quanto os inimigos ja perderam o rasto
			return c && reinterpret_cast<float (*)(void*, RE::Actor*)>(Rva(0x1084F90))(c, a_j) >= 1.0F ? Alerta::Caution : Alerta::Danger;
		}
		const auto p = *reinterpret_cast<void**>(Rva(0x58CEE98));
		std::uint32_t vendo = 0;
		return p && reinterpret_cast<int (*)(void*, RE::Actor*, std::uint32_t&)>(Rva(0xF0F190))(p, a_j, vendo) > 0 ? Alerta::Detected : Alerta::Hidden;
	}
	// Inimigos vivos por perto e a que distancia (do jogador) esta o mais proximo. O mesmo alcance da lista de quem esta perto.
	inline std::pair<int, float> Inimigos(RE::Actor* a_eu, RE::PlayerCharacter* a_j)
	{
		int n = 0;
		float perto = 1.0e9F;
		if (const auto p = *reinterpret_cast<std::byte**>(Rva(0x58CEE98))) {
			for (const auto& h : *reinterpret_cast<RE::BSTArray<RE::ActorHandle>*>(p + 0x40)) {
				const auto a = h.get();
				if (a && a.get() != a_eu && a.get() != a_j && !(a->formFlags & 0x820) && a->Get3D() && !a->IsDead(false) && Distancia(a_eu, a.get()) < 4200 && Hostil(a.get(), a_j) && Ve(a_eu, a.get()) && !Rendido(a.get())) {
					++n;
					perto = std::min(perto, Distancia(a.get(), a_j));
				}
			}
		}
		return { n, perto };
	}
	inline bool Agachado(RE::PlayerCharacter* a_j) { return reinterpret_cast<bool (*)(RE::Actor*)>(Rva(0x243E0))(a_j); }

	// ------------------------------------------------------------ presentes
	// O jogo ja tem isso em companionactorscript: HasItemForPlayer (16FBC6) vai a 1 entre 12 e 24 horas de jogo depois da ultima
	// entrega, e GivePlayerItem da o item, zera a marca e recomeca a contagem. Nos so escolhemos a hora.
	inline std::atomic<bool> g_da{ true };
	inline std::map<std::uint32_t, std::uint32_t> g_presentes;  // referencia do companion -> lista (LVLI) do que ele da

	inline void NomesDaLista(const RE::TESForm* a_f, std::vector<std::string>& a_v, int a_fundo = 0)
	{
		const auto l = a_f && a_fundo < 3 ? a_f->As<RE::TESLevItem>() : nullptr;
		for (int i = 0; l && l->leveledLists && i < static_cast<std::uint8_t>(l->baseListCount) && a_v.size() < 5; ++i) {
			const auto f = l->leveledLists[i].form;
			if (f && f->Is(RE::ENUM_FORM_ID::kLVLI)) {
				NomesDaLista(f, a_v, a_fundo + 1);
			} else if (const auto n = Nome(f); !n.empty() && std::find(a_v.begin(), a_v.end(), n) == a_v.end()) {
				a_v.push_back(n);
			}
		}
	}
	inline std::string OQueDa(const RE::Actor* a_eu)
	{
		const auto i = g_presentes.find(a_eu->GetFormID());
		if (!g_da || i == g_presentes.end()) {
			return {};
		}
		std::vector<std::string> v;
		NomesDaLista(RE::TESForm::GetFormByID(i->second), v);
		std::string s;
		for (std::size_t k = 0; k < v.size(); ++k) {
			s += (k ? k + 1 == v.size() ? " or " : ", " : "") + v[k];
		}
		return s;
	}
	inline bool TemPresente(const RE::Actor* a_eu)
	{
		const auto v = Valor(a_eu, 0x16FBC6);
		return v && *v >= 1;
	}
	inline std::function<std::string(RE::Actor*, RE::PlayerCharacter*)> g_maos;  // o que ele leva e pode cozinhar (maos.h)
	inline std::string Presente(const RE::Actor* a_eu)
	{
		if (!g_da || !Viaja(a_eu)) {
			return {};
		}
		const auto o = OQueDa(a_eu);
		return o.empty() ? "" : TemPresente(a_eu) ? " Ready to hand over as a gift: " + o + ", with <do:give> alone." : " Your next gift for the player (" + o + ") is not ready yet.";
	}

	// O que muda sempre.
	inline std::string Estado(RE::Actor* a_eu, RE::PlayerCharacter* a_j, bool a_olhar)
	{
		std::string s;
		if (const auto t = Tempo(); *t && a_j->GetParentCell() && !a_j->GetParentCell()->IsInterior()) {
			s += fmt::format(FMT_STRING(" Weather: {}."), t);
		}
		s += Corpo(a_j);
		s += fmt::format(FMT_STRING(" The player is {} m from you."), std::max(1, static_cast<int>(Distancia(a_eu, a_j) / 70.0F + 0.5F)));
		const bool agachado = Agachado(a_j);
		s += agachado ? " The player is sneaking." : "";
		switch (Nivel(a_j)) {
		case Alerta::Danger: s += " Alert level: DANGER. Enemies have found the player and are attacking."; break;
		case Alerta::Caution: s += " Alert level: CAUTION. Enemies have lost sight of the player and are searching."; break;
		default: {
			// Escondido com inimigos por perto e furtividade; sem nenhum, e so estar agachado.
			const auto [n, longe] = Inimigos(a_eu, a_j);
			const auto quantos = n == 1 ? "One enemy is"s : fmt::format(FMT_STRING("{} enemies are"), n);
			const auto metros = std::max(1, static_cast<int>(longe / 70.0F + 0.5F));
			if (!n && agachado && Nivel(a_j) == Alerta::Detected) {
				s += " Alert level: DETECTED. Someone has noticed the player, but you see no enemy.";
			} else if (!n) {
				s += agachado ? " Alert level: none. You see no enemies, so nobody to hide from." : " Alert level: none. You see no enemies.";
			} else if (Nivel(a_j) == Alerta::Hidden) {
				s += fmt::format(FMT_STRING(" Alert level: HIDDEN, STEALTH. {} close, the nearest {} m from the player, and they do not know you are here. A loud word could give you both away."), quantos, metros);
			} else {
				s += fmt::format(FMT_STRING(" Alert level: DETECTED. {} close, the nearest {} m from the player. Someone has noticed the player, but nobody is attacking yet."), quantos, metros);
			}
		}
		}
		if (EmCombate(a_eu)) {
			const auto alvo = a_eu->currentCombatTarget.get();
			s += alvo && !Nome(alvo->GetNPC()).empty() ? fmt::format(FMT_STRING(" You are fighting {}."), Nome(alvo->GetNPC())) : " You are in a fight.";
		}
		const auto tem = Presente(a_eu) + (g_maos ? g_maos(a_eu, a_j) : ""s);
		s += Irreais(a_j) + tem + (Viaja(a_eu) ? fmt::format(FMT_STRING(" You have nothing {}to give the player, whatever they ask for."), tem.empty() ? "" : "else ") : ""s) + Missoes(a_j) + Lista(a_eu, a_j, a_olhar);
		if (!g_feito.empty()) {
			s += " What came of your last action: " + std::exchange(g_feito, {});
		}
		return s;
	}

	// A cena para um animal: so o que ele ve, ouve e fareja. Sem nomes de lugares, missoes, dinheiro ou horas.
	inline std::string DeBicho(RE::Actor* a_eu, RE::PlayerCharacter* a_j, bool a_olhar)
	{
		const auto metros = [](float a_d) { return std::max(1, static_cast<int>(a_d / 70.0F + 0.5F)); };
		const auto ferido = [](RE::Actor* a_a) {
			const auto av = RE::ActorValue::GetSingleton();
			const auto m = av && av->health ? a_a->GetPermanentActorValue(*av->health) : 0.0F;
			return m > 0 && a_a->GetActorValue(*av->health) < m * 0.6F;
		};
		std::string s = fmt::format(FMT_STRING("The player is {} m from you{}."), metros(Distancia(a_eu, a_j)), Agachado(a_j) ? ", crouching low" : "");
		s += ferido(a_j) ? " You smell the player's blood: they are hurt." : "";
		s += NaMao(a_j) ? " The player holds a weapon." : "";
		s += ferido(a_eu) ? " You are hurt." : "";
		if (Viaja(a_eu)) {
			const auto f = Valor(a_eu, 0x344);
			s += f && *f == 2 ? " You were told to wait here." : " You are going along with the player.";
		} else {
			s += " You are not going along with the player now.";
		}
		const auto cel = a_j->GetParentCell();
		const bool fora = cel && !cel->IsInterior();
		const auto k = RE::Calendar::GetSingleton();
		const auto h = k && k->gameHour ? k->gameHour->value : 12.0F;
		s += !fora ? " You are indoors." : h < 5.5F || h > 20.0F ? " You are outside, at night." : " You are outside, in daylight.";
		if (const auto t = fora ? Tempo() : ""; *t) {
			s += fmt::format(FMT_STRING(" Weather: {}."), t);
		}
		if (EmCombate(a_eu)) {
			const auto alvo = a_eu->currentCombatTarget.get();
			s += alvo && !Nome(alvo->GetNPC()).empty() ? fmt::format(FMT_STRING(" You are fighting {}."), Nome(alvo->GetNPC())) : " You are in a fight.";
		} else if (const auto [n, longe] = Inimigos(a_eu, a_j); n) {
			s += fmt::format(FMT_STRING(" You smell danger: {} close, the nearest {} m from the player."), n == 1 ? "one enemy is"s : fmt::format(FMT_STRING("{} enemies are"), n), metros(longe));
			s += Nivel(a_j) == Alerta::Hidden ? " They have not noticed you. Any noise would give you away." : "";
		}
		s += Lista(a_eu, a_j, a_olhar);
		if (!g_feito.empty()) {
			s += " What came of your last action: " + std::exchange(g_feito, {});
		}
		return s;
	}

	// ------------------------------------------------------------ acoes
	inline RE::TESQuest* Seguidores() { return Forma<RE::TESQuest>(0x289E4); }

	// InitiateFavorPackage: a mesma ordem do modo de comando do jogo (4 atacar, 5 usar, 6 pegar).
	inline void Ordem(RE::Actor* a_eu, RE::TESObjectREFR* a_alvo, int a_tipo)
	{
		reinterpret_cast<void (*)(RE::Actor*, RE::TESObjectREFR*, int)>(Rva(0xD81F50))(a_eu, a_alvo, a_tipo);
	}

	// O jogo so abre fechadura e invade terminal por uma cena propria. Quem o jogo ja deixa recebe o mesmo aviso que o modo de comando manda,
	// e os scripts do jogo (ou de outro mod) cuidam do resto. Quem so sabe pelo companion.ini ganha a mesma cena, comecada aqui como o script faz.
	inline void Arromba(RE::Actor* a_eu, RE::TESObjectREFR* a_alvo, bool a_terminal)
	{
		if (JogoDeixa(a_eu, a_terminal)) {
			const RE::NiPointer<RE::TESObjectREFR> eu(a_eu), alvo(a_alvo);
			reinterpret_cast<void (*)(const RE::NiPointer<RE::TESObjectREFR>&, const RE::NiPointer<RE::TESObjectREFR>&, std::uint32_t)>(Rva(0x435400))(eu, alvo, 5);
			return;
		}
		const auto q = Seguidores();
		const auto cena = RE::TESForm::GetFormByID(a_terminal ? 0x1760E5 : 0xF4B92);
		if (!q || !cena) {
			return;
		}
		Chama(a_eu, "Actor", "EvaluatePackage", { Var(true) });
		Chama(cena, "Scene", "Stop", {});
		const auto poe = reinterpret_cast<void (*)(RE::TESQuest*, std::uint32_t, RE::TESObjectREFR*)>(Rva(0x5DB0B0));
		poe(q, 10, a_eu);    // CommandActor
		poe(q, 11, a_alvo);  // CommandTarget
		Chama(cena, "Scene", "Start", {});
	}

	inline bool DeDogmeat(const RE::Actor* a_a) { return a_a->race && a_a->race->GetFormID() == 0x1D698; }

	// Devolve o que aconteceu, para o modelo saber. a_o vem do modelo: so o que esta aqui existe.
	inline std::string Faz(RE::Actor* a_eu, RE::PlayerCharacter* a_j, const std::string& a_o, const tranca::Sabe& a_sabe = {})
	{
		const auto corte = a_o.find(' ');
		auto verbo = a_o.substr(0, corte);
		const auto resto = corte == a_o.npos ? ""s : a_o.substr(corte + 1);
		const auto q = Seguidores();
		if (verbo == "join") {
			if (Viaja(a_eu)) {
				return "you were already travelling together.";
			}
			if (!NaFaccao(a_eu, 0xA1B85) || NaFaccao(a_eu, 0x75D56)) {  // so quem a historia ja liberou
				return "you could not join: the time for that has not come yet.";
			}
			if (DeDogmeat(a_eu)) {
				return Chama(q, "FollowersScript", "SetDogmeatCompanion", { Var(a_eu) }) ? "you joined the player." : "nothing happened.";
			}
			return Chama(q, "FollowersScript", "SetCompanion", { Var(a_eu), Var(true), Var(true), Var(false) }) ? "you joined the player." : "nothing happened.";
		}
		if (!Viaja(a_eu)) {
			return "nothing: you only take orders while travelling with the player.";
		}
		if (verbo == "leave" && resto == "settlement" && g_destino) {
			// A mesma lista do jogo ao dispensar alguem; sem colonia que o aceite, o proprio script o manda para casa.
			return Chama(q, "FollowersScript", "DismissCompanion", { Var(a_eu), Var(true), Var(false) }) ? "you stopped travelling with the player, who is choosing where you will live." : "nothing happened.";
		}
		if (verbo == "leave" && DeDogmeat(a_eu)) {  // ele tem um lugar so dele na lista do jogo
			return Chama(q, "FollowersScript", "DismissDogmeatCompanion", { Var(false), Var(false) }) ? "you stopped going along with the player and headed home." : "nothing happened.";
		}
		if (verbo == "leave") {
			return Chama(q, "FollowersScript", "DismissCompanion", { Var(a_eu), Var(false), Var(false) }) ? "you stopped travelling with the player and headed home." : "nothing happened.";
		}
		if (verbo == "trade") {
			return Chama(a_eu, "Actor", "OpenInventory", { Var(false) }) ? "you showed the player what you carry." : "nothing happened.";
		}
		if (verbo == "give") {
			const auto o = OQueDa(a_eu);
			if (o.empty()) {
				return "nothing: you have no gifts to give.";
			}
			if (!TemPresente(a_eu)) {
				return "nothing: the next gift is not ready yet.";
			}
			return Chama(a_eu, "companionactorscript", "GivePlayerItem", {}) ? "you gave the player your gift (" + o + ")." : "nothing happened.";
		}
		if (a_o == "get out") {
			if (!RE::PowerArmor::ActorInPowerArmor(*a_eu)) {
				return "nothing: you are not in power armor.";
			}
			return Chama(a_eu, "Actor", "SwitchToPowerArmor", { RE::BSScript::Variable{} }) ? "you are climbing out of the power armor." : "nothing happened.";
		}
		if (a_o == "catch up" && g_alcanca) {
			if (Distancia(a_eu, a_j) < 500 && MesmoLugar(a_eu, a_j)) {
				return "nothing: you are already beside the player.";
			}
			if (EmCombate(a_eu)) {
				return "nothing: you cannot slip away from a fight.";
			}
			// Um passo atras do jogador, onde ele nao esta olhando, e dai para o chao firme mais perto.
			const auto g = a_j->data.angle.z;
			const auto alvo = static_cast<RE::TESObjectREFR*>(a_j);
			const bool foi = Chama(a_eu, "Actor", "MoveTo", { Var(alvo), Var(std::sin(g) * -120.0F), Var(std::cos(g) * -120.0F), Var(0.0F), Var(false) });
			return foi && Chama(a_eu, "Actor", "MoveToNearestNavmeshLocation", {}) ? "you found another way round and are beside the player again." : "nothing happened.";
		}
		if (a_o == "stop fighting") {
			return Chama(a_eu, "Actor", "StopCombat", {}) ? "you stopped fighting." : "nothing happened.";
		}
		const auto simples = [&](const char* a_f, const char* a_r) { return Chama(q, "FollowersScript", a_f, { Var(a_eu) }) ? a_r : "nothing happened."; };
		if (a_o == "follow") {
			return simples("FollowerFollow", "you are following the player.");
		}
		if (a_o == "wait") {
			return simples("FollowerWait", "you are waiting where you were told.");
		}
		if (a_o == "stay close") {
			return simples("FollowerSetDistanceNear", "you keep close to the player.");
		}
		if (a_o == "stay near") {
			return simples("FollowerSetDistanceMedium", "you keep a normal distance.");
		}
		if (a_o == "stay far") {
			return simples("FollowerSetDistanceFar", "you keep well behind the player.");
		}
		const bool destranca = verbo == "unlock" || verbo == "hack";
		if (destranca || verbo == "search" || verbo == "use") {
			verbo = "open";
		}
		if (verbo != "attack" && verbo != "take" && verbo != "open" && verbo != "wear") {
			return "nothing: there is no such action.";
		}
		std::size_t n = 0;
		for (const char c : resto) {
			n = c >= '0' && c <= '9' && n < 1000 ? n * 10 + static_cast<std::size_t>(c - '0') : 0xFFFF;
		}
		const auto alvo = n >= 1 && n <= g_lista.size() ? g_lista[n - 1].get() : nullptr;
		if (!alvo || (alvo->formFlags & 0x820) || !alvo->Get3D() || !a_eu->currentProcess) {
			return "nothing: it was not there any more.";
		}
		const auto nome = Nome(alvo->data.objectReference);
		const auto gente = alvo->Is(RE::ENUM_FORM_ID::kACHR) ? static_cast<RE::Actor*>(alvo.get()) : nullptr;
		if (verbo == "attack") {
			if (!gente || gente->IsDead(false)) {
				return "nothing: that is not something to fight.";
			}
			if (!Hostil(gente, a_j)) {  // nunca um inocente por engano do modelo
				return "you held back: " + nome + " is not hostile.";
			}
			Ordem(a_eu, alvo.get(), 4);
			return "you went after " + nome + ".";
		}
		if (Marca(alvo.get(), ARMADURA_VAZIA)) {
			if (!CabeNaArmadura(a_eu)) {
				return "nothing: power armor is not made for you.";
			}
			if (DeAlguem(alvo.get())) {
				return "you did not touch the power armor: it belongs to someone.";
			}
			Ordem(a_eu, alvo.get(), 5);
			return "you went to climb into the power armor.";
		}
		if (verbo == "wear") {
			return "nothing: " + nome + " is not power armor.";
		}
		const auto forma = alvo->data.objectReference->GetFormType();
		if (forma == RE::ENUM_FORM_ID::kFURN) {
			return "nothing: " + nome + " is for the player to use.";
		}
		if (gente && !gente->IsDead(false)) {
			return "nothing: " + nome + " is alive and would object.";
		}
		if (DeAlguem(alvo.get())) {
			return "you did not touch " + nome + ": it belongs to someone.";
		}
		if (const auto f = gente ? nullptr : Fechadura(alvo.get())) {
			const bool terminal = forma == RE::ENUM_FORM_ID::kTERM;
			const auto chave = *reinterpret_cast<RE::TESForm* const*>(f + 8);
			if (!terminal && chave && Quantos(a_eu, chave->GetFormID())) {
				Ordem(a_eu, alvo.get(), 5);
				return "you went to open " + nome + " with the key you carry.";
			}
			if (const auto nao = tranca::Recusa(a_sabe, Tranca(alvo.get()), terminal, nome); !nao.empty()) {
				return nao;
			}
			if (!terminal && !Quantos(a_eu, 0xA) && !(g_roboFechadura && Valor(a_eu, g_roboFechadura).value_or(0.0F) == 1.0F)) {
				return "nothing: " + nome + " is locked and you have no bobby pins.";
			}
			Arromba(a_eu, alvo.get(), terminal);
			return terminal ? "you went to hack " + nome + "." : "you went to pick the lock of " + nome + ".";
		}
		if (destranca) {
			return "nothing: " + nome + " is not locked.";
		}
		// Recipiente e corpo: o jogo manda buscar o que ha dentro. O resto e usar (5).
		const bool usa = forma == RE::ENUM_FORM_ID::kFLOR || forma == RE::ENUM_FORM_ID::kTREE || (verbo == "open" && !gente && forma != RE::ENUM_FORM_ID::kCONT);
		Ordem(a_eu, alvo.get(), usa ? 5 : 6);
		return "you went to " + verbo + " " + nome + ".";
	}

	// O jogo decide quanto vale: gosto de cada companion, com o tempo de espera dele.
	inline bool Sente(const std::string& a_t)
	{
		constexpr std::pair<std::string_view, const char*> todos[]{ { "nice", "PlayerSaidNice" }, { "mean", "PlayerSaidMean" }, { "generous", "PlayerSaidGenerous" },
			{ "selfish", "PlayerSaidSelfish" }, { "peaceful", "PlayerSaidPeaceful" }, { "violent", "PlayerSaidViolent" } };
		for (const auto& [t, f] : todos) {
			if (t == a_t) {
				return ChamaEstatica("FollowersScript", f, { RE::BSScript::Variable{} });
			}
		}
		return false;
	}
}
