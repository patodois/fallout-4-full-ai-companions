#pragma once
// A ligacao de corrente.h com o som do jogo. O jogo carrega o arquivo inteiro na memoria e a placa de som le dali enquanto toca;
// provado fora do jogo com a mesma XAudio2 7. Tudo roda no fio do som do jogo, com o som vivo: nada e guardado para depois.
#include "corrente.h"
#include "mundo.h"

namespace som
{
	inline std::mutex g_trava;
	inline std::shared_ptr<corrente::Fala> g_atual;  // guardada por g_trava
	inline std::atomic<std::uint32_t> g_id{ 0xFFFFFFFF };
	inline std::array<std::array<std::uint32_t, 3>, 16> g_arquivos{};  // os nossos, como o jogo os numera
	inline std::atomic<int> g_quantos{ 0 };

	template <class T>
	inline T& Em(void* a_p, std::size_t a_o) { return *reinterpret_cast<T*>(static_cast<std::byte*>(a_p) + a_o); }

	using Abre = bool(void*);
	using Anda = bool(void*);
	inline Abre* g_abre = nullptr;
	inline Anda* g_anda = nullptr;

	// BSXAudio2GameSound::StartAsyncOpen. Um .wav grande e lido do disco aos poucos; os nossos vem inteiros.
	inline bool AoAbrir(void* a_s)
	{
		const auto& meu = Em<std::array<std::uint32_t, 3>>(a_s, 0x48);
		const auto n = g_quantos.load();
		if (std::find(g_arquivos.begin(), g_arquivos.begin() + n, meu) == g_arquivos.begin() + n) {
			return g_abre(a_s);
		}
		auto& limite = Em<std::uint32_t>(reinterpret_cast<void* (*)()>(mundo::Rva(0x1AC9A70))(), 0x1B0 + 0x40);
		const auto antes = std::exchange(limite, 0x7FFFFFFFu);
		const bool r = g_abre(a_s);
		limite = antes;
		return r;
	}

	// BSXAudio2GameSound::Update, de poucos em poucos milesimos de segundo.
	inline bool AoAndar(void* a_s)
	{
		if (Em<std::uint32_t>(a_s, 0x90) == g_id.load(std::memory_order_relaxed)) {
			std::scoped_lock l(g_trava);
			if (const auto f = g_atual; f && f->id == Em<std::uint32_t>(a_s, 0x90) && !f->naoDa) {
				const auto fonte = Em<void*>(a_s, 0x68);
				const bool toca = (Em<std::uint32_t>(a_s, 0x98) >> 7) & 1;
				if (fonte && Em<void*>(a_s, 0x220) && Em<std::uint8_t*>(fonte, 0xD0)) {
					std::scoped_lock k(f->trava);
					const auto cabe = Em<std::uint32_t>(fonte, 0xC8) / 2;
					const auto onde = toca ? reinterpret_cast<std::uint32_t (*)(const void*)>(mundo::Rva(0x1AFC0C0))(a_s) : 0u;
					// Tem de ser exatamente o que se gravou: PCM de 16 bits, um canal, do tamanho certo, tudo na memoria.
					if (((Em<std::uint32_t>(fonte, 0x0C) >> 25) & 1) || Em<std::uint16_t>(fonte, 0x20) != 1 || Em<std::uint16_t>(fonte, 0x2C) != 2 || cabe != f->cabe || onde > cabe) {
						f->naoDa = true;
					} else if (toca) {
						f->viva = true;
						f->Enche(Em<std::int16_t*>(fonte, 0xD0), cabe, onde);
					}
				}
			}
		}
		return g_anda(a_s);
	}

	// a_arquivos: caminhos desde Sound.
	// false = outro mod ja mexeu ali; ficam as frases inteiras.
	inline bool Instala(const std::vector<std::string>& a_arquivos)
	{
		constexpr std::uintptr_t TABELA = 0x2E09EE8;
		const auto abre = reinterpret_cast<std::uintptr_t*>(mundo::Rva(TABELA + 0x30)), anda = reinterpret_cast<std::uintptr_t*>(mundo::Rva(TABELA + 0x68));
		if (*abre != mundo::Rva(0x1AFB020) || *anda != mundo::Rva(0x1AFBB60)) {
			return false;
		}
		for (const auto& a : a_arquivos) {
			if (g_quantos < static_cast<int>(g_arquivos.size())) {
				reinterpret_cast<void* (*)(void*, const char*)>(mundo::Rva(0x1B6F0E0))(g_arquivos[static_cast<std::size_t>(g_quantos)].data(), a.c_str());
				++g_quantos;
			}
		}
		g_abre = reinterpret_cast<Abre*>(*abre);
		g_anda = reinterpret_cast<Anda*>(*anda);
		REL::safe_write(reinterpret_cast<std::uintptr_t>(abre), reinterpret_cast<std::uintptr_t>(&AoAbrir));
		REL::safe_write(reinterpret_cast<std::uintptr_t>(anda), reinterpret_cast<std::uintptr_t>(&AoAndar));
		return true;
	}

	inline void Comeca(const std::shared_ptr<corrente::Fala>& a_f, std::uint32_t a_id)
	{
		std::scoped_lock l(g_trava);
		a_f->id = a_id;
		g_atual = a_f;
		g_id = a_id;
	}
	// No fio principal. O resto do arquivo e silencio: o som para por aqui.
	inline void Termina(const std::shared_ptr<corrente::Fala>& a_f, std::uint16_t a_ms)
	{
		struct
		{
			std::uint32_t id;
			bool certo{ false };
			std::uint8_t estado{ 0 };
		} s{ a_f->id };
		{
			std::scoped_lock l(g_trava);
			if (g_atual == a_f) {
				g_id = 0xFFFFFFFF;
				g_atual.reset();
			}
		}
		if (s.id != 0xFFFFFFFF) {
			reinterpret_cast<bool (*)(void*, std::uint16_t)>(mundo::Rva(0x1AC8A60))(&s, a_ms);
		}
	}
}
