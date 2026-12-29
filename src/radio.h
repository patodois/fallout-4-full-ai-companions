#pragma once
// O que toca no radio: o do Pip-Boy do jogador e os aparelhos ligados por perto. Tudo sai do proprio sistema de radio do jogo
// (RadioManager), entao mods de radio entram sozinhos. No fio principal. Enderecos: Fallout 4 1.10.163.
#include "musica.h"

namespace radio
{
	inline std::atomic<bool> g_liga{ true };

	namespace dentro
	{
		inline std::uintptr_t Rva(std::uintptr_t a_r) { return REL::Module::get().base() + a_r; }
		inline std::atomic<bool> g_prontos{ false };
		inline musica::Nomes g_nomes;  // escrito uma vez, antes de g_prontos

		// Tabela do jogo: 0C = vagas, 28 = entradas de 24 bytes (chave, valor, proxima; sem proxima = vazia).
		struct Tabela
		{
			std::byte nada[0xC];
			std::uint32_t vagas;
			std::byte resto[0x18];
			struct Uma
			{
				std::uint32_t chave;
				std::byte* valor;
				void* proxima;
			}* todas;
		};
		static_assert(offsetof(Tabela, todas) == 0x28 && sizeof(Tabela::Uma) == 0x18);
		template <class F>
		void Cada(const Tabela* a_t, F a_f)
		{
			for (std::uint32_t i = 0; a_t->todas && i < a_t->vagas; ++i) {
				if (const auto& u = a_t->todas[i]; u.proxima && u.valor) {
					a_f(u.chave, u.valor);
				}
			}
		}
		template <class T>
		T& Em(std::byte* a_p, std::size_t a_o) { return *reinterpret_cast<T*>(a_p + a_o); }

		// A trava de leitura do radio: o som troca de musica em outro fio.
		struct Trava
		{
			Trava() { reinterpret_cast<void (*)(void*)>(Rva(0x1B10930))(reinterpret_cast<void*>(Rva(0x5A6D678))); }
			~Trava() { reinterpret_cast<void (*)(void*)>(Rva(0x1B10BF0))(reinterpret_cast<void*>(Rva(0x5A6D678))); }
			Trava(const Trava&) = delete;
			Trava& operator=(const Trava&) = delete;
		};

		// BGSSceneActionRadio:  14 = tocando agora (bit 0), 20 = fala, 28 = som, 40 = som que vem com a fala, 50 = o som acabou.
		inline bool DeRadio(const std::byte* a_a)
		{
			const auto v = a_a ? *reinterpret_cast<const std::uintptr_t* const*>(a_a) : nullptr;
			return v && std::find(v, v + 12, Rva(0x2C7300)) != v + 12;
		}
		inline RE::TESForm* Som(std::byte* a_a) { return Em<RE::TESForm*>(a_a, 0x28) ? Em<RE::TESForm*>(a_a, 0x28) : Em<RE::TESForm*>(a_a, 0x40); }

		inline std::pair<std::string, std::uint32_t> Chave(const RE::TESForm* a_f)
		{
			const auto l = a_f->sourceFiles.array;
			const auto id = a_f->GetFormID();
			return { l && !l->empty() && l->front() ? musica::Baixo(l->front()->GetFilename()) : "", (id >> 24) == 0xFE ? id & 0xFFF : id & 0xFFFFFF };
		}
	}

	// Uma vez, com o jogo carregado: que sons as cenas de radio tocam, e o nome deles, lido dos plugins em outro fio.
	inline void Prepara(const std::filesystem::path& a_dados)
	{
		using namespace dentro;
		std::vector<std::string> plugins;
		const auto d = RE::TESDataHandler::GetSingleton();
		if (!d) {
			return;
		}
		for (const auto c : d->GetFormArray<RE::BGSScene>()) {
			for (std::uint32_t i = 0; c && i < c->actions.size(); ++i) {
				const auto a = reinterpret_cast<std::byte*>(c->actions[i]);
				const auto som = DeRadio(a) ? Som(a) : nullptr;
				const auto l = som ? som->sourceFiles.array : nullptr;
				for (std::uint32_t k = 0; l && k < l->size(); ++k) {
					if (const auto f = (*l)[k]; f && std::find(plugins.begin(), plugins.end(), f->GetFilename()) == plugins.end()) {
						plugins.emplace_back(f->GetFilename());
					}
				}
			}
		}
		std::thread([a_dados, plugins] {
			const auto t = GetTickCount64();
			for (const auto& p : plugins) {
				try {
					musica::Le(a_dados / p, g_nomes);
				} catch (const std::exception& e) {
					logger::warn("radio: nao li {} ({})", p, e.what());
				}
			}
			g_prontos = true;
			logger::info("radio: {} sons de {} plugins em {} ms", g_nomes.size(), plugins.size(), GetTickCount64() - t);
		}).detach();
	}

	// O que um aparelho recebe agora.
	struct Ouve
	{
		std::string estacao, musica;
		bool sinal{ false }, toca{ false };
	};

	inline Ouve Recebe(std::byte* a_aparelho)
	{
		using namespace dentro;
		Ouve o;
		std::vector<std::uint32_t> cenas;
		float frequencia = 0;
		{
			const Trava t;
			// Receptor: 48 = frequencia, 5C = ligado. Transmissor: a tabela das cenas dele comeca em 0. ActivelyReceives decide.
			frequencia = Em<float>(a_aparelho, 0x48);
			Cada(reinterpret_cast<const Tabela*>(Rva(0x37895D0)), [&](std::uint32_t, std::byte* a_t) {
				if (reinterpret_cast<bool (*)(void*, void*)>(Rva(0xCC3A70))(a_aparelho, a_t)) {
					o.sinal = true;
					Cada(reinterpret_cast<const Tabela*>(a_t), [&](std::uint32_t a_cena, std::byte*) { cenas.push_back(a_cena); });
				}
			});
		}
		for (const auto id : cenas) {
			const auto c = RE::TESForm::GetFormByID<RE::BGSScene>(id);
			for (std::uint32_t i = 0; c && i < c->actions.size(); ++i) {
				const auto a = reinterpret_cast<std::byte*>(c->actions[i]);
				const auto som = DeRadio(a) && Em<std::uint8_t>(a, 0x14) & 1 ? Som(a) : nullptr;
				if (!som || o.toca) {
					continue;
				}
				const auto n = g_prontos ? g_nomes.find(Chave(som)) : g_nomes.end();
				if (n != g_nomes.end() && n->second != "-") {
					o.toca = true;
					o.musica = n->second;
				}
			}
		}
		if (o.sinal) {
			const auto e = reinterpret_cast<const char* (*)(float)>(Rva(0xCC1950))(frequencia);
			o.estacao = e ? std::string(e).substr(0, 60) : "";
			std::erase_if(o.estacao, [](unsigned char x) { return x < 0x20; });
		}
		return o;
	}

	inline std::string Diz(const Ouve& a_o)
	{
		const auto e = a_o.estacao.empty() ? "a station with no name"s : a_o.estacao;
		return !a_o.sinal ? "only static"s : e + (a_o.toca ? (a_o.musica.empty() ? ", playing a tune"s : ", playing: " + a_o.musica) : ", no song at the moment"s);
	}

	// Os aparelhos do mundo a esta distancia do companion ainda se ouvem bem.
	constexpr float PERTO = 25 * 70.0F;

	inline std::string Agora(const RE::Actor* a_eu, const RE::PlayerCharacter* a_j)
	{
		using namespace dentro;
		if (!g_liga) {
			return {};
		}
		std::byte* meu = nullptr;
		bool ligado = false;
		std::vector<std::pair<std::uint32_t, std::byte*>> outros;
		{
			const Trava t;
			meu = *reinterpret_cast<std::byte**>(Rva(0x5A6BE30));
			ligado = meu && Em<bool>(meu, 0x5C);
			Cada(reinterpret_cast<const Tabela*>(Rva(0x3789600)), [&](std::uint32_t a_h, std::byte* a_r) {
				if (a_r != meu && Em<bool>(a_r, 0x5C)) {
					outros.emplace_back(a_h, a_r);
				}
			});
		}
		auto s = ligado ? " The player's Pip-Boy radio is on: " + Diz(Recebe(meu)) + "." : " The player's Pip-Boy radio is off."s;
		// So o mais perto que esteja mesmo tocando: alto-falantes calados e estatica nao contam.
		float melhor = PERTO;
		Ouve toca;
		for (const auto& [h, r] : outros) {
			const auto o = reinterpret_cast<const RE::ObjectRefHandle*>(&h)->get();
			if (!o || o.get() == a_j || o->GetParentCell() == nullptr || (a_eu->GetParentCell() && a_eu->GetParentCell()->IsInterior() && o->GetParentCell() != a_eu->GetParentCell())) {
				continue;
			}
			const auto longe = mundo::Distancia(a_eu, o.get());
			if (longe >= melhor) {
				continue;
			}
			if (auto x = Recebe(r); x.toca || (x.sinal && !x.estacao.empty())) {
				melhor = longe;
				toca = std::move(x);
			}
		}
		return s + (toca.sinal ? fmt::format(FMT_STRING(" A radio is on {} m from you: {}."), std::max(1, static_cast<int>(melhor / 70.0F + 0.5F)), Diz(toca)) : " No other radio is on nearby.") + (ligado || toca.sinal ? " Only the player can switch a radio on or off." : "");
	}
}
