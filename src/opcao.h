#pragma once
// "Talk (AI)" ao lado do "Talk" do jogo. E o mesmo sistema dos perks que poem um segundo botao no aviso de ativar:
// MultiActivateManager pergunta a cada interessado o que por em cada botao, e avisa quem foi apertado.
// Quem chega primeiro ganha: com um perk ou o modo de comando na tela, a nossa opcao nao aparece.
// Enderecos: Fallout 4 1.10.163. A ordem das funcoes foi conferida na tabela do ActivateChoiceListener do jogo.
#include "mundo.h"

#include <functional>

class Opcao
{
public:
	static inline std::function<bool(RE::TESObjectREFR*)> serve;    // e um companion com quem se pode falar agora?
	static inline std::function<void(std::uint32_t)> aoEscolher;    // recebe o numero da referencia

	// O que esta marcado para ativar, inclusive o alvo escolhido por mods de selecao (eles gravam no mesmo lugar).
	static RE::NiPointer<RE::TESObjectREFR> Alvo()
	{
		const auto v = *reinterpret_cast<void**>(mundo::Rva(0x58E2B30));
		RE::ObjectRefHandle h;
		if (v) {
			reinterpret_cast<void* (*)(void*, RE::ObjectRefHandle*)>(mundo::Rva(0x9DDDF0))(v, &h);
		}
		return h.get();
	}

	// Uma vez, no fio principal, com a partida ja aberta.
	static bool Liga()
	{
		const auto g = *reinterpret_cast<std::byte**>(mundo::Rva(0x5A65B00));
		if (!g || ligada) {
			return ligada;
		}
		static Opcao eu;  // vive ate o jogo fechar; o contador nunca chega a zero
		reinterpret_cast<RE::BSTArray<Opcao*>*>(g + 0x20)->push_back(&eu);
		return ligada = true;
	}

private:
	using Texto = RE::BSStringT<char>;
	struct Botao
	{
		Texto texto;  // 00
		Opcao* dono;                // 10
		std::int32_t numero;        // 18
		bool aceso;                 // 1C
	};
	static_assert(sizeof(Botao) == 0x20 && offsetof(Botao, dono) == 0x10);

	virtual ~Opcao() = default;
	virtual void MudouAlvo(const void*)
	{
		nossa = primeira = false;
		const auto r = Alvo();
		if (!r || !serve || !serve(r.get())) {
			return;
		}
		// No modo de comando os quatro botoes sao do jogo.
		if (const auto j = RE::PlayerCharacter::GetSingleton(); !j || reinterpret_cast<void* (*)(void*)>(mundo::Rva(0xEB5CE0))(j)) {
			return;
		}
		Texto t;
		if (!reinterpret_cast<bool (*)(RE::TESObjectREFR*, Texto&)>(mundo::Rva(0x40BB30))(r.get(), t) || !t.c_str()) {
			return;  // numa cena: nem o jogo oferece conversa
		}
		const std::string s(t.c_str());
		const auto i = s.rfind('\n');
		verbo = i == s.npos ? s : s.substr(i + 1);
		nossa = !verbo.empty();
	}
	virtual void Preenche(std::int32_t a_n, Botao& a_b)
	{
		if (a_n == 0) {
			primeira = false;
		}
		if (!nossa || a_n < 0 || a_n > 1 || (a_n == 1 && !primeira)) {
			return;  // o primeiro botao ja e de outro
		}
		primeira = true;
		reinterpret_cast<bool (*)(Texto&, const char*, std::uint64_t)>(mundo::Rva(0x44040))(a_b.texto, a_n == 0 ? verbo.c_str() : "Talk (AI)", 0);
		a_b.dono = this;
		a_b.aceso = true;
		_InterlockedIncrement(&usos);
	}
	virtual void Apertou(std::int32_t a_n)
	{
		const auto r = Alvo();
		if (!r) {
			return;
		}
		if (a_n == 1) {
			if (aoEscolher) {
				aoEscolher(r->GetFormID());
			}
		} else if (a_n == 0) {
			Normal(r.get());
		}
	}

	// O "Talk" ou "Command" de sempre, pelo mesmo caminho do botao de ativar (ActivateHandler::HandleNormalActivate).
	static void Normal(RE::TESObjectREFR* a_r)
	{
		const auto j = RE::PlayerCharacter::GetSingleton();
		const auto a = a_r->As<RE::Actor>();
		const auto conversa = *reinterpret_cast<std::byte**>(mundo::Rva(0x58CEB30));  // MenuTopicManager
		if (!j || !a) {
			return;
		}
		const bool aberta = conversa && conversa[0x4C] != std::byte{ 0 };
		const bool comando = reinterpret_cast<bool (*)(RE::Actor*, bool)>(mundo::Rva(0xDA74B0))(a, true) && !reinterpret_cast<bool (*)(const RE::Actor*)>(mundo::Rva(0xCA55D0))(a);
		const auto vida = (*reinterpret_cast<const std::uint32_t*>(reinterpret_cast<const std::byte*>(a) + 0x130) >> 17) & 0xF;
		// Se a conversa trocar de companion sozinha de novo, esta linha diz em que estado ela comecou.
		logger::info("opcao: '{}' em {:08X}; comando={} viaja={} cena={} conversa aberta={} vida={}", a_r->GetFormID() ? "normal" : "", a_r->GetFormID(), comando, mundo::Viaja(a), a->GetCurrentScene() != nullptr, aberta, vida);
		if (!comando) {
			reinterpret_cast<bool (*)(RE::PlayerCharacter*)>(mundo::Rva(0xEACF30))(j);
			return;
		}
		if (vida != 7 && !aberta) {
			reinterpret_cast<void (*)(RE::Actor*, bool, bool)>(mundo::Rva(0xD8A3B0))(a, true, false);
			*reinterpret_cast<RE::ObjectRefHandle*>(mundo::Rva(0x5A6004C)) = RE::ObjectRefHandle(a_r);
			*reinterpret_cast<bool*>(mundo::Rva(0x5A60020)) = true;
		}
	}

	long usos{ 1000 };  // 08
	bool nossa{ false }, primeira{ false };
	std::string verbo;
	static inline bool ligada{ false };
};
