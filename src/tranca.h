#pragma once
// Quem abre fechadura e quem invade terminal, e ate onde. Sem o jogo aqui dentro: testado em teste.cpp.
// No jogo (followersscript e DLC01CompanionUnlockScript) ninguem tem nivel: a chance e que cai com a fechadura,
// 77% Novice, 54% Advanced, 32% Expert, 9% Master, ate quatro tentativas por ordem. Cait abre fechaduras, Nick Valentine invade terminais, e um robo
// do Automatron faz o que a peca do tronco dele permitir.
#include <algorithm>
#include <cctype>
#include <optional>
#include <string>

namespace tranca
{
	constexpr const char* NIVEIS[]{ "Novice", "Advanced", "Expert", "Master" };

	struct Sabe
	{
		int fechaduras{ 0 };  // 0 = nao sabe; 1 a 4 = ate que nivel
		int terminais{ 0 };
		bool ligado{ true };  // no MCM
	};

	// locks= e terminals= do companion.ini. -1 = o que o jogo permitir; vazio nao muda nada.
	inline std::optional<int> Le(std::string a_t)
	{
		std::transform(a_t.begin(), a_t.end(), a_t.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		if (a_t.empty() || a_t == "game") {
			return -1;
		}
		constexpr const char* nomes[]{ "no", "novice", "advanced", "expert", "master" };
		for (int i = 0; i < 5; ++i) {
			if (a_t == nomes[i]) {
				return i;
			}
		}
		return std::nullopt;
	}

	// a_nivel, como o jogo conta: 0 a 3 = Novice a Master, 4 chave, 5 inacessivel, 6 terminal, 7 trava, 8 corrente. -1 = aberta.
	inline std::string Estado(int a_nivel)
	{
		switch (a_nivel) {
		case 0: case 1: case 2: case 3: return std::string(", locked: ") + NIVEIS[a_nivel];
		case 4: return ", locked: needs its key";
		case 5: return ", locked: cannot be opened";
		case 6: return ", locked: opens from a terminal";
		case 7: return ", barred from the other side";
		case 8: return ", chained from the other side";
		default: return "";
		}
	}

	// Vazio = da conta; senao, por que nao, para o modelo dizer do jeito do personagem.
	inline std::string Recusa(const Sabe& a_s, int a_nivel, bool a_terminal, const std::string& a_nome)
	{
		const int ate = a_terminal ? a_s.terminais : a_s.fechaduras;
		if (!a_s.ligado) {
			return "nothing: " + a_nome + " is locked, and the player is the one who opens those.";
		}
		if (a_nivel > 3) {
			return "nothing: " + a_nome + " does not open that way" + Estado(a_nivel) + ".";
		}
		if (ate <= 0) {
			return "nothing: " + a_nome + " is locked, and you do not know how to " + (a_terminal ? "hack terminals." : "pick locks.");
		}
		return a_nivel < ate ? "" : "nothing: " + a_nome + " is beyond you" + Estado(a_nivel) + ".";
	}

	inline std::string Nota(const Sabe& a_s)
	{
		if (!a_s.ligado) {
			return "Locks and locked terminals are for the player to open.";
		}
		const auto ate = [](int n) { return n < 4 ? std::string(" up to ") + NIVEIS[n - 1] : std::string{}; };
		if (a_s.fechaduras <= 0 && a_s.terminais <= 0) {
			return "You do not know how to pick locks or hack terminals.";
		}
		return (a_s.fechaduras > 0 ? "You can pick locks" + ate(a_s.fechaduras) : std::string("You do not know how to pick locks")) + ". " +
		       (a_s.terminais > 0 ? "You can hack terminals" + ate(a_s.terminais) : std::string("You do not know how to hack terminals")) + ". The harder it is, the more often you fail.";
	}
}
