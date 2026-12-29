#pragma once
// Atalho do controle, de quatro tipos. O jogo nao ve o atalho.
// 0) A duas vezes, rapido, sem nada marcado para ativar: o primeiro toque chega ao jogo (e nao faz nada), o segundo nao.
// 1) L3 parado: abre na hora. Andando (correr) ou mirando (prender a respiracao), o L3 e do jogo, sem atraso.
// 2) Segurar R3: toque curto continua do jogo (agachar) e chega ao soltar; segurar 350 ms abre a conversa.
// 3) Segurar View (Back) e apertar outro botao.
// View sozinho continua igual: toque curto chega como toque, segurar chega como segurar (com 250 ms de atraso).
#include <cstdint>

class Atalho
{
public:
	static constexpr std::uint16_t VIEW = 0x0020;
	static constexpr std::uint64_t ESPERA = 250;  // ms ate decidir que o View foi segurado sozinho
	static constexpr std::uint16_t L3 = 0x0040, R3 = 0x0080, ANALOGICOS = L3 | R3;
	static constexpr std::uint16_t A = 0x1000, DUPLO = 0x0400;  // 0x0400 nao e botao nenhum no XInput: so da nome ao atalho
	static constexpr std::uint64_t RAPIDO = 350;  // ms entre os dois toques; e o maximo de cada toque
	static constexpr std::uint64_t SEGURA = 350;  // ms apertado para o analogico valer como atalho
	static constexpr std::uint64_t TOQUE = 80;    // ms do toque devolvido ao jogo

	// Recebe os botoes de verdade e devolve os que o jogo deve ver. a_disparo = o par acabou de ser apertado.
	std::uint16_t Passa(std::uint16_t a_b, std::uint16_t a_par, std::uint64_t a_agora, bool& a_disparo, bool a_livre = true)
	{
		a_disparo = false;
		if (a_par != atual) {  // ligou, trocou ou voltou de um menu: analogico ja apertado segue do jogo ate soltar
			atual = a_par;
			modo = a_par & (ANALOGICOS | DUPLO) ? Modo::Solto : Modo::Livre;
			toqueAte = 0;
			um = false;
		}
		if (a_par == DUPLO) {
			return Dois(a_b, a_agora, a_livre, a_disparo);
		}
		if (a_par == L3) {
			return Clica(a_b, a_livre, a_disparo);
		}
		if (a_par & ANALOGICOS) {
			return Segura(a_b, a_par, a_agora, a_disparo);
		}
		const bool view = (a_b & VIEW) != 0;
		const bool par = a_par && (a_b & a_par) != 0;
		if (!a_par) {
			modo = Modo::Livre;
			return a_b;
		}
		switch (modo) {
		case Modo::Livre:
			if (view && par) {  // o outro botao ja estava apertado: nao e o atalho
				modo = Modo::Solto;
				return a_b;
			}
			if (view) {
				modo = Modo::Espera;
				desde = a_agora;
				return a_b & ~VIEW;
			}
			if (a_agora < toqueAte) {
				return a_b | VIEW;
			}
			return a_b;
		case Modo::Espera:
			if (view && par) {
				modo = Modo::Par;
				a_disparo = true;
				return a_b & ~(VIEW | a_par);
			}
			if (!view) {
				modo = Modo::Livre;
				toqueAte = a_agora + TOQUE;
				return a_b | VIEW;
			}
			if (a_agora - desde >= ESPERA) {
				modo = Modo::Solto;
				return a_b;
			}
			return a_b & ~VIEW;
		case Modo::Solto:
			if (!view) {
				modo = Modo::Livre;
			}
			return a_b;
		case Modo::Par:
			if (!view && !par) {
				modo = Modo::Livre;
				return a_b;
			}
			return a_b & ~(VIEW | a_par);
		}
		return a_b;
	}

private:
	// a_livre: nada marcado para ativar no momento do toque.
	std::uint16_t Dois(std::uint16_t a_b, std::uint64_t a_agora, bool a_livre, bool& a_disparo)
	{
		if (a_b & ~A) {
			um = false;  // outro botao no meio: nao e o atalho
		}
		if (!(a_b & A)) {
			modo = Modo::Livre;
			return a_b;
		}
		if (modo == Modo::Livre) {
			if (a_livre && um && a_agora - desde <= RAPIDO) {
				um = false;
				modo = Modo::Par;
				a_disparo = true;
			} else {
				um = a_livre && !(a_b & ~A);
				desde = a_agora;
				modo = Modo::Solto;
			}
		}
		return modo == Modo::Par ? a_b & ~A : a_b;
	}

	// a_livre: parado e sem mirar no momento do clique.
	std::uint16_t Clica(std::uint16_t a_b, bool a_livre, bool& a_disparo)
	{
		if (!(a_b & L3)) {
			modo = Modo::Livre;
			return a_b;
		}
		if (modo == Modo::Livre) {
			modo = a_livre ? Modo::Par : Modo::Solto;
			a_disparo = a_livre;
		}
		return modo == Modo::Par ? a_b & ~L3 : a_b;
	}

	std::uint16_t Segura(std::uint16_t a_b, std::uint16_t a_par, std::uint64_t a_agora, bool& a_disparo)
	{
		const bool aperta = (a_b & a_par) != 0;
		switch (modo) {
		case Modo::Livre:
			if (aperta) {
				modo = Modo::Espera;
				desde = a_agora;
				toqueAte = 0;
				return a_b & ~a_par;
			}
			return a_agora < toqueAte ? a_b | a_par : a_b;
		case Modo::Espera:
			if (!aperta) {
				modo = Modo::Livre;
				toqueAte = a_agora + TOQUE;
				return a_b | a_par;
			}
			if (a_agora - desde >= SEGURA) {
				modo = Modo::Par;
				a_disparo = true;
			}
			return a_b & ~a_par;
		case Modo::Par:
			if (!aperta) {
				modo = Modo::Livre;
			}
			return a_b & ~a_par;
		case Modo::Solto:
			if (!aperta) {
				modo = Modo::Livre;
			}
			return a_b;
		}
		return a_b;
	}

	enum class Modo
	{
		Livre,
		Espera,
		Solto,
		Par
	};
	Modo modo{ Modo::Livre };
	bool um{ false };  // ja houve um toque valido
	std::uint16_t atual{ 0 };
	std::uint64_t desde{ 0 };
	std::uint64_t toqueAte{ 0 };
};
