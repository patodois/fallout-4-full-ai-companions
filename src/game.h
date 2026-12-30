#pragma once
// What the AI Companion Framework does not know about Fallout 4, told to it through the link (docs/PROTOCOL.md of the Framework). Without the game: tested outside it.
#include <Windows.h>

#include <string>

#include "common/protocol.h"
#include "words.h"

namespace game
{
	// Everything the game accepts as <do:X>, in the order the model reads it. Several depend on the menu and on the body.
	inline std::string Actions(bool a_reach, bool a_armor, bool a_settlement, bool a_handOver = false, bool a_apply = false, bool a_grenade = false, bool a_cook = false, bool a_lock = false, bool a_terminal = false, bool a_join = true)
	{
		return std::string("follow, wait, stay close, stay near, stay far (how far you walk from the player), attack {N}, stop fighting, take {N}, open {N} (also use or search), "
		                   "trade (shows what you carry), give (hands over what the [Situation] says is ready), ") +
		       (a_join ? "join (become the player's travelling companion, when you are not one and agree to go somewhere with them), " : "") +
		       "leave (stop travelling together and go home)" +
		       (a_lock ? ", unlock {N} (pick its lock)" : "") +
		       (a_terminal ? ", hack {N} (break into a locked terminal)" : "") +
		       (a_handOver ? ", give {X} (hands the player something the [Situation] says you carry; {X} is its name, after the amount if more than one)" : "") +
		       (a_apply ? ", apply {X} (uses one of the aid items you carry on the player, at once; {X} is its name)" : "") +
		       (a_grenade ? ", throw {X} at {N} (one of the grenades you carry; {X} is its name)" : "") +
		       (a_cook ? ", cook {X} (one of the dishes the [Situation] says you can cook; you do it and bring it to the player)" : "") +
		       (a_reach ? ", catch up (you are stuck or were left behind: find another way round to the player)" : "") +
		       (a_armor ? ", wear {N} (climb into an empty power armor), get out (climb out of your power armor)" : "") +
		       (a_settlement ? ", leave settlement (stop travelling together and go live in a settlement; the tag opens the player's list of settlements, so do not ask which one)" : "");
	}
	// What a dog learns to obey.
	inline std::string AnimalActions(bool a_reach)
	{
		return std::string("follow (come along), wait (stay, sit), stay close, stay near, stay far, attack {N}, stop fighting, take {N} (fetch it), trade (lets the player reach what you carry), leave (go home)") +
		       (a_reach ? ", catch up (you were left behind: find a way round to the player)" : "");
	}
	inline std::string ActionNotes(bool a_join = true)
	{
		return std::string("Stopping or holding a place is wait; moving on or coming over to the player is follow; ") + (a_join ? "setting out together when you are not travelling with them is join; " : "") +
		       "distance is how much room they want; ending your journey together is leave. When you obey, put the tag first, before any word.";
	}
	// Ends the sentence "You are not travelling with the player at the moment".
	constexpr const char* TAKES_JOIN = ". Being asked along is an order to join.";

	// What does not change until the game closes. The words of each language were counted in the texts of the game itself (words.h).
	inline std::string OfWorld()
	{
		std::string s =
			"World.name=Fallout 4\n"
			"World.feelings=nice, mean, generous, selfish, peaceful, violent\n"
			"World.languageNote=If you say \"sir\" or \"mum\", use the word this language has for it.\n"
			"World.pictureNote=It shows plain colours without light, shadow, glass or fire, so do not judge how bright the place is by it. Land that is very far away is missing and looks like sky.\n"
			// Measured with nine characters. Who leads the Institute was given away in 12 answers of 162 without it and in none with it; other secrets
			// of the story in 24 of 237 and in 6. It opens with "Until your notes...", or some deny what the player has already told them.
			// Whoever is from the Institute does not get it: knowsSecrets=yes in companion.ini.
			"World.nobodyKnows=Until your notes or the conversation say more, the Institute is a mystery to everyone in the Commonwealth, and to you: you have heard no name for its leader, and no word of where it is or how its people come and go. Anyone else you have not met is a stranger to you, unless the whole Commonwealth talks about them.\n"
			"World.memoryExample=The player is looking for a son named Shaun. || they took my son Shaun from the vault\n";
		const auto u8 = [](const wchar_t* a_t) {
			const int n = WideCharToMultiByte(CP_UTF8, 0, a_t, -1, nullptr, 0, nullptr, nullptr);
			std::string r(static_cast<std::size_t>(n > 0 ? n : 1), '\0');
			WideCharToMultiByte(CP_UTF8, 0, a_t, -1, r.data(), n, nullptr, nullptr);
			r.pop_back();
			return r;
		};
		for (const auto& c : language::COMMON) {
			s += "Words." + u8(c.code) + "=" + u8(c.words) + "\n";
		}
		return s;
	}

	inline channel::Packet Hello() { return { channel::kHello, channel::VERSION, "Full AI Companions for Fallout 4", OfWorld() }; }
}
