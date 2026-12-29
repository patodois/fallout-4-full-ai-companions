#pragma once
// Os comentarios que o jogo dispara sozinho. Toda fala de um personagem passa por AIProcess::ProcessResponse, ja com a frase e a
// gravacao escolhidas. Ali a original e calada (o jogo continua achando que ela foi dita, com tudo o que isso move por dentro) e
// o companion diz uma nossa. A gravacao que ia tocar vai so para quem faz a voz, como entonacao; quem escreve o texto nunca ve a frase.
// Enderecos: Fallout 4 1.10.163.
#include "mundo.h"
#include "util.h"

#include <atomic>
#include <fstream>
#include <functional>
#include <map>
#include <set>

namespace comentario
{
	struct Resposta  // DialogueResponse
	{
		RE::BSFixedStringCS texto;  // 00
		std::byte pad08[0x10];
		RE::BSFixedString som;      // 18
	};
	static_assert(offsetof(Resposta, som) == 0x18);

	struct Item  // DialogueItem
	{
		RE::BSTArray<Resposta*> respostas;  // 00
		RE::TESTopicInfo* info;             // 18
		RE::TESTopic* tema;                 // 20
		std::byte pad28[0x10];
		std::int32_t atual;                 // 38: qual das respostas esta sendo dita
	};
	static_assert(offsetof(Item, atual) == 0x38);
	static_assert(offsetof(Item, info) == 0x18);

	struct Pedido
	{
		RE::TESTopicInfo* info{ nullptr };
		RE::TESTopic* tema{ nullptr };
		std::string momento, som, frase, nota;  // nota: o que fica anotado se ele guardar para si; vazio = nada que valha
	};

	inline std::map<std::string, std::string> g_ocasioes;       // o motivo do jogo -> uma frase para o modelo; so leitura depois de carregar
	inline std::set<std::uint32_t> g_ficam;                     // falas que anunciam algo de verdade: continuam as do jogo
	inline std::atomic<const RE::TESTopicInfo*> g_passa{ nullptr };  // esta e a original que nos mesmos mandamos dizer
	inline std::atomic<std::uint64_t> g_jogadorDisse{ 0 };
	inline std::atomic<bool> g_lugares{ true }, g_atos{ true }, g_ocio{ true }, g_lutas{ true };  // no MCM: quais trocar

	enum class Destino { Original, Anota, Troca };
	// Preenchidos por main.cpp. decide: o que fazer com uma fala automatica deste ator; pede: a troca, chamada do fio que for.
	inline std::function<Destino(RE::Actor*, bool)> decide;  // o segundo: mexeu com a afinidade, entao nao guarda para si
	inline std::function<std::string(RE::Actor*)> opiniao;   // o que ele achou do que acabou de acontecer, com o motivo; vazio = nada
	inline std::function<void(RE::Actor*, Pedido)> pede, anota;
	inline std::function<bool(const std::string&)> repetido;  // este motivo ja vira anotacao por outro caminho?

	constexpr auto MUDO = "Data\\Sound\\Voice\\FullAICompanions\\mudo.wav";

	// "chave = frase", uma por linha; # comeca um comentario.
	inline std::map<std::string, std::string> LePares(const std::filesystem::path& a_p)
	{
		std::map<std::string, std::string> r;
		std::ifstream f(a_p);
		for (std::string l; std::getline(f, l);) {
			const auto i = l.find('=');
			if (l.starts_with('#') || i == l.npos) {
				continue;
			}
			const auto limpa = [](std::string s) {
				const auto a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
				return a == s.npos ? std::string{} : s.substr(a, b - a + 1);
			};
			auto k = limpa(l.substr(0, i)), v = limpa(l.substr(i + 1));
			std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (!k.empty() && !v.empty()) {
				r[k] = v;
			}
		}
		return r;
	}

	inline std::string Ocasiao(const std::string& a_k)
	{
		const auto i = g_ocasioes.find(a_k);
		return i == g_ocasioes.end() ? std::string{} : i->second;
	}

	inline std::string Minuscula(const char* a_t)
	{
		std::string k(a_t ? a_t : "");
		std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return k;
	}

	// O nome que o jogo da ao motivo, e o que ele quer dizer.
	struct Gatilho
	{
		std::string nome, frase;
		bool lugar{ false };
	};

	// Uma condicao sozinha vale agora para quem fala?
	inline bool Vale(const RE::TESConditionItem& a_c, RE::Actor* a_a)
	{
		alignas(RE::TESConditionItem) std::byte b[sizeof(RE::TESConditionItem)];
		std::memcpy(b, &a_c, sizeof(b));
		std::memset(b, 0, sizeof(void*));  // sem a proxima da lista
		RE::TESConditionItem* so = reinterpret_cast<RE::TESConditionItem*>(b);
		return reinterpret_cast<bool (*)(RE::TESConditionItem**, RE::TESObjectREFR*, RE::TESObjectREFR*)>(mundo::Rva(0x72AF80))(&so, a_a, RE::PlayerCharacter::GetSingleton());
	}

	// Como o jogo escolheu esta fala dentro do assunto: pelas condicoes do grupo dela e pelas dela mesma. Os lugares e os bichos
	// vem de marcas que o jogo espalhou pelo mapa (SAS_ e SAE_), guardadas em variaveis do script dos seguidores.
	inline std::vector<Gatilho> Porques(const RE::TESTopicInfo* a_i, RE::Actor* a_a)
	{
		std::vector<Gatilho> r;
		const auto poe = [&](std::string a_nome, std::string a_frase, const std::string& a_no = {}, bool a_lugar = false) {
			if (const auto i = a_frase.find("{}"); i != a_frase.npos) {
				if (a_no.empty()) {
					return;
				}
				a_frase.replace(i, 2, a_no);
			}
			if (!a_frase.empty() && std::none_of(r.begin(), r.end(), [&](const Gatilho& g) { return g.frase == a_frase; })) {
				r.push_back({ std::move(a_nome), std::move(a_frase), a_lugar });
			}
		};
		const auto grupo = reinterpret_cast<RE::TESTopicInfo* (*)(const RE::TESTopicInfo*)>(mundo::Rva(0x621400))(a_i);
		for (const auto info : { static_cast<const RE::TESTopicInfo*>(grupo), a_i }) {
			int n = 0;
			for (auto c = info ? info->objConditions.head : nullptr; c && n < 64; c = c->next, ++n) {
				const auto& d = c->data;
				const auto f = static_cast<int>(d.functionData.function.underlying());
				const bool igual = d.condition == RE::ENUM_COMPARISON_CONDITION::kEqual;
				const auto g = d.valueIsGlobal ? d.global : nullptr;
				const std::string marca = g && g->formEditorID.c_str() ? g->formEditorID.c_str() : "";
				if (f == 629 && igual && !marca.empty() && d.functionData.param[1]) {  // GetVMQuestVariable
					const auto v = static_cast<const RE::BSStringT<char>*>(d.functionData.param[1])->c_str();
					const auto nome = Minuscula(marca.c_str()), var = Minuscula(v);
					if (!Vale(*c, a_a)) {
						continue;
					}
					if (nome.starts_with("sae_")) {
						poe(marca + ", " + v, Ocasiao(var), Ocasiao(nome), true);
					} else {
						poe(marca, Ocasiao(nome), {}, true);
					}
				} else if (f == 14 && igual && marca.starts_with("CA_T") && Vale(*c, a_a)) {  // GetValue: quanto ele gosta do jogador
					poe(marca, Ocasiao(Minuscula(marca.c_str())));
				} else if ((f == 56 || f == 58 || f == 59 || f == 543) && info == a_i && d.functionData.param[0]) {  // sobre uma missao
					const auto q = static_cast<RE::TESForm*>(d.functionData.param[0]);
					if (q->Is(RE::ENUM_FORM_ID::kQUST) && std::none_of(r.begin(), r.end(), [](const Gatilho& x) { return x.nome == "quest"; })) {
						poe("quest", Ocasiao("quest"), mundo::Nome(q));
					}
				} else if (igual && !g && d.value == 1.0F) {
					const auto nome = f == 62 ? "IsRaining" : f == 757 ? "IsTimeSpanSunrise" : f == 758 ? "IsTimeSpanMorning" : f == 759 ? "IsTimeSpanAfternoon" : f == 760 ? "IsTimeSpanEvening" : "";
					if (*nome) {
						poe(nome, Ocasiao(Minuscula(nome)));
					}
				}
			}
		}
		return r;
	}

	// O motivo, com o nome que o jogo lhe da. Vazio = nao e um comentario automatico, ou e um que nao conhecemos: fica o do jogo.
	inline std::string Motivo(const RE::TESTopicInfo* a_i, const RE::TESTopic* a_t, RE::Actor* a_a, std::string& a_nota)
	{
		const int tipo = a_t->data.type, sub = a_t->data.subtype;
		if (tipo == 7 && (sub == 104 || sub == 88)) {
			const auto p = Porques(a_i, a_a);
			const bool lugar = std::any_of(p.begin(), p.end(), [](const Gatilho& g) { return g.lugar; });
			if (!(lugar ? g_lugares : g_ocio)) {
				return {};
			}
			std::string nome = sub == 104 ? "idle" : "hello", frase = p.empty() || sub == 88 ? Ocasiao(nome) : std::string{};
			if (Ocasiao(nome).empty()) {
				return {};
			}
			for (const auto& g : p) {
				nome += ", " + g.nome;
				frase += (frase.empty() ? "" : " ") + g.frase;
				if (g.lugar) {  // o que lhe passou pela cabeca nao aconteceu; o que notou no lugar, sim
					a_nota += (a_nota.empty() ? "" : " ") + g.frase;
				}
			}
			logger::info("motivo: {}", nome);
			return frase;
		}
		if (tipo == 5 && (sub == 0x43 || sub == 0x45)) {
			const auto k = sub == 0x43 ? "combat over" : "enemy lost";
			const auto f = g_lutas ? Ocasiao(k) : std::string{};
			logger::info("motivo: {}", k);
			a_nota = repetido && repetido(k) ? std::string{} : f;
			return f;
		}
		if (tipo == 0 && sub == 0 && a_t->subtypeKeyword) {
			const std::string nome(a_t->subtypeKeyword->formEditorID.c_str() ? a_t->subtypeKeyword->formEditorID.c_str() : "");
			const auto k = Minuscula(nome.c_str());
			const auto f = (k.starts_with("aot_") ? g_lugares : g_atos) ? Ocasiao(k) : std::string{};
			logger::info("motivo: {}", nome);
			a_nota = repetido && repetido(k) ? std::string{} : f;
			return f;
		}
		return {};
	}

	// O arquivo como esta no jogo, solto ou dentro de um pacote. Vazio = nao existe.
	inline std::string Arquivo(const std::string& a_p)
	{
		alignas(16) std::byte b[0x40]{};
		reinterpret_cast<void* (*)(void*, const char*, bool, void*, bool)>(mundo::Rva(0x1B93740))(b, a_p.c_str(), false, nullptr, true);
		std::string r;
		if (const auto s = *reinterpret_cast<std::byte**>(b + 0x10)) {
			const auto n = *reinterpret_cast<std::uint32_t*>(s + 8);
			if (n > 44 && n < 4 * 1024 * 1024) {
				r.resize(n);
				const auto le = (*reinterpret_cast<std::uint64_t (***)(void*, void*, std::uint64_t)>(b))[5];
				r.resize(std::min<std::uint64_t>(le(b, r.data(), n), n));
			}
		}
		reinterpret_cast<void (*)(void*)>(mundo::Rva(0x1B93A00))(b);
		return r;
	}

	// a_p como o jogo escreve ("Data\Sound\Voice\...xwm"); no pacote o mesmo som pode estar com outra extensao.
	inline std::string Gravacao(std::string a_p)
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
		const auto ponto = a_p.rfind('.');
		if (ponto == a_p.npos) {
			return {};
		}
		for (const char* e : { "fuz", "xwm", "wav" }) {
			if (auto r = Arquivo(a_p.substr(0, ponto + 1) + e); !r.empty()) {
				return r;
			}
		}
		return {};
	}

	using responde_t = void(void*, Item*, RE::Actor*, RE::Actor*);
	inline responde_t* g_original = nullptr;

	// Pode rodar em qualquer fio do jogo: so olha, cala e deixa o pedido.
	inline void Passa(Item* a_i, RE::Actor* a_a)
	{
		if (!a_i || !a_a || !a_i->info || !a_i->tema || a_i->respostas.empty() || !a_i->respostas[0] || a_i->atual > 0) {  // da segunda frase em diante a escolha ja foi feita
			return;
		}
		if (a_a == RE::PlayerCharacter::GetSingleton()) {
			g_jogadorDisse = GetTickCount64();
			return;
		}
		const auto primeira = a_i->respostas[0];
		if (std::string_view(primeira->som.c_str() ? primeira->som.c_str() : "") == MUDO) {
			return;  // a mesma fala, ja calada, avancando
		}
		if (a_i->info == g_passa.load()) {
			g_passa = nullptr;
			return;
		}
		if (!decide || g_ficam.contains(a_i->info->GetFormID()) || a_a->GetCurrentScene()) {
			return;
		}
		std::string nota;
		auto motivo = Motivo(a_i->info, a_i->tema, a_a, nota);
		// Uma saudacao logo depois de o jogador falar e uma resposta, nao um comentario; e a que abre uma cena tem de abrir.
		if (motivo.empty() || GetTickCount64() - g_jogadorDisse < 4000 || reinterpret_cast<void* (*)(const RE::TESTopicInfo*)>(mundo::Rva(0x622620))(a_i->info)) {
			return;
		}
		const std::string frase(primeira->texto.c_str() ? primeira->texto.c_str() : "");
		if (frase.find_first_not_of(" \t\r\n") == frase.npos) {
			return;
		}
		// A fala que o jogo diz ao ganhar ou perder afinidade: a gravacao guia a voz, e quem escreve recebe o motivo e o que achou.
		std::string achou;
		if (a_i->tema->data.type == 0 && a_i->tema->subtypeKeyword && Minuscula(a_i->tema->subtypeKeyword->formEditorID.c_str()).starts_with("cat_")) {
			achou = opiniao ? opiniao(a_a) : std::string{};
		}
		const auto d = decide(a_a, !achou.empty());
		if (d == Destino::Original) {
			return;
		}
		motivo = achou.empty() ? motivo : achou;
		Pedido p{ a_i->info, a_i->tema, std::move(motivo), primeira->som.c_str() ? primeira->som.c_str() : "", frase, std::move(nota) };
		for (const auto r : a_i->respostas) {
			if (r) {
				r->texto = " ";
				r->som = MUDO;
			}
		}
		if (d == Destino::Troca && pede) {
			pede(a_a, std::move(p));
		} else if (d == Destino::Anota && anota && !p.nota.empty()) {
			anota(a_a, std::move(p));
		}
	}

	inline void Responde(void* a_p, Item* a_i, RE::Actor* a_a, RE::Actor* a_alvo)
	{
		Passa(a_i, a_a);
		g_original(a_p, a_i, a_a, a_alvo);
	}

	// A fala do jogo, como ela seria: para quando a nossa nao saiu. So no fio principal.
	inline void Diz(RE::Actor* a_a, const Pedido& a_p)
	{
		if (!a_a || !a_a->currentProcess || !a_p.info || !a_p.tema || a_a->GetCurrentScene()) {
			return;
		}
		g_passa = a_p.info;
		reinterpret_cast<bool (*)(void*, RE::Actor*, RE::TESTopic*, RE::TESTopicInfo*, bool, bool, bool, bool)>(mundo::Rva(0xE2AAA0))(a_a->currentProcess, a_a, a_p.tema, a_p.info, false, false, false, false);
	}

	// Precisa de 14 + 14 bytes do trampolim. Nao liga se outro mod ja mexeu ali.
	inline bool Liga()
	{
		constexpr std::uint8_t ESPERO[]{ 0x48, 0x89, 0x5C, 0x24, 0x18, 0x56, 0x57, 0x41, 0x56 };
		const auto onde = mundo::Rva(0xE51FC0);
		if (std::memcmp(reinterpret_cast<const void*>(onde), ESPERO, sizeof(ESPERO)) != 0) {
			return false;
		}
		auto& t = F4SE::GetTrampoline();
		const auto g = static_cast<std::uint8_t*>(t.allocate(5 + 14));
		std::memcpy(g, ESPERO, 5);
		constexpr std::uint8_t PULA[]{ 0xFF, 0x25, 0, 0, 0, 0 };
		std::memcpy(g + 5, PULA, sizeof(PULA));
		const std::uint64_t volta = onde + 5;
		std::memcpy(g + 11, &volta, 8);
		g_original = reinterpret_cast<responde_t*>(g);
		t.write_branch<5>(onde, &Responde);
		return true;
	}

	// O jogador parado olhando para o mesmo companion. Chamar no fio principal, varias vezes por segundo; verdadeiro uma vez so.
	class Encara
	{
	public:
		// a_quem: 0 = nao esta olhando para um companion, ou nao e hora. So volta a valer depois de olhar para outro lado.
		bool Olha(float a_x, float a_y, std::uint32_t a_quem, std::uint64_t a_agora, std::uint64_t a_basta)
		{
			const bool parado = std::hypot(a_x - x, a_y - y) < 6;
			x = a_x;
			y = a_y;
			if (a_quem && a_quem == quem && parado) {
				visto = a_agora;
				if (ja || a_agora - desde < a_basta) {
					return false;
				}
				return ja = true;
			}
			if (quem && a_agora - visto < 700) {
				return false;  // uma piscada nao zera a conta
			}
			quem = a_quem;
			desde = visto = a_agora;
			ja = false;
			return false;
		}

	private:
		std::uint32_t quem{ 0 };
		std::uint64_t desde{ 0 }, visto{ 0 };
		float x{ 0 }, y{ 0 };
		bool ja{ false };
	};
}
