#pragma once
// What happened near a companion since the last conversation, in few words: equal ones add up. Nothing of the game: tested in test.cpp.
#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace facts
{
	class Account
	{
	public:
		static constexpr std::size_t MAX = 420;  // letters of a note; the save cuts at 500

		// "the player killed" + "Raider". Without a_thing, the sentence is already complete. a_sum = counts the repetitions ("x3").
		void Put(const std::string& a_build, const std::string& a_thing, const std::string& a_when, std::uint64_t a_now, bool a_sum = true)
		{
			if (a_build.empty()) {
				return;
			}
			if (_v.empty()) {
				_when = a_when;
			}
			_lastOf = a_now;
			for (auto& f : _v) {
				if (f.build == a_build) {
					for (auto& [c, n] : f.things) {
						if (c == a_thing) {
							n += a_sum ? 1 : 0;
							return;
						}
					}
					f.things.emplace_back(a_thing, 1);
					return;
				}
			}
			_v.push_back({ a_build, { { a_thing, 1 } } });
		}
		// Only the last one counts: the weapon they drew.
		void Exchange(const std::string& a_build, const std::string& a_thing, const std::string& a_when, std::uint64_t a_now)
		{
			std::erase_if(_v, [&](const auto& f) { return f.build == a_build; });
			Put(a_build, a_thing, a_when, a_now);
		}
		// Undo: put back on what had just been taken off. true = there was something to undo.
		bool TakeOut(const std::string& a_build, const std::string& a_thing)
		{
			for (auto f = _v.begin(); f != _v.end(); ++f) {
				if (f->build == a_build && std::erase_if(f->things, [&](const auto& c) { return c.first == a_thing; })) {
					if (f->things.empty()) {
						_v.erase(f);
					}
					return true;
				}
			}
			return false;
		}
		// Time to become a note: it went quiet, or no more fits.
		bool ReadyOne(std::uint64_t a_now, std::uint64_t a_quiet = 20000) const { return !_v.empty() && (a_now - _lastOf >= a_quiet || FullOne()); }
		bool EmptyOne() const { return _v.empty(); }
		const std::string& When() const { return _when; }
		void Forget() { _v.clear(); }

		std::string Text() const
		{
			bool fullOne = false;
			return Text(fullOne);
		}

	private:
		bool FullOne() const
		{
			bool fullOne = false;
			return Text(fullOne).size() > MAX - 80 || fullOne;
		}
		std::string Text(bool& a_fullOne) const
		{
			std::string s;
			for (const auto& f : _v) {
				std::string t = f.build;
				for (std::size_t i = 0; i < f.things.size(); ++i) {
					const auto& [c, n] = f.things[i];
					if (i && s.size() + t.size() + c.size() > MAX - 40) {
						t += " and others";
						a_fullOne = true;
						break;
					}
					t += c.empty() ? "" : (i == 0 ? " " : i + 1 == f.things.size() ? " and " : ", ") + c;
					t += n > 1 ? " (x" + std::to_string(n) + ")" : "";
				}
				if (s.size() + t.size() > MAX) {
					a_fullOne = true;
					break;
				}
				s += (s.empty() ? "What happened: " : "; ") + t;
			}
			return s;
		}

		struct Fact
		{
			std::string build;
			std::vector<std::pair<std::string, int>> things;
		};
		std::vector<Fact> _v;
		std::string _when;
		std::uint64_t _lastOf{ 0 };
	};

	// What the player can turn on and off in the menu. From CRITICALS on are the unreal ones: a person standing there would have no way of knowing. They start off.
	enum Group : std::size_t
	{
		Surrender,
		DeedsDone,
		Fight,
		Day,
		Crime,
		Arrival,
		Luck,
		Criticals,
		LevelOf,
		Relation,
		Legendary,
		Caps,
		Settlement,
		Counts,
		GROUPS
	};
	inline constexpr const char* OPTIONS[GROUPS]{ "bFactSurrender", "bFactDeeds", "bFactFight", "bFactDay", "bFactCrime", "bFactPlaces", "bFactLuck", "bUnrealCritical", "bUnrealLevel", "bUnrealRelation", "bUnrealLegendary", "bUnrealCaps", "bUnrealSettlement", "bUnrealCounts" };
	constexpr bool Unreal(std::size_t a_g) { return a_g >= Criticals; }

	// What the player picks up from the floor, a piece of furniture or a body never becomes a note. The game's trigger still yields a remark now and then,
	// without saying which item it was: LootJunk, LootPrewarItem, LootEpicItem and LootCorpse.
	constexpr bool PickedUp(std::string_view a_k) { return a_k.starts_with("cat_event_loot"); }

	// The reasons for a remark that already become a note some other way: noting them again would only repeat. GROUPS = none.
	constexpr std::size_t AlreadyCounts(std::string_view a_k)
	{
		struct PairOf { std::string_view k; std::size_t g; };
		constexpr PairOf t[]{
			{ "cat_event_hackcomputer_topic", DeedsDone }, { "cat_event_picklock_topic", DeedsDone }, { "cat_event_modarmor_topic", DeedsDone }, { "cat_event_modweapon_topic", DeedsDone }, { "cat_event_readskillbook_topic", DeedsDone },
			{ "cat_eatcorpse", Day }, { "cat_event_enterpowerarmor_topic", Day },
			{ "cat_event_murder_topic", Crime }, { "cat_event_stealpickpocket_topic", Crime }, { "cat_event_steal_topic", Crime },
			{ "combat over", Fight }, { "cat_event_healcompanion_topic", Day }, { "cat_event_healdogmeant_topic", Day }, { "cat_event_dogmeatbleedout_topic", Fight }, { "cat_event_triggermine_topic", Fight },
			{ "cat_event_companioncrippled_arm_topic", Fight }, { "cat_event_companioncrippled_head_topic", Fight }, { "cat_event_companioncrippled_leg_topic", Fight },
			{ "cat_event_playercrippled_arm_topic", Fight }, { "cat_event_playercrippled_head_topic", Fight }, { "cat_event_playercrippled_leg_topic", Fight },
		};
		for (const auto& p : t) {
			if (p.k == a_k) {
				return p.g;
			}
		}
		return GROUPS;
	}

	// The counts the game keeps as things happen.
	struct Tally
	{
		const char* name;  // the game's id, in English in any language
		Group group;
		const char* sentence;
	};
	inline constexpr Tally TALLIES[]{
		{ "Locks Picked", DeedsDone, "the player picked a lock" },
		{ "Computers Hacked", DeedsDone, "the player broke into a terminal" },
		{ "Mines Disarmed", DeedsDone, "the player disarmed a mine" },
		{ "Robots Disabled", DeedsDone, "the player got into a robot's controls" },
		{ "Weapons Disarmed", DeedsDone, "the player knocked the weapon out of an enemy's hands" },
		{ "Sneak Attacks", DeedsDone, "the player struck an enemy who never saw it coming" },
		{ "Sandman Kills", DeedsDone, "the player killed someone in their sleep" },
		{ "Paralyzing Punches", DeedsDone, "the player floored an enemy with a punch" },
		{ "Pants Exploded", DeedsDone, "the player slipped an explosive into somebody's pocket, and it went off" },
		{ "Cores Ejected", DeedsDone, "the player threw a fusion core out of their power armor, and it blew up" },
		{ "Mysterious Stranger Visits", DeedsDone, "a stranger in a trench coat stepped out of nowhere, shot at the enemy and was gone" },
		{ "Speech Successes", DeedsDone, "the player talked somebody round" },
		{ "Dungeons Cleared", DeedsDone, "the last of the enemies in this place were gone" },
		{ "Skill Books Read", DeedsDone, "the player read a magazine and learned something from it" },
		{ "Weapons Improved", DeedsDone, "the player improved a weapon" },
		{ "Armor Improved", DeedsDone, "the player improved a piece of armor" },
		{ "Robots Improved", DeedsDone, "the player rebuilt a robot" },
		{ "Objects Built", DeedsDone, "the player built something for a settlement" },
		{ "Items Scrapped", DeedsDone, "the player broke something down for parts" },
		{ "Supply Lines Created", DeedsDone, "the player set up a supply line between settlements" },
		{ "Workshops Unlocked", DeedsDone, "the player took charge of a settlement's workshop" },
		{ "Food Cooked", Day, "the player cooked something" },
		{ "Chems Crafted", Day, "the player mixed a chem" },
		{ "Nuka Cola Flavors Created", Day, "the player mixed a new kind of Nuka-Cola" },
		{ "Food Eaten", Day, "the player ate something" },
		{ "Stimpaks Taken", Day, "the player used a stimpak on themselves" },
		{ "RadAway Taken", Day, "the player took RadAway" },
		{ "Rad-X Taken", Day, "the player took Rad-X" },
		{ "Corpses Eaten", Day, "the player ate from a dead body" },
		{ "Intimidations", Surrender, "the player stared an enemy down until they gave up" },
		{ "Animals Friended", Surrender, "the player calmed a wild animal" },
		{ "Wasteland Whispers", Surrender, "the player made a wild creature stand down" },
		{ "Pockets Picked", Crime, "the player picked somebody's pocket" },
		{ "Items Stolen", Crime, "the player stole something" },
		{ "Assaults", Crime, "the player attacked someone who was no enemy" },
		{ "Murders", Crime, "the player killed someone who had done nothing to deserve it" },
		{ "Critical Strikes", Criticals, "the player landed a critical hit" },
		{ "Legendary Enemies Killed", Legendary, "the player killed a legendary enemy" },
		{ "Grim Reaper Sprints", Luck, "one kill, and the player was suddenly fresh again" },
		{ "Four Leaf Clovers", Criticals, "luck filled the player's critical meter" },
		{ "Ricochets", Luck, "an enemy's bullet bounced back and killed them, by the player's luck" },
		{ "Grand Slams", Luck, "the player knocked an enemy down with one great swing" },
		{ "Money Shots", Luck, "a shot from the player's gun put money back in their pocket" },
		{ "Fits of Rage", Luck, "the player went into a blood rage" },
	};
	inline const Tally* Which(const char* a_called)
	{
		for (const auto& c : TALLIES) {
			if (a_called && std::string_view(c.name) == a_called) {
				return &c;
			}
		}
		return nullptr;
	}
}
