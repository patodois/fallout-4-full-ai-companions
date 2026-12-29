#pragma once
// O que o jogo avisa quando acontece. Cada aviso chega em qualquer hora e em qualquer fio: aqui so se anota quem e o que, e o fio principal
// decide depois quais companions perceberam e como cada um diria aquilo. Enderecos: Fallout 4 1.10.163.
#include "fatos.h"
#include "mundo.h"
#include "util.h"
#include <array>
#include <cstring>

namespace acontece
{
	using fatos::Grupo;
	inline std::array<std::atomic<bool>, fatos::GRUPOS> g_ve{};
	inline std::atomic<bool> g_vale{ false };             // dentro de uma partida, e nao no meio de um carregamento
	inline std::atomic<std::uint64_t> g_desde{ 0 };       // antes disto o jogo so esta arrumando a casa: veste todos, refaz contas

	enum class Tipo
	{
		Morte,
		Caiu,
		Membro,
		Armadilha,
		Curou,
		Bolso,
		Vestiu,
		Dormiu,
		Esperou,
		Missao,
		Conta,
		Lei,
		Achou,
		Laco,
		Nivel,
		Armadura,
		Chegou
	};
	struct Cru
	{
		Tipo tipo;
		RE::ObjectRefHandle a{}, b{};
		std::uint32_t forma{ 0 };
		int n{ 0 };
		bool sim{ false };
		const char* frase{ nullptr };
		std::uint64_t quando{ GetTickCount64() };
	};
	inline std::mutex g_trava;
	inline std::vector<Cru> g_crus;

	inline bool Quer(Grupo a_g) { return g_ve[a_g].load(std::memory_order_relaxed); }
	inline bool Agora(Grupo a_g) { return g_vale && Quer(a_g) && GetTickCount64() > g_desde; }
	inline void Guarda(Cru a_c)
	{
		std::scoped_lock l(g_trava);
		if (g_crus.size() < 200) {
			g_crus.push_back(a_c);
		}
	}
	template <class T>
	T Le(const std::byte* a_e, std::size_t a_o) { T v; std::memcpy(&v, a_e + a_o, sizeof(T)); return v; }
	inline RE::ObjectRefHandle Alca(RE::TESObjectREFR* a_r) { return a_r ? RE::ObjectRefHandle(a_r) : RE::ObjectRefHandle{}; }
	inline RE::ObjectRefHandle Alca(const std::byte* a_e, std::size_t a_o) { return Alca(Le<RE::TESObjectREFR*>(a_e, a_o)); }
	inline float Dias()
	{
		const auto k = RE::Calendar::GetSingleton();
		return k && k->gameDaysPassed ? k->gameDaysPassed->value : 0;
	}

	// ------------------------------------------------------------ os avisos
	// So passa adiante o que envolve o jogador, um companheiro de viagem ou alguem por perto: o resto do mapa nao interessa.
	inline void Morte(const std::byte* a_e)
	{
		// O jogo avisa duas vezes: ao receber o golpe final e quando o corpo assenta. A primeira ja basta.
		if (Agora(Grupo::Luta) && !Le<bool>(a_e, 0x10)) {
			Guarda({ .tipo = Tipo::Morte, .a = Alca(a_e, 0), .b = Alca(a_e, 8) });
		}
	}
	inline void Caiu(const std::byte* a_e)
	{
		if (Agora(Grupo::Luta)) {
			Guarda({ .tipo = Tipo::Caiu, .a = Alca(a_e, 0) });
		}
	}
	inline void Membro(const std::byte* a_e)
	{
		const auto av = Le<RE::TESForm*>(a_e, 8);
		if (av && Agora(Grupo::Luta)) {
			Guarda({ .tipo = Tipo::Membro, .a = Alca(a_e, 0), .forma = av->GetFormID() });
		}
	}
	inline void Armadilha(const std::byte* a_e)
	{
		if (Agora(Grupo::Luta)) {
			Guarda({ .tipo = Tipo::Armadilha, .a = Alca(a_e, 0), .b = Alca(a_e, 8) });
		}
	}
	inline void Curou(const std::byte* a_e)
	{
		if (Agora(Grupo::Dia)) {
			Guarda({ .tipo = Tipo::Curou, .a = Alca(a_e, 0) });
		}
	}
	inline void Bolso(const std::byte* a_e)
	{
		if (Agora(Grupo::Crime)) {
			Guarda({ .tipo = Tipo::Bolso, .a = Alca(a_e, 0) });
		}
	}
	inline void Vestiu(const std::byte* a_e)
	{
		const auto r = Le<RE::TESObjectREFR*>(a_e, 0);
		const auto f = Le<std::uint32_t>(a_e, 8);
		if (!r || !Agora(Grupo::Dia)) {
			return;
		}
		// Quem nao e o jogador troca de roupa sozinho o tempo todo, longe da vista: so conta quando foi o jogador que mandou, na troca de itens.
		const auto ui = RE::UI::GetSingleton();
		if (r != RE::PlayerCharacter::GetSingleton() && !(ui && ui->GetMenuOpen("ContainerMenu"))) {
			return;
		}
		Guarda({ .tipo = Tipo::Vestiu, .a = Alca(r), .forma = f, .sim = Le<bool>(a_e, 0x12) });
	}
	inline std::atomic<float> g_deitou{ 0 }, g_sentou{ 0 };
	inline void Deitou(const std::byte*) { g_deitou = Dias(); }
	inline void Sentou(const std::byte*) { g_sentou = Dias(); }
	inline int Horas(float a_de) { return a_de > 0 ? static_cast<int>((Dias() - a_de) * 24.0F + 0.5F) : 0; }
	inline void Levantou(const std::byte* a_e)
	{
		if (Agora(Grupo::Dia)) {
			Guarda({ .tipo = Tipo::Dormiu, .n = Horas(g_deitou), .sim = Le<bool>(a_e, 0) });
		}
	}
	inline void Esperou(const std::byte*)
	{
		if (Agora(Grupo::Dia)) {
			Guarda({ .tipo = Tipo::Esperou, .n = Horas(g_sentou) });
		}
	}
	inline void Missao(const std::byte* a_e)
	{
		if (Agora(Grupo::Dia)) {
			Guarda({ .tipo = Tipo::Missao, .forma = Le<std::uint32_t>(a_e, 8) });
		}
	}
	inline void Conta(const std::byte* a_e)
	{
		if (!g_vale) {
			return;
		}
		const auto nome = reinterpret_cast<const RE::BSFixedString*>(a_e)->c_str();
		if (const auto c = fatos::Qual(nome); c && Agora(c->grupo)) {
			Guarda({ .tipo = Tipo::Conta, .frase = c->frase });
		}
	}

	// O proprio aviso do jogo de que alguem mudou de lugar: quem, de onde, para onde.
	inline void Chegou(const std::byte* a_e)
	{
		const auto novo = Le<RE::BGSLocation*>(a_e, 0x10);
		for (auto l = Le<RE::BGSLocation*>(a_e, 8); l; l = l->parentLoc) {
			if (l == novo) {
				return;  // so saiu de uma parte dele, como de uma casa para a cidade
			}
		}
		if (novo && Le<void*>(a_e, 0) == RE::PlayerCharacter::GetSingleton() && Agora(Grupo::Chegada)) {
			Guarda({ .tipo = Tipo::Chegou, .forma = novo->GetFormID() });
		}
	}

	// O jogo guarda a lista de quem escuta em ponteiros: estes vivem ate o fim do processo.
	template <void (*F)(const std::byte*)>
	struct Escuta
	{
		virtual ~Escuta() = default;
		virtual std::int32_t Chega(const std::byte* a_e, void*)
		{
			F(a_e);
			return 0;
		}
	};
	// a_r: a funcao do proprio jogo que poe alguem na lista daquele aviso.
	template <void (*F)(const std::byte*)>
	void Assina(std::uintptr_t a_r)
	{
		static Escuta<F> e;
		reinterpret_cast<void (*)(void*)>(mundo::Rva(a_r))(&e);
	}

	// ------------------------------------------------------------ crime e historia
	// Tudo o que o jogo conta a si mesmo para poder comecar uma missao passa por uma chamada so, no fio principal.
	struct DaHistoria
	{
		std::uint32_t id, indice;
		std::uint64_t membro[6];
	};
	static_assert(sizeof(DaHistoria) == 0x38 && sizeof(RE::ObjectRefHandle) == 4);
	using Conta_t = void(void*, const DaHistoria*);
	inline Conta_t* g_historia = nullptr;
	inline void Historia(void* a_t, const DaHistoria* a_e)
	{
		g_historia(a_t, a_e);
		if (!a_e || !g_vale) {
			return;
		}
		const auto e = [&](std::uintptr_t a_r) { return a_e->indice == *reinterpret_cast<const std::uint32_t*>(mundo::Rva(a_r)); };
		const auto r = [&](std::size_t a_i) {
			RE::ObjectRefHandle h;
			std::memcpy(static_cast<void*>(&h), &a_e->membro[a_i], 4);
			return h;
		};
		if (e(0x374AB18)) {  // CHRR: quem, quem, antes, depois
			if (Agora(Grupo::Relacao)) {
				Guarda({ .tipo = Tipo::Laco, .a = r(0), .b = r(1), .n = static_cast<std::int32_t>(a_e->membro[3]) });
			}
			return;
		}
		if (!Agora(Grupo::Crime)) {
			return;
		}
		// a = de quem se fala. sim: so vale quando e o jogador. n = 1: a frase precisa do nome.
		if (e(0x374AB3C)) {  // TRES: dono, invasor, lugar
			Guarda({ .tipo = Tipo::Lei, .a = r(1), .sim = true, .frase = "the player was somewhere they had no right to be" });
		} else if (e(0x374AB44)) {  // ARRT: guarda, preso
			Guarda({ .tipo = Tipo::Lei, .a = r(1), .sim = true, .frase = "the player was arrested" });
		} else if (e(0x374AB30)) {  // JAIL
			Guarda({ .tipo = Tipo::Lei, .frase = "the player was put in a cell" });
		} else if (e(0x374AB38)) {  // ESJA
			Guarda({ .tipo = Tipo::Lei, .frase = "the player broke out of a cell" });
		} else if (e(0x374AB2C)) {  // PFIN: quem paga, guarda
			Guarda({ .tipo = Tipo::Lei, .a = r(0), .sim = true, .frase = "the player paid a fine" });
		} else if (e(0x374AB20)) {  // BRIB
			Guarda({ .tipo = Tipo::Lei, .a = r(0), .n = 1, .frase = "the player bribed" });
		} else if (e(0x374AB24)) {  // FLAT
			Guarda({ .tipo = Tipo::Lei, .a = r(0), .n = 1, .frase = "the player flattered" });
		} else if (e(0x374AB1C)) {  // INTM
			Guarda({ .tipo = Tipo::Lei, .a = r(0), .n = 1, .frase = "the player frightened" });
		} else if (e(0x374AB9C)) {  // DEAD: quem achou, o morto
			Guarda({ .tipo = Tipo::Achou, .a = r(0), .b = r(1) });
		}
	}

	inline void Liga()
	{
		Assina<Morte>(0x4356E0);
		Assina<Caiu>(0x435950);
		Assina<Membro>(0x438240);
		Assina<Armadilha>(0x437A80);
		Assina<Curou>(0x438580);
		Assina<Bolso>(0x436DB0);
		Assina<Vestiu>(0x435C50);
		Assina<Deitou>(0x437560);
		Assina<Levantou>(0x437660);
		Assina<Sentou>(0x437F60);
		Assina<Esperou>(0x437FF0);
		Assina<Missao>(0x436F00);
		Assina<Conta>(0x437910);
		Assina<Chegou>(0x434C10);
	}
	// Antes de o jogo comecar: desvia a chamada da historia.
	inline bool LigaHistoria()
	{
		if (*reinterpret_cast<const std::uint8_t*>(mundo::Rva(0x7ED681)) != 0xE8) {
			return false;
		}
		g_historia = reinterpret_cast<Conta_t*>(F4SE::GetTrampoline().write_call<5>(mundo::Rva(0x7ED681), &Historia));
		return g_historia != nullptr;
	}

	// ------------------------------------------------------------ como cada um diria
	inline std::string Quem(const RE::Actor* a_eu, const RE::TESObjectREFR* a_r)
	{
		return !a_r ? ""s : a_r == a_eu ? "you"s : a_r == RE::PlayerCharacter::GetSingleton() ? "the player"s : mundo::Nome(a_r->data.objectReference);
	}
	inline std::string DeQuem(const RE::Actor* a_eu, const RE::TESObjectREFR* a_r)
	{
		const auto q = Quem(a_eu, a_r);
		return q == "you" ? "your" : q.empty() ? "" : q + "'s";
	}
	// Ele viu, ou foi tao perto que nao tinha como nao perceber.
	inline bool Percebe(RE::Actor* a_eu, RE::TESObjectREFR* a_r)
	{
		if (!a_r || a_r == a_eu) {
			return a_r != nullptr;
		}
		const auto longe = mundo::Distancia(a_eu, a_r);
		return mundo::MesmoLugar(a_eu, a_r) && (longe < 600 || (longe < 4200 && a_r->Is(RE::ENUM_FORM_ID::kACHR) && mundo::Ve(a_eu, static_cast<RE::Actor*>(a_r))));
	}

	inline std::vector<std::uint32_t> g_mortos;  // os ultimos que cairam: achar o corpo deles nao e novidade. So no fio principal

	struct Dito
	{
		std::string faz, coisa{};
		bool soma{ true }, troca{ false };
		std::string desfaz{};  // se isto acabou de acontecer com a mesma coisa, um anula o outro
	};

	inline std::optional<Dito> Diz(const Cru& a_c, RE::Actor* a_eu, RE::PlayerCharacter* a_j)
	{
		const auto a = a_c.a.get(), b = a_c.b.get();
		const bool junto = mundo::MesmoLugar(a_eu, a_j) && mundo::Distancia(a_eu, a_j) < 1800;
		const auto horas = [&] { return a_c.n > 0 ? fmt::format(FMT_STRING(" for {} {}"), a_c.n, a_c.n == 1 ? "hour" : "hours") : ""s; };
		switch (a_c.tipo) {
		case Tipo::Morte: {
			const auto quem = Quem(a_eu, a.get());
			if (!a || a.get() == a_j || a.get() == a_eu || quem.empty() || !(b.get() == a_eu || Percebe(a_eu, a.get()))) {
				return {};
			}
			const auto autor = Quem(a_eu, b.get());
			return Dito{ autor.empty() || a == b ? "these died:" : autor + " killed", (Quer(Grupo::Lendario) && mundo::Lendario(a.get()) ? "legendary " : "") + quem };
		}
		case Tipo::Caiu: {
			const auto quem = Quem(a_eu, a.get());
			if (!a || a.get() == a_j || quem.empty() || !Percebe(a_eu, a.get())) {
				return {};
			}
			return Dito{ quem + " went down, too hurt to go on" };
		}
		case Tipo::Membro: {
			const auto quem = a && a->Is(RE::ENUM_FORM_ID::kACHR) ? static_cast<RE::Actor*>(a.get()) : nullptr;
			const auto parte = mundo::Membro(a_c.forma);
			const auto v = quem ? mundo::Valor(quem, a_c.forma) : std::nullopt;
			if (!quem || !parte || !v || *v > 0 || quem->IsDead(false) || DeQuem(a_eu, quem).empty() || !Percebe(a_eu, quem)) {
				return {};
			}
			return Dito{ "a blow crippled", DeQuem(a_eu, quem) + " " + parte, false };
		}
		case Tipo::Armadilha: {
			// O aviso traz a armadilha e quem caiu nela: o personagem e um dos dois.
			const auto quem = b && b->Is(RE::ENUM_FORM_ID::kACHR) ? b.get() : a && a->Is(RE::ENUM_FORM_ID::kACHR) ? a.get() : nullptr;
			if (!quem || Quem(a_eu, quem).empty() || !Percebe(a_eu, quem)) {
				return {};
			}
			return Dito{ Quem(a_eu, quem) + " walked into a trap", {}, false };
		}
		case Tipo::Curou:
			return a && Percebe(a_eu, a.get()) && !Quem(a_eu, a.get()).empty() ? std::optional(Dito{ "the player patched up", Quem(a_eu, a.get()) }) : std::nullopt;
		case Tipo::Bolso:
			return a && junto && !Quem(a_eu, a.get()).empty() ? std::optional(Dito{ "the player was caught with a hand in the pocket of", Quem(a_eu, a.get()) }) : std::nullopt;
		case Tipo::Vestiu: {
			const auto f = RE::TESForm::GetFormByID(a_c.forma);
			const auto nome = mundo::Nome(f);
			const bool eu = a.get() == a_eu;
			if (nome.empty() || !junto || !(eu || a.get() == a_j)) {
				return {};
			}
			if (f->Is(RE::ENUM_FORM_ID::kARMO)) {
				const auto poe = eu ? "the player had you put on"s : "the player put on"s, tira = eu ? "the player had you take off"s : "the player took off"s;
				return Dito{ a_c.sim ? poe : tira, nome, false, false, a_c.sim ? tira : poe };
			}
			if (!eu && a_c.sim && f->Is(RE::ENUM_FORM_ID::kWEAP)) {
				return Dito{ "the player switched to", nome, false, true };
			}
			return {};
		}
		case Tipo::Dormiu:
			return junto ? std::optional(Dito{ "the player slept" + horas() + (a_c.sim ? ", until something woke them" : ""), {}, false }) : std::nullopt;
		case Tipo::Esperou:
			return junto ? std::optional(Dito{ "the player waited around" + horas(), {}, false }) : std::nullopt;
		case Tipo::Missao: {
			const auto q = mundo::Forma<RE::TESQuest>(a_c.forma);
			const auto nome = mundo::Nome(q);
			if (nome.empty() || !mundo::Viaja(a_eu) || !mundo::NoDiario(a_j, q)) {
				return {};
			}
			const bool acabou = (q->data.flags >> 1) & 1;  // o mesmo sinal de IsQuestCompleted
			return Dito{ acabou ? "the player finished" : "the player got further with", "\"" + nome + "\"", false };
		}
		case Tipo::Conta: {
			if (!junto) {
				return {};
			}
			const auto lugar = a_c.n == 1 && a_j->currentLocation ? mundo::Nome(a_j->currentLocation) : ""s;
			return a_c.n == 1 && lugar.empty() ? std::nullopt : std::optional(Dito{ a_c.frase, lugar });
		}
		case Tipo::Lei: {
			if (!junto || (a_c.sim && a.get() != a_j)) {
				return {};
			}
			const auto quem = a_c.n ? Quem(a_eu, a.get()) : ""s;
			return a_c.n && quem.empty() ? std::nullopt : std::optional(Dito{ a_c.frase, quem, false });
		}
		case Tipo::Achou: {
			// Quem morreu ha pouco na frente dele ja foi contado como morte.
			const auto quem = Quem(a_eu, a.get()), morto = Quem(a_eu, b.get());
			if (!a || !b || std::find(g_mortos.begin(), g_mortos.end(), b->GetFormID()) != g_mortos.end() || quem.empty() || morto.empty() || !Percebe(a_eu, a.get()) || (a.get() != a_eu && a.get() != a_j && mundo::Hostil(static_cast<RE::Actor*>(a.get()), a_j))) {
				return {};
			}
			return Dito{ quem + " came across the body of", morto, false };
		}
		case Tipo::Laco: {
			constexpr const char* graus[]{ "a sworn enemy", "an enemy", "a rival", "someone they dislike", "an acquaintance", "a friend", "someone they trust", "an ally", "the love of their life" };
			const auto outro = a.get() == a_j ? b : b.get() == a_j ? a : nullptr;
			const auto quem = Quem(a_eu, outro.get());
			if (!outro || quem.empty() || a_c.n < -4 || a_c.n > 4) {
				return {};
			}
			return Dito{ (quem == "you" ? "you now count the player as "s : quem + " now counts the player as ") + graus[a_c.n + 4], {}, false };
		}
		case Tipo::Chegou: {
			const auto nome = mundo::Nome(RE::TESForm::GetFormByID(a_c.forma));
			const bool viaja = mundo::Viaja(a_eu);
			return nome.empty() || !(junto || viaja) ? std::nullopt : std::optional(Dito{ viaja ? "you and the player came to" : "the player came to", nome, false });
		}
		case Tipo::Nivel:
			return Dito{ "the player reached level " + std::to_string(a_c.n), {}, false };
		case Tipo::Armadura:
			return junto ? std::optional(Dito{ a_c.sim ? "the player climbed into power armor" : "the player stepped out of their power armor", {}, false }) : std::nullopt;
		}
		return {};
	}

	// Os avisos prontos para virar frase. A troca de roupa espera um pouco: entrar numa armadura de energia veste e despe tudo de uma vez.
	inline std::vector<Cru> Colhe(RE::PlayerCharacter* a_j)
	{
		static int nivel = 0;
		static int dentro = -1;
		static std::uint64_t mudou = 0, partida = 0;
		const auto agora = GetTickCount64();
		std::vector<Cru> v;
		const int n = reinterpret_cast<std::uint16_t (*)(const RE::Actor*)>(mundo::Rva(0xD79E90))(a_j);
		const int d = RE::PowerArmor::ActorInPowerArmor(*a_j);
		if (partida != g_desde) {  // outro save: o que mudou nao aconteceu
			partida = g_desde;
			nivel = n;
			dentro = d;
		}
		if (n > nivel && Agora(Grupo::Nivel)) {
			v.push_back({ .tipo = Tipo::Nivel, .n = n });
		}
		if (d != dentro) {
			mudou = agora;
			if (Agora(Grupo::Dia)) {
				v.push_back({ .tipo = Tipo::Armadura, .sim = d != 0 });
			}
		}
		nivel = n;
		dentro = d;
		std::scoped_lock l(g_trava);
		std::erase_if(g_crus, [&](const Cru& c) {
			if (c.tipo == Tipo::Vestiu) {
				if (agora - c.quando < 1500) {
					return false;
				}
				if (mudou && agora - mudou < 5000) {
					return true;
				}
			}
			if (const auto m = c.tipo == Tipo::Morte ? c.a.get() : nullptr) {
				g_mortos.push_back(m->GetFormID());
				if (g_mortos.size() > 64) {
					g_mortos.erase(g_mortos.begin());
				}
			}
			v.push_back(c);
			return true;
		});
		return v;
	}
	inline void Esquece()
	{
		g_vale = false;
		std::scoped_lock l(g_trava);
		g_crus.clear();
		g_mortos.clear();
	}
	inline void Comeca()
	{
		g_desde = GetTickCount64() + 5000;
		g_vale = true;
	}
}
