#pragma once
// O que aconteceu perto de um companion desde a ultima conversa, em poucas palavras: os iguais se somam. Sem nada do jogo: testado em teste.cpp.
#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace fatos
{
	class Conta
	{
	public:
		static constexpr std::size_t MAX = 420;  // letras de uma anotacao; o save corta em 500

		// "the player killed" + "Raider". Sem a_coisa, a frase ja esta completa. a_soma = conta as repeticoes ("x3").
		void Poe(const std::string& a_faz, const std::string& a_coisa, const std::string& a_quando, std::uint64_t a_agora, bool a_soma = true)
		{
			if (a_faz.empty()) {
				return;
			}
			if (_v.empty()) {
				_quando = a_quando;
			}
			_ultimo = a_agora;
			for (auto& f : _v) {
				if (f.faz == a_faz) {
					for (auto& [c, n] : f.coisas) {
						if (c == a_coisa) {
							n += a_soma ? 1 : 0;
							return;
						}
					}
					f.coisas.emplace_back(a_coisa, 1);
					return;
				}
			}
			_v.push_back({ a_faz, { { a_coisa, 1 } } });
		}
		// So a ultima vale: a arma que ele empunhou.
		void Troca(const std::string& a_faz, const std::string& a_coisa, const std::string& a_quando, std::uint64_t a_agora)
		{
			std::erase_if(_v, [&](const auto& f) { return f.faz == a_faz; });
			Poe(a_faz, a_coisa, a_quando, a_agora);
		}
		// Desfaz: vestiu de volta o que tinha acabado de tirar. true = havia o que desfazer.
		bool Tira(const std::string& a_faz, const std::string& a_coisa)
		{
			for (auto f = _v.begin(); f != _v.end(); ++f) {
				if (f->faz == a_faz && std::erase_if(f->coisas, [&](const auto& c) { return c.first == a_coisa; })) {
					if (f->coisas.empty()) {
						_v.erase(f);
					}
					return true;
				}
			}
			return false;
		}
		// Hora de virar anotacao: ficou quieto, ou ja nao cabe mais.
		bool Pronta(std::uint64_t a_agora, std::uint64_t a_quieto = 20000) const { return !_v.empty() && (a_agora - _ultimo >= a_quieto || Cheia()); }
		bool Vazia() const { return _v.empty(); }
		const std::string& Quando() const { return _quando; }
		void Esquece() { _v.clear(); }

		std::string Texto() const
		{
			bool cheia = false;
			return Texto(cheia);
		}

	private:
		bool Cheia() const
		{
			bool cheia = false;
			return Texto(cheia).size() > MAX - 80 || cheia;
		}
		std::string Texto(bool& a_cheia) const
		{
			std::string s;
			for (const auto& f : _v) {
				std::string t = f.faz;
				for (std::size_t i = 0; i < f.coisas.size(); ++i) {
					const auto& [c, n] = f.coisas[i];
					if (i && s.size() + t.size() + c.size() > MAX - 40) {
						t += " and others";
						a_cheia = true;
						break;
					}
					t += c.empty() ? "" : (i == 0 ? " " : i + 1 == f.coisas.size() ? " and " : ", ") + c;
					t += n > 1 ? " (x" + std::to_string(n) + ")" : "";
				}
				if (s.size() + t.size() > MAX) {
					a_cheia = true;
					break;
				}
				s += (s.empty() ? "What happened: " : "; ") + t;
			}
			return s;
		}

		struct Fato
		{
			std::string faz;
			std::vector<std::pair<std::string, int>> coisas;
		};
		std::vector<Fato> _v;
		std::string _quando;
		std::uint64_t _ultimo{ 0 };
	};

	// O que o jogador pode ligar e desligar no menu. De Criticos em diante sao os irreais: uma pessoa ali do lado nao teria como saber. Nascem desligados.
	enum Grupo : std::size_t
	{
		Rendicao,
		Feitos,
		Luta,
		Dia,
		Crime,
		Chegada,
		Sorte,
		Criticos,
		Nivel,
		Relacao,
		Lendario,
		Tampinhas,
		Colonia,
		Contas,
		GRUPOS
	};
	inline constexpr const char* OPCOES[GRUPOS]{ "bFatoRendicao", "bFatoFeitos", "bFatoLuta", "bFatoDia", "bFatoCrime", "bFatoLugares", "bFatoSorte", "bIrCritico", "bIrNivel", "bIrRelacao", "bIrLendario", "bIrTampinhas", "bIrColonia", "bIrContas" };
	constexpr bool Irreal(std::size_t a_g) { return a_g >= Criticos; }

	// O que o jogador pega do chao, de um movel ou de um corpo nunca vira anotacao. O gatilho do jogo ainda rende um comentario de vez em quando,
	// sem dizer qual foi o item: LootJunk, LootPrewarItem, LootEpicItem e LootCorpse.
	constexpr bool Pegou(std::string_view a_k) { return a_k.starts_with("cat_event_loot"); }

	// Os motivos de comentario que ja viram anotacao por outro caminho: anotar de novo so repetiria. GRUPOS = nenhum.
	constexpr std::size_t JaConta(std::string_view a_k)
	{
		struct Par { std::string_view k; std::size_t g; };
		constexpr Par t[]{
			{ "cat_event_hackcomputer_topic", Feitos }, { "cat_event_picklock_topic", Feitos }, { "cat_event_modarmor_topic", Feitos }, { "cat_event_modweapon_topic", Feitos }, { "cat_event_readskillbook_topic", Feitos },
			{ "cat_eatcorpse", Dia }, { "cat_event_enterpowerarmor_topic", Dia },
			{ "cat_event_murder_topic", Crime }, { "cat_event_stealpickpocket_topic", Crime }, { "cat_event_steal_topic", Crime },
			{ "combat over", Luta }, { "cat_event_healcompanion_topic", Dia }, { "cat_event_healdogmeant_topic", Dia }, { "cat_event_dogmeatbleedout_topic", Luta }, { "cat_event_triggermine_topic", Luta },
			{ "cat_event_companioncrippled_arm_topic", Luta }, { "cat_event_companioncrippled_head_topic", Luta }, { "cat_event_companioncrippled_leg_topic", Luta },
			{ "cat_event_playercrippled_arm_topic", Luta }, { "cat_event_playercrippled_head_topic", Luta }, { "cat_event_playercrippled_leg_topic", Luta },
		};
		for (const auto& p : t) {
			if (p.k == a_k) {
				return p.g;
			}
		}
		return GRUPOS;
	}

	// As contagens que o jogo faz enquanto acontece.
	struct Contagem
	{
		const char* nome;  // o id do jogo, em ingles em qualquer lingua
		Grupo grupo;
		const char* frase;
	};
	inline constexpr Contagem CONTAGENS[]{
		{ "Locks Picked", Feitos, "the player picked a lock" },
		{ "Computers Hacked", Feitos, "the player broke into a terminal" },
		{ "Mines Disarmed", Feitos, "the player disarmed a mine" },
		{ "Robots Disabled", Feitos, "the player got into a robot's controls" },
		{ "Weapons Disarmed", Feitos, "the player knocked the weapon out of an enemy's hands" },
		{ "Sneak Attacks", Feitos, "the player struck an enemy who never saw it coming" },
		{ "Sandman Kills", Feitos, "the player killed someone in their sleep" },
		{ "Paralyzing Punches", Feitos, "the player floored an enemy with a punch" },
		{ "Pants Exploded", Feitos, "the player slipped an explosive into somebody's pocket, and it went off" },
		{ "Cores Ejected", Feitos, "the player threw a fusion core out of their power armor, and it blew up" },
		{ "Mysterious Stranger Visits", Feitos, "a stranger in a trench coat stepped out of nowhere, shot at the enemy and was gone" },
		{ "Speech Successes", Feitos, "the player talked somebody round" },
		{ "Dungeons Cleared", Feitos, "the last of the enemies in this place were gone" },
		{ "Skill Books Read", Feitos, "the player read a magazine and learned something from it" },
		{ "Weapons Improved", Feitos, "the player improved a weapon" },
		{ "Armor Improved", Feitos, "the player improved a piece of armor" },
		{ "Robots Improved", Feitos, "the player rebuilt a robot" },
		{ "Objects Built", Feitos, "the player built something for a settlement" },
		{ "Items Scrapped", Feitos, "the player broke something down for parts" },
		{ "Supply Lines Created", Feitos, "the player set up a supply line between settlements" },
		{ "Workshops Unlocked", Feitos, "the player took charge of a settlement's workshop" },
		{ "Food Cooked", Dia, "the player cooked something" },
		{ "Chems Crafted", Dia, "the player mixed a chem" },
		{ "Nuka Cola Flavors Created", Dia, "the player mixed a new kind of Nuka-Cola" },
		{ "Food Eaten", Dia, "the player ate something" },
		{ "Stimpaks Taken", Dia, "the player used a stimpak on themselves" },
		{ "RadAway Taken", Dia, "the player took RadAway" },
		{ "Rad-X Taken", Dia, "the player took Rad-X" },
		{ "Corpses Eaten", Dia, "the player ate from a dead body" },
		{ "Intimidations", Rendicao, "the player stared an enemy down until they gave up" },
		{ "Animals Friended", Rendicao, "the player calmed a wild animal" },
		{ "Wasteland Whispers", Rendicao, "the player made a wild creature stand down" },
		{ "Pockets Picked", Crime, "the player picked somebody's pocket" },
		{ "Items Stolen", Crime, "the player stole something" },
		{ "Assaults", Crime, "the player attacked someone who was no enemy" },
		{ "Murders", Crime, "the player killed someone who had done nothing to deserve it" },
		{ "Critical Strikes", Criticos, "the player landed a critical hit" },
		{ "Legendary Enemies Killed", Lendario, "the player killed a legendary enemy" },
		{ "Grim Reaper Sprints", Sorte, "one kill, and the player was suddenly fresh again" },
		{ "Four Leaf Clovers", Criticos, "luck filled the player's critical meter" },
		{ "Ricochets", Sorte, "an enemy's bullet bounced back and killed them, by the player's luck" },
		{ "Grand Slams", Sorte, "the player knocked an enemy down with one great swing" },
		{ "Money Shots", Sorte, "a shot from the player's gun put money back in their pocket" },
		{ "Fits of Rage", Sorte, "the player went into a blood rage" },
	};
	inline const Contagem* Qual(const char* a_nome)
	{
		for (const auto& c : CONTAGENS) {
			if (a_nome && std::string_view(c.nome) == a_nome) {
				return &c;
			}
		}
		return nullptr;
	}
}
