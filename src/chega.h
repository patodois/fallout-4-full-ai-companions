#pragma once
// Quando o jogador fala com ele e nao ha combate: vira para o jogador e responde de onde esta. So vem ate perto, e fica ate a
// conversa acabar, se o modelo escolher isso na resposta (<come:player>).
// Usa so o movimento do momento (o mesmo dos comandos PathToRef e StopMoving do jogo): nada disso entra no save, e ao
// soltar ele volta sozinho ao que fazia. Tudo no fio principal, chamado algumas vezes por segundo.
#include "mundo.h"

#include <atomic>

class Encontro
{
public:
	static constexpr float PERTO = 150.0F;   // uns dois metros
	static constexpr float LONGE = 210.0F;   // so volta a andar se o jogador se afastar mais que isto
	static constexpr float FOI = 480.0F;     // depois do encontro, o jogador foi embora

	bool Ativo() const { return quem != 0 || olha != 0; }  // de qualquer fio

	// So os olhos e a cabeca, por um momento, tambem em combate: o olhar de script ganha do de combate no jogo, e a mira e outra coisa.
	void Olha(RE::Actor* a_a, RE::TESObjectREFR* a_o, std::uint64_t a_ms)
	{
		olha = a_a->GetFormID();
		alvo = RE::ObjectRefHandle(a_o);
		olhaAte = GetTickCount64() + a_ms;
		Vira(a_a, a_o);
	}
	// Um gesto esta tocando: nao mexer nos pes dele ate acabar.
	void Quieto(std::uint64_t a_ms) { quieto = GetTickCount64() + a_ms; }

	void Comeca(RE::Actor* a_a)
	{
		if (quem && quem != a_a->GetFormID()) {
			Solta("outro companion");
		}
		if (!quem) {
			chegou = false;
			menor = 1.0e9F;
			parado = 0;
			desistiu = false;
			vem = false;
			viradas = 0;
		}
		quem = a_a->GetFormID();
		ate = GetTickCount64() + 30000;  // o tempo de a resposta chegar
		proximo = 0;
	}
	// O modelo escolheu vir. De nada vale sem uma conversa em curso.
	bool Vem()
	{
		vem = vem || quem != 0;
		proximo = 0;
		return quem != 0;
	}
	void Falou(float a_seg) { ate = quem ? GetTickCount64() + static_cast<std::uint64_t>(a_seg * 1000.0F) + 6000 : 0; }
	void Pausa(std::uint64_t a_ms)
	{
		if (quem) {
			ate += a_ms;
		}
		olhaAte += olha ? a_ms : 0;
	}

	void Passo(RE::PlayerCharacter* j)
	{
		const auto agora = GetTickCount64();
		if (olha) {
			const auto a = mundo::Forma<RE::Actor>(olha);
			const auto o = alvo.get();
			if (!a || !a->currentProcess || !a->Get3D() || a->IsDead(true)) {
				olha = 0;
			} else if (agora > olhaAte || !o || !o->Get3D()) {
				olha = 0;
				if (!quem) {
					reinterpret_cast<void (*)(void*, RE::Actor*)>(mundo::Rva(0xE45500))(a->currentProcess, a);  // o jogo volta a mandar no olhar
				}
			}
		}
		if (!quem || agora < proximo) {
			return;
		}
		proximo = agora + 400;
		const auto a = mundo::Forma<RE::Actor>(quem);
		if (!a || !j || !a->currentProcess || !a->Get3D() || a->IsDead(true)) {
			quem = 0;
			return;
		}
		if (agora > ate + (vem && !chegou && !desistiu ? 30000 : 0)) {  // quem esta a caminho termina de chegar
			return Solta("fim da conversa");
		}
		if (mundo::EmCombate(a) || mundo::EmCombate(j) || mundo::Hostil(a, j)) {
			return Solta("combate");
		}
		if (a->GetCurrentScene() || !mundo::MesmoLugar(a, j)) {
			return Solta("cena ou outro lugar");
		}
		const float d = mundo::Distancia(a, j);
		if (d > 2800 || (chegou && d > FOI)) {
			return Solta("o jogador se afastou");
		}
		if (!olha) {
			Vira(a, j);
		}
		if (agora < quieto) {
			return;
		}
		if (static_cast<int>(a->interactingState) != 0 || desistiu) {
			return;  // sentado ou usando algo: so olha
		}
		const auto &p = a->data.location, &o = j->data.location;
		const float rumo = std::atan2(o.x - p.x, o.y - p.y);
		if (!vem) {  // vira o corpo e mais nada: quem estava seguindo o jogador continua seguindo
			if (viradas < 3 && std::abs(std::remainder(rumo - a->data.angle.z, 6.2831853F)) > 0.6F) {
				++viradas;
				proximo = agora + 1200;
				Vai(a, a, p, rumo, 60);
			}
			return;
		}
		if (d > (chegou ? LONGE : PERTO + 20)) {
			if (d < menor - 30) {
				menor = d;
				parado = agora;
			} else if (parado && agora - parado > 6000) {
				desistiu = true;  // ha algo no caminho: fala de onde esta
				logger::info("encontro: sem caminho, parou a {:.0f}", d);
				return;
			}
			parado = parado ? parado : agora;
			return Vai(a, j, o, rumo, PERTO - 15);
		}
		if (!chegou) {
			chegou = true;
			ate = (std::max)(ate.load(), agora + 5000);
			logger::info("encontro: chegou a {:.0f}", d);
		}
		menor = 1.0e9F;
		parado = 0;
		const float falta = std::remainder(rumo - a->data.angle.z, 6.2831853F);
		if (std::abs(falta) > 0.5F) {
			return Vai(a, a, p, rumo, 60);
		}
		reinterpret_cast<void (*)(RE::Actor*, float)>(mundo::Rva(0xDAEDA0))(a, 1.0F);
	}

	// Ele volta ao que fazia.
	void Solta(const char* a_por)
	{
		if (const auto a = quem ? mundo::Forma<RE::Actor>(quem) : nullptr; a && a->currentProcess) {
			if (!olha) {
				reinterpret_cast<void (*)(void*, RE::Actor*)>(mundo::Rva(0xE45500))(a->currentProcess, a);
			}
			logger::info("encontro: soltou ({})", a_por);
		}
		quem = 0;
	}
	void Esquece() { quem = olha = 0; }  // outro save: os personagens de antes ja nao existem

private:
	std::atomic<std::uint32_t> quem{ 0 };
	std::atomic<std::uint64_t> ate{ 0 }, olhaAte{ 0 };
	std::atomic<std::uint32_t> olha{ 0 };  // quem esta olhando para um alvo pedido
	RE::ObjectRefHandle alvo;
	std::uint64_t quieto{ 0 };
	std::uint64_t proximo{ 0 }, parado{ 0 };
	float menor{ 1.0e9F };
	bool chegou{ false }, desistiu{ false }, vem{ false };
	int viradas{ 0 };

	static void Vira(RE::Actor* a_a, RE::TESObjectREFR* a_o)
	{
		if (a_a->currentProcess) {
			reinterpret_cast<void (*)(void*, RE::Actor*, RE::TESObjectREFR*)>(mundo::Rva(0xE452B0))(a_a->currentProcess, a_a, a_o);
		}
	}

	static void Vai(RE::Actor* a_a, RE::TESObjectREFR* a_onde, const RE::NiPoint3A& a_p, float a_rumo, float a_raio)
	{
		const auto mundoDele = reinterpret_cast<void* (*)(RE::TESObjectREFR*)>(mundo::Rva(0x40F290))(a_onde);
		reinterpret_cast<void (*)(RE::Actor*, const RE::NiPoint3A*, RE::TESObjectCELL*, void*, float, float, float, void*)>(mundo::Rva(0xDAE520))(a_a, &a_p, a_onde->parentCell, mundoDele, a_rumo, a_raio, 0.3F, nullptr);
	}
};
