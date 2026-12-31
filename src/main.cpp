// Full AI Companions: a key opens the text box; what the player writes goes to the AI Companion Framework, a separate program
// that runs beside it, and the sentences that come back are said by the companion, one after the other, with a subtitle.
// No character lives here: whoever talks comes from the folders in companions (companion.h).
// The sound goes to a file that already exists in the mod (slot0..7.wav): the game only finds by name what was there when it opened.
// Addresses: Fallout 4 1.10.163.
#define NOMINMAX
#include <Windows.h>
#include <Xinput.h>
#include <shlobj.h>

#include "companion.h"
#include "common/protocol.h"
#include "happenings.h"
#include "talk_box.h"
#include "called.h"
#include "question.h"
#include "photo.h"
#include "after.h"
#include "approach.h"
#include "remarks.h"
#include "controller.h"
#include "body.h"
#include "world.h"
#include "sound.h"
#include "taste.h"
#include "lips.h"
#include "recordings.h"
#include "hands.h"
#include "option.h"
#include "radio.h"
#include "trail.h"
#include "game.h"
#include "util.h"
#include "xwm.h"

#include <chrono>
#include <cmath>
#include <deque>
#include <map>
#include <mutex>
#include <random>
#include <source_location>
#include <thread>

namespace
{
	namespace fs = std::filesystem;

	constexpr auto MOD = "FullAICompanions";
	constexpr int SLOTS = 8;
	constexpr int WHOLE = 2;  // the last ones are for sound that is already whole; the others always hold a file of the same size, since the game may remember the first one

	struct GameSound
	{
		std::uint32_t id{ 0xFFFFFFFF };
		bool right{ false };
		std::uint8_t stateOf{ 0 };
	};

	// Runs a_f on the game's main thread and writes down the times it took long enough to be felt as a hitch.
	template <class F>
	void OnGameThread(F a_f, std::source_location a_where = std::source_location::current())
	{
		F4SE::GetTaskInterface()->AddTask([f = std::move(a_f), line = a_where.line()]() mutable {
			const auto start = std::chrono::steady_clock::now();
			f();
			if (const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); ms >= 3.0) {
				logger::info("slow on the game's thread: {:.1f} ms, main.cpp line {}", ms, line);
			}
		});
	}

	struct Preferences
	{
		bool active{ true };
		bool subtitle{ true };
		bool notices{ true };
		bool loading{ true };  // says when the voice is being loaded and when it is ready
		float volume{ 1.0F };
		float pauses{ 0.35F };
		int keyCode{ 'K' };
		bool actions{ true };
		bool affinity{ true };
		int controller{ 7 };  // 0 = off, 1 to 4 = View+A/B/X/Y, 5 = hold R3, 6 = L3 standing still, 7 = A twice
		bool operator==(const Preferences&) const = default;
	};

	fs::path g_dataFolder;
	Preferences g_settings;  // only the key thread touches it
	std::atomic<std::uint32_t> g_listenTo{ 0 };    // same, for the microphone
	std::atomic<std::uint32_t> g_openMic{ 0 };  // number of the open listening; 0 = closed
	std::atomic<std::uint64_t> g_openMicRetry{ 0 };
	std::atomic<char> g_order{ 0 };              // of the microphone: null = listening; '0' I am done; 'x' never mind; 'n' the program already finished
	std::atomic<std::uint32_t> g_turn{ 0 };       // conversation in progress; whatever arrives from another is thrown away
	std::atomic<std::uint64_t> g_busy{ 0 };   // until when our line is playing
	std::atomic<std::uint64_t> g_subtitle{ 0 };   // when to hide the subtitle; 0 = there is none

	struct InTheGame
	{
		Companion c;
		std::uint32_t form{ 0 };  // full number in this load order
	};
	std::vector<InTheGame> g_everyone;        // filled in once, before the threads start
	std::array<std::atomic<bool>, 256> g_turnedOff{};  // in the menu, one by one: this one goes back to being only the game's character
	std::atomic<int> g_whom{ -1 };      // who the player is talking to

	struct ReadyOne
	{
		std::uint32_t id;
		std::string text;
		util::Wav sound;
		std::uint64_t since;
		std::vector<std::pair<std::string, float>> gestures{};  // what to do and at what point of the line, from 0 to 1
		std::shared_ptr<stream::Speech> come{};                // the voice is still arriving, already with pauses and volume
		bool readyNow{ false };                                 // the sound already went through pauses and volume
		bool goingOn{ false };                                  // the rest of a line that already started in another file
	};
	struct Marked
	{
		std::uint64_t when;
		std::uint32_t id;
		std::string whatIs;
		float where{ -1.0F };  // point of the line that is playing, to set the time once its length is known
	};
	std::mutex g_scheduleGuard;
	std::vector<Marked> g_schedule;             // gestures with a set time
	std::atomic<bool> g_body{ true };         // on in the MCM
	std::atomic<bool> g_face{ false };        // the expression was changed and has to go back
	std::mutex g_queueGuard;
	std::deque<ReadyOne> g_queueOf;
	std::atomic<int> g_answer{ 0 };  // of the last attempt to talk: 0 = waiting, 1 = talked, 2 = try again, 3 = give up
	std::atomic<bool> g_inGame{ false };
	std::atomic<bool> g_chunks{ true };      // in the MCM: the voice starts before it is whole
	std::atomic<bool> g_noChunks{ false };  // this game did not allow it: until it closes, only whole sentences
	std::mutex g_paceGuard;
	stream::Pace g_pace;
	std::atomic<bool> g_trailOn{ true };
	std::atomic<float> g_trailEvery{ 2.0F };
	std::atomic<int> g_trailCount{ 5 };
	std::atomic<int> g_unnamedAnswered{ 50 };  // out of every 100 sentences the open microphone hears with no name in them, how many go to the model
	std::atomic<int> g_remarkKept{ 40 };  // out of every 100 reasons, how many they just keep to themselves
	std::atomic<bool> g_remark{ true }, g_stare{ true }, g_fromPlayer{ false };
	std::atomic<bool> g_idiot{ true }, g_intonation{ true };
	std::atomic<std::uint64_t> g_remarkPause{ 15000 };
	std::atomic<std::uint64_t> g_stareMs{ 6000 }, g_starePause{ 180000 };
	std::atomic<std::uint32_t> g_remarking{ 0 };   // the id of the remark in progress; 0 = none
	std::atomic<std::uint64_t> g_remarkingSince{ 0 };
	std::atomic<std::uint64_t> g_waiting{ 0 };    // when the last line or remark still without a complete answer was sent
	void Failed(std::uint32_t a_id);
	std::atomic<bool> g_actions{ true }, g_affinity{ true }, g_hear{ true }, g_store{ true };
	std::atomic<std::uint16_t> g_pairOf{ 0 };       // button that goes with View; 0 = shortcut off
	std::atomic<bool> g_fromController{ false };     // the pair was pressed and has not been served yet
	std::atomic<bool> g_fightMarks{ true }, g_fitDanger{ true };  // [Combat started] in what they heard; and speaking to fit the alert level
	std::atomic<bool> g_askAgain{ true };              // a question left in silence brings them back
	std::atomic<std::uint64_t> g_silenceMs{ 8000 };
	std::atomic<int> g_afterTalk{ 50 };                // out of every 100 talks of the player with somebody else, how many bring a remark
	std::atomic<int> g_playerChose{ 0 }, g_theyAnswered{ 0 };  // lines of the game's own conversations, since the game opened
	std::atomic<bool> g_option{ true }, g_notInFight{ true }, g_come{ true }, g_askJoin{ true }, g_joinAtOnce{ false };
	Meeting g_meeting;                         // only the main thread touches it

	std::uintptr_t RVA(std::uintptr_t a_r) { return REL::Module::get().base() + a_r; }

	// ------------------------------------------------------------ memory tied to the save
	// The text lives in Documents; the save keeps only the session and the number of the last item each companion remembers.
	std::mutex g_memoryGuard;
	std::string g_session;                            // empty = this session has no memory yet
	std::map<std::string, std::uint32_t> g_remember;
	std::map<std::string, util::Heard> g_heard;     // what each one heard that has not entered a conversation yet
	std::atomic<std::uint32_t> g_loadId{ 1 };          // changes with every save loaded: what arrives from before is thrown away

	// How much of the context each one uses, as the program beside says. Shown in the menu, under the setting.
	struct Use
	{
		int tokens{ 0 }, limit{ 0 };
		bool measured{ false };
	};
	std::map<std::string, Use> g_use;                 // same lock
	std::string g_useAsked;                           // UI thread and main thread: under the same lock

	void ForgetEverything()
	{
		std::scoped_lock l(g_memoryGuard);
		g_use.clear();
		g_useAsked.clear();
		++g_loadId;
		g_session.clear();
		g_remember.clear();
		g_heard.clear();
		std::scoped_lock g(world::g_firstGuard);
		world::g_firstGiven.clear();
	}

	std::vector<facts::Account> g_facts;  // one per companion, in the order of g_everyone; main thread only
	void NoteFacts(bool a_everything);

	void F4SEAPI OnSave(const F4SE::SerializationInterface* a_s)
	{
		NoteFacts(true);
		{
			std::scoped_lock l(world::g_firstGuard);
			const std::vector<std::uint32_t> v(world::g_firstGiven.begin(), world::g_firstGiven.end());
			if (!v.empty() && !a_s->WriteRecord('GIFT', 1, v.data(), static_cast<std::uint32_t>(v.size() * sizeof(v[0])))) {
				logger::error("gifts: could not keep them in the save");
			}
		}
		std::scoped_lock l(g_memoryGuard);
		if (const auto o = util::WriteHeard(g_heard); !o.empty() && !a_s->WriteRecord('OUVI', 1, o.data(), static_cast<std::uint32_t>(o.size()))) {
			logger::error("heard: could not keep it in the save");
		}
		if (g_session.empty()) {
			return;
		}
		std::string t = g_session + "\n";
		for (const auto& [whom, item] : g_remember) {
			t += whom + "=" + std::to_string(item) + "\n";
		}
		if (!a_s->WriteRecord('MEMO', 1, t.data(), static_cast<std::uint32_t>(t.size()))) {
			logger::error("memory: could not keep it in the save");
		}
	}

	void F4SEAPI OnLoad(const F4SE::SerializationInterface* a_s)
	{
		std::uint32_t kind = 0, version = 0, n = 0;
		while (a_s->GetNextRecordInfo(kind, version, n)) {
			if (kind == 'GIFT' && version == 1 && n && n <= 4096 && n % 4 == 0) {
				std::vector<std::uint32_t> v(n / 4);
				v.resize(a_s->ReadRecordData(v.data(), n) / 4);
				std::scoped_lock l(world::g_firstGuard);
				for (const auto f : v) {
					if (const auto now = a_s->ResolveFormID(f)) {  // the order of the plugins may have changed
						world::g_firstGiven.insert(*now);
					}
				}
				continue;
			}
			if ((kind != 'MEMO' && kind != 'OUVI') || version != 1 || !n || n > 512 * 1024) {
				continue;
			}
			std::string t(n, '\0');
			t.resize(a_s->ReadRecordData(t.data(), n));
			if (kind == 'OUVI') {
				std::scoped_lock l(g_memoryGuard);
				g_heard = util::ReadHeard(t);
				continue;
			}
			std::string session;
			std::map<std::string, std::uint32_t> remember;
			if (!util::ReadSave(t, session, remember)) {
				logger::warn("memory: the record in the save is no good");
				continue;
			}
			std::scoped_lock l(g_memoryGuard);
			g_session = std::move(session);
			g_remember = std::move(remember);
			logger::info("memory: session {}, {} companions", g_session, g_remember.size());
		}
	}

	void F4SEAPI OnClear(const F4SE::SerializationInterface*) { ForgetEverything(); }

	// "load \t session \t item": the session gets a name at the first conversation.
	std::string MemoryOf(const std::string& a_whom, std::string_view a_playerId)
	{
		std::scoped_lock l(g_memoryGuard);
		if (g_session.empty()) {
			std::random_device r;
			g_session = util::SessionName(a_playerId, r());
		}
		const auto i = g_remember.find(a_whom);
		return std::to_string(g_loadId.load()) + "\t" + g_session + "\t" + std::to_string(i == g_remember.end() ? 0 : i->second);
	}

	// ------------------------------------------------------------ settings (MCM)
	// A text of the menu; what the player changed counts more than the default.
	std::string MenuValue(const char* a_k, const char* a_d = "")
	{
		for (const auto& f : { g_dataFolder / "MCM" / "Settings" / "FullAICompanions.ini", g_dataFolder / "MCM" / "Config" / MOD / "settings.ini" }) {
			char b[512]{};
			GetPrivateProfileStringA("General", a_k, "", b, sizeof(b), f.string().c_str());
			std::string s(b);
			std::erase_if(s, [](unsigned char c) { return c < 0x20 || c == '"'; });
			while (!s.empty() && s.back() == ' ') {
				s.pop_back();
			}
			if (!s.empty()) {
				return s;
			}
		}
		return a_d;
	}

	constexpr int PLAN = 7;  // in the list of the menu: the player's ChatGPT plan, instead of a key
	bool UsesPlan() { return std::atoi(MenuValue("iService", "0").c_str()) == PLAN; }

	// Service chosen in the menu: address and model.
	std::pair<std::string, std::string> Service()
	{
		constexpr std::pair<const char*, const char*> everyone[]{
			{ "https://api.deepseek.com/chat/completions", "deepseek-flash" },
			{ "https://openrouter.ai/api/v1/chat/completions", "openrouter/auto" },
			{ "http://127.0.0.1:11434/v1/chat/completions", "" },  // Ollama
			{ "http://127.0.0.1:1234/v1/chat/completions", "" },   // LM Studio
			{ nullptr, "" },                                        // the address typed by hand
			{ "https://api.openai.com/v1/responses", "gpt-6-luna" },
			{ "https://api.anthropic.com/v1/messages", "claude-haiku-5-5" },
			{ "https://api.openai.com/v1/responses", "auto" },      // PLAN: the program chooses among those the account has
		};
		const int n = std::atoi(MenuValue("iService", "0").c_str());
		const bool mine = n < 0 || n >= static_cast<int>(std::size(everyone)) || !everyone[n].first;
		const auto model = MenuValue("sModel");
		return { mine ? MenuValue("sAddress") : everyone[n].first, !model.empty() ? model : mine ? "" : everyone[n].second };
	}

	std::string Transcription()
	{
		constexpr const char* whom[]{ "best", "fluid_speech", "cohere_asr2", "windows" };
		const auto n = static_cast<std::size_t>(std::atoi(MenuValue("iSpeechModel", "0").c_str()));
		const auto words = (g_dataFolder / "F4SE" / "Plugins" / MOD / "everyday-words.txt").u8string();
		return "\nMicrophone.enabled="s + (MenuValue("bMicrophone", "0") == "1" ? "1" : "0") + "\nMicrophone.engine=" + whom[n < std::size(whom) ? n : 0] + "\nMicrophone.words=" + std::string(words.begin(), words.end()) + "\nMicrophone.device=" + (MenuValue("iSpeechDevice", "0") == "1" ? "gpu" : "cpu") +
		       "\nMicrophone.tone=" + (std::array{ "off", "gpu", "cpu" })[static_cast<std::size_t>(std::clamp(std::atoi(MenuValue("iTone", "1").c_str()), 0, 2))] +
		       "\nMicrophone.silence=" + (MenuValue("bSilence", "1") == "0" ? "0" : MenuValue("fSilence", "1.5")) + "\nMicrophone.giveUp=" + MenuValue("fGiveUp", "8") + "\nMicrophone.longest=" + MenuValue("fLongestLine", "30") + "\nMicrophone.sensitivity=" + MenuValue("fSensitivity", "5");
	}

	// What the program needs to know from the menu. The key never passes through here.
	RE::Actor* Actor(int a_i);
	bool Speech(int a_i);
	bool KnowsSecrets(int a_i);
	std::atomic<bool> g_tastes{ true };        // in the MCM
	std::atomic<std::uint64_t> g_felt{ 0 };  // when we ourselves send a feeling to the game: that one was already talked about
	std::atomic<int> g_dressed{ 0 };  // who the conversation or the remark that is starting is with
	std::atomic<bool> g_lockables{ true };  // in the MCM
	lockOf::Knows Unlock(int a_i);
	std::string ProgramSettings()
	{
		const auto [url, model] = Service();
		const auto turnOn = [](const char* k) { return MenuValue(k, "1") == "0" ? "0" : "1"; };
		const auto number = [](const char* k, int d) { return std::to_string(std::max(1, static_cast<int>(std::atof(MenuValue(k, std::to_string(d).c_str()).c_str())))); };
		const int ofThis = g_dressed;  // whose body and orders these are
		const bool speech = Speech(ofThis);
		const auto knows = Unlock(ofThis);
		const bool ofJoin = turnOn("bAskToJoin")[0] == '1';
		// In the order of the menu. Empty = the player's.
		constexpr const char* LANGUAGES[]{ "", "English", "Brazilian Portuguese", "Spanish", "French", "German", "Italian", "Polish", "Russian", "Simplified Chinese", "Japanese", "Korean" };
		const auto l = static_cast<std::size_t>(std::atoi(MenuValue("iLanguage", "0").c_str()));
		return "Model.kind="s + (UsesPlan() ? "chatgpt" : "chat") + "\nModel.url=" + url + "\nModel.model=" + model + "\nModel.language=" + LANGUAGES[l < std::size(LANGUAGES) ? l : 0] + "\nLimits.perMinute=" + number("fPerMinute", 12) + "\nLimits.perSession=" + number("fPerSession", 300) + "\nModel.costLog=" + turnOn("bCostLog") +
		       "\nModel.temperature=" + MenuValue("fModelTemperature", "1.0") + "\nGame.actions=" + turnOn("bActions") + "\nBody.speech=" + (speech ? "1" : "0") + "\nGame.actionList=" + (speech ? game::Actions(turnOn("bCatchUp")[0] == '1', world::FitsPowerArmor(Actor(ofThis)), turnOn("bDestination")[0] == '1', hands::g_handOver, hands::g_apply, hands::g_grenade, hands::g_cook, knows.enabled && knows.locks, knows.enabled && knows.terminals, ofJoin) : game::AnimalActions(turnOn("bCatchUp")[0] == '1')) + "\nGame.actionNotes=" + game::ActionNotes(ofJoin) + (speech ? " " + lockOf::RemarkNote(knows) : ""s) + "\nGame.sight=" + turnOn("bSight") + "\nGame.feelings=" + turnOn("bAffinity") + "\nGame.nobodyKnows=" + (KnowsSecrets(ofThis) ? "0" : turnOn("bSecrets")) + "\nMemory.enabled=" + turnOn("bMemory") + "\nMemory.aboutPlayer=" + turnOn("bAboutPlayer") + "\nGame.mirror=" + turnOn("bMirror") + "\nGame.lookAround=" + turnOn("bLookAround") + "\nModel.shortReplies=" + turnOn("bShortReplies") + "\nBody.expect=" + turnOn("bAskAgain") + Transcription() + "\nVoice.device=" + (MenuValue("iVoiceDevice", "0") == "1" ? "cpu" : "gpu") + "\nVoice.gpu=" + MenuValue("iCardPriority", "0") + "\nModel.context=" + number("fContext", 8000) + "\nVoice.maxSeconds=" + number("fAnswerSeconds", 60) + "\nVoice.temperature=" + MenuValue("fTemperature", "1.8") + "\nVoice.stream=" + (g_noChunks ? "0" : turnOn("bStream")) +
		       (turnOn("bGestures")[0] == '1' ? "\nBody.look=1" + (turnOn("bCome")[0] == '1' ? "\nBody.come=1"s : ""s) + Body::List() : "\nBody.look=0") + Body::Voice() + "\n";
	}

	extern std::atomic<bool> g_list;
	std::atomic<bool> g_standingOnes{ false };  // whoever does not travel with the player also makes remarks alone
	std::atomic<bool> g_answerToName{ false }, g_hearEverything{ false };  // listening without the button
	void ReadPreferences()
	{
		// What the player changes goes to Settings; the defaults stay in Config.
		const auto chosen = (g_dataFolder / "MCM" / "Settings" / "FullAICompanions.ini").string();
		const auto standard = (g_dataFolder / "MCM" / "Config" / MOD / "settings.ini").string();
		const auto read = [&](const char* k, float d) {
			for (const auto* f : { &chosen, &standard }) {
				char b[32]{};
				GetPrivateProfileStringA("General", k, "", b, sizeof(b), f->c_str());
				if (b[0]) {
					return static_cast<float>(std::atof(b));
				}
			}
			return d;
		};
		Preferences a;
		a.active = read("bActive", 1) != 0;
		a.subtitle = read("bSubtitle", 1) != 0;
		a.notices = read("bNotices", 1) != 0;
		a.loading = read("bLoading", 1) != 0;
		a.actions = read("bActions", 1) != 0;
		a.affinity = read("bAffinity", 1) != 0;
		a.volume = std::clamp(read("fVolume", 100), 0.0F, 200.0F) / 100.0F;
		a.pauses = std::clamp(read("fPauses", 35), 0.0F, 100.0F) / 100.0F;
		a.controller = std::clamp(static_cast<int>(read("iController", 7)), 0, 7);
		if (const auto j = util::Read(g_dataFolder / "MCM" / "Settings" / "Keybinds.json")) {
			a.keyCode = util::KeyCode(*j, MOD, "talk").value_or(a.keyCode);
		}
		if (!(a == g_settings)) {
			logger::info("settings: active={} subtitle={} volume={:.0f}% pauses={:.0f}% key={} controller={}", a.active, a.subtitle, a.volume * 100, a.pauses * 100, a.keyCode, a.controller);
			g_settings = a;
		}
		constexpr std::uint16_t pairs[]{ 0, XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B, XINPUT_GAMEPAD_X, XINPUT_GAMEPAD_Y, XINPUT_GAMEPAD_RIGHT_THUMB, XINPUT_GAMEPAD_LEFT_THUMB, Shortcut::DOUBLE_TAP };
		g_actions = a.actions;
		g_answerToName = a.active && read("bMicrophone", 0) != 0 && read("bAnswerToName", 0) != 0;
		g_hearEverything = a.active && read("bMicrophone", 0) != 0 && read("bHearEverything", 0) != 0;
		g_unnamedAnswered = static_cast<int>(std::clamp(read("fUnnamedAnswered", 50), 0.0F, 100.0F));
		g_affinity = a.affinity;
		g_hear = a.active && read("bHearGame", 1) != 0;
		g_store = read("bMemory", 1) != 0;
		g_option = a.active && read("bTalkOption", 1) != 0;
		g_notInFight = read("bHideTalkInCombat", 1) != 0;
		g_come = read("bCome", 1) != 0;
		g_meeting.stop = read("bStopToTalk", 1) != 0;
		g_askJoin = read("bAskToJoin", 1) != 0;
		g_askAgain = read("bAskAgain", 1) != 0;
		g_fightMarks = read("bFightMarks", 1) != 0;
		g_fitDanger = read("bFitDanger", 1) != 0;
		g_afterTalk = static_cast<int>(std::clamp(read("fAfterTalk", 50), 0.0F, 100.0F));
		g_silenceMs = static_cast<std::uint64_t>(std::clamp(read("fAskAgainAfter", 8), 5.0F, 120.0F) * 1000.0F);
		world::g_mayJoin = g_askJoin && g_actions;
		g_joinAtOnce = read("bJoinWithoutAsking", 0) != 0;
		g_list = read("iShortcutWho", 0) != 0;
		g_standingOnes = read("bStandingOnes", 0) != 0;
		g_body = read("bGestures", 1) != 0;
		g_chunks = read("bStream", 1) != 0;
		lips::g_on = read("bLipSync", 1) != 0;
		g_lockables = read("bLocks", 1) != 0;
		g_remark = a.active && read("bRemarks", 1) != 0;
		remarks::g_places = read("bRemarkPlaces", 1) != 0;
		remarks::g_deeds = read("bRemarkDeeds", 1) != 0;
		remarks::g_idleness = read("bRemarkIdle", 1) != 0;
		g_tastes = read("bRemarkAffinity", 1) != 0;
		remarks::g_fights = read("bRemarkFights", 1) != 0;
		g_remarkKept = static_cast<int>(std::clamp(read("fRemarkKept", 40), 0.0F, 100.0F));
		g_remarkPause = static_cast<std::uint64_t>(std::clamp(read("fRemarkPause", 15), 0.0F, 600.0F) * 1000.0F);
		g_intonation = read("bIntonation", 1) != 0;
		g_idiot = read("bIdiotSavant", 1) != 0;
		world::g_journal = read("bJournal", 1) != 0;
		for (std::size_t i = 0; i < facts::GROUPS; ++i) {
			events::g_see[i] = a.active && read(facts::OPTIONS[i], facts::Unreal(i) ? 0.0F : 1.0F) != 0;
		}
		world::g_surrenderedOnes = events::Wants(facts::Surrender);
		world::g_legendary = events::Wants(facts::Legendary);
		world::g_caps = events::Wants(facts::Caps);
		world::g_settlement = events::Wants(facts::Settlement);
		world::g_counts = events::Wants(facts::Counts);
		world::g_levelOf = events::Wants(facts::LevelOf);
		world::g_destination = read("bDestination", 1) != 0;
		world::g_dress = read("bWearPowerArmor", 1) != 0;
		hands::g_handOver = read("bHandOver", 1) != 0;
		hands::g_apply = read("bApply", 1) != 0;
		hands::g_grenade = read("bGrenade", 1) != 0;
		hands::g_cook = read("bCook", 1) != 0;
		world::g_reach = read("bCatchUp", 1) != 0;
		world::g_states = read("bStates", 1) != 0;
		radio::g_turnOn = read("bRadio", 1) != 0;
		g_trailOn = read("bTrail", 1) != 0;
		g_trailEvery = std::clamp(read("fTrailEvery", 2), 0.5F, 30.0F);
		g_trailCount = static_cast<int>(std::clamp(read("fTrailCount", 5), 2.0F, 10.0F));
		world::g_positions = read("bPositions", 1) != 0;
		world::g_gaze = read("bGaze", 1) != 0;
		Photo::withSky = read("bSky", 1) != 0;
		world::g_gives = a.actions && read("bGifts", 1) != 0;
		g_stare = a.active && read("bStare", 1) != 0;
		g_stareMs = static_cast<std::uint64_t>(std::clamp(read("fStare", 6), 2.0F, 60.0F) * 1000.0F);
		g_starePause = static_cast<std::uint64_t>(std::clamp(read("fStarePause", 3), 0.0F, 120.0F) * 60000.0F);
		g_fromPlayer = read("bPlayerLines", 0) != 0;
		g_pairOf = a.active && g_inGame ? pairs[a.controller] : std::uint16_t{ 0 };
		for (std::size_t i = 0; i < g_everyone.size() && i < g_turnedOff.size(); ++i) {
			const auto& c = g_everyone[i].c;
			if (const bool d = read(("bWho_" + c.id).c_str(), 1) == 0; g_turnedOff[i].exchange(d) != d) {
				logger::info("companion '{}': {}", c.id, d ? "off" : "on");
			}
		}
	}

	// ------------------------------------------------------------ speech (the game's main thread)
	void Notify(const Preferences& a_settings, const char* a_t)
	{
		if (a_settings.notices) {
			RE::SendHUDMessage::ShowHUDMessage(a_t, nullptr, true, false);
		}
	}

	bool TurnedOff(int a_i) { return a_i >= 0 && a_i < static_cast<int>(g_turnedOff.size()) && g_turnedOff[static_cast<std::size_t>(a_i)]; }

	RE::Actor* ActorItself(int a_i)
	{
		const auto f = a_i >= 0 && a_i < static_cast<int>(g_everyone.size()) ? RE::TESForm::GetFormByID(g_everyone[static_cast<std::size_t>(a_i)].form) : nullptr;
		return f && f->GetFormType() == RE::ENUM_FORM_ID::kACHR ? static_cast<RE::Actor*>(f) : nullptr;
	}

	// Off in the menu = for us they do not exist: they do not hear, make no remarks, and show neither in the list nor on the screen.
	bool KnowsSecrets(int a_i) { return a_i >= 0 && a_i < static_cast<int>(g_everyone.size()) && g_everyone[static_cast<std::size_t>(a_i)].c.knowsSecrets; }
	bool Speech(int a_i) { return a_i < 0 || a_i >= static_cast<int>(g_everyone.size()) || g_everyone[static_cast<std::size_t>(a_i)].c.speech; }
	RE::Actor* Actor(int a_i) { return TurnedOff(a_i) ? nullptr : ActorItself(a_i); }

	// companion.ini rules; with nothing there, what the game allows counts.
	lockOf::Knows Unlock(int a_i)
	{
		const auto a = Actor(a_i);
		if (!a || !Speech(a_i)) {
			return { 0, 0, g_lockables };
		}
		const auto& c = g_everyone[static_cast<std::size_t>(a_i)].c;
		const auto until = [&](int a_iniValue, bool a_terminal) { return a_iniValue >= 0 ? a_iniValue : world::GameAllows(a, a_terminal) ? 4 : 0; };
		return { until(c.locks, false), until(c.terminals, true), g_lockables };
	}

	// The same character changes number with the load order: joins the position of the plugin with their number.
	std::uint32_t Form(std::uint32_t a_ref, const std::string& a_file)
	{
		const auto d = RE::TESDataHandler::GetSingleton();
		if (!d) {
			return 0;
		}
		const auto same = [&](const RE::TESFile* f) { return f && _stricmp(f->filename, a_file.c_str()) == 0; };
		for (const auto f : d->compiledFileCollection.files) {
			if (same(f)) {
				return (static_cast<std::uint32_t>(f->GetCompileIndex()) << 24) | (a_ref & 0xFFFFFF);
			}
		}
		for (const auto f : d->compiledFileCollection.smallFiles) {
			if (same(f)) {
				return 0xFE000000 | (static_cast<std::uint32_t>(f->GetSmallFileCompileIndex()) << 12) | (a_ref & 0xFFF);
			}
		}
		return 0;
	}

	void LoadCompanions()
	{
		remarks::g_occasions = remarks::ReadPairs(g_dataFolder / "F4SE" / "Plugins" / MOD / "occasions.txt");
		Body::form = Form;
		Body::LoadAll(g_dataFolder / "F4SE" / "Plugins" / MOD / "gestures");
		for (const auto& p : Companion::Folders(g_dataFolder / "F4SE" / "Plugins" / MOD / "companions")) {
			InTheGame n;
			auto errorText = Companion::Read(p, n.c);
			if (errorText.empty() && !(n.form = Form(n.c.ref, n.c.file))) {
				errorText = n.c.file + " is not in the load order";
			}
			if (errorText.empty()) {
				logger::info("companion '{}': {} = {:08X}", n.c.id, n.c.name, n.form);
				for (const auto x : n.c.keep) {
					remarks::g_keep.insert(Form(x, n.c.file));
				}
				if (const auto f = n.c.gift ? Form(n.c.gift, n.c.giftFile) : 0u) {
					world::g_gifts[n.form] = f;
				}
				g_everyone.push_back(std::move(n));
			} else {
				logger::warn("companion '{}' ignored: {}", n.c.id, errorText);
			}
		}
	}

	bool ScreenOpen()
	{
		const auto ui = RE::UI::GetSingleton();
		if (!ui || ui->menuMode) {
			return true;
		}
		for (const auto m : { Box::MENU_ID, "DialogueMenu", "Console", "LoadingMenu", "MainMenu", "PipboyMenu", "VATSMenu" }) {
			if (ui->GetMenuOpen(m)) {
				return true;
			}
		}
		return false;
	}

	void HideSubtitle()
	{
		const auto a = ActorItself(g_whom);
		const auto g = *reinterpret_cast<void**>(RVA(0x58D0AE0));
		if (a && g) {
			reinterpret_cast<void (*)(void*, RE::TESObjectREFR*)>(RVA(0x12B3220))(g, a);
		}
	}

	// 0xDF of the process: 0 = near the player, with full AI (the same check as the SpeakSound command)
	bool IsNearby(const RE::Actor* a_it)
	{
		const auto proc = a_it ? reinterpret_cast<const std::byte*>(a_it->currentProcess) : nullptr;
		return proc && proc[0xDF] == std::byte{ 0 } && a_it->Get3D() && !a_it->IsDead(true);
	}

	std::string Where(const RE::PlayerCharacter* j);

	// A line this companion heard.
	void Store(int a_i, const std::string& a_called, const char* a_t)
	{
		const auto where = Where(RE::PlayerCharacter::GetSingleton());
		std::scoped_lock l(g_memoryGuard);
		if (g_heard[g_everyone[static_cast<std::size_t>(a_i)].c.id].Put(a_called, a_t, where)) {
			static std::atomic<int> n{ 0 };
			if (const int x = ++n; x <= 5 || x % 100 == 0) {
				logger::info("heard: {} lines so far", x);  // never the text
			}
		}
	}
	void Store(int a_i, const std::string& a_called, const std::string& a_t) { Store(a_i, a_called, a_t.c_str()); }

	// The open microphone hears a voice (above 0) or is writing it down (-1).
	bool VoiceHeard() { return g_openMic && OpenMicrophoneMenu::level != 0; }
	// Or the box or the symbol is open, and they may be about to say something.
	bool PlayerTalks() { return Box::isOpen || VoiceHeard(); }

	void Speech(const Preferences& a_settings, std::uint32_t a_turn, const std::string& a_file, const std::string& a_content, float a_seconds, const std::shared_ptr<stream::Speech>& a_come = {}, bool a_goingOn = false, const std::shared_ptr<const util::Wav>& a_whole = {})
	{
		const int whom = g_whom;
		const auto a = Actor(whom);
		if (a_turn != g_turn || !IsNearby(a)) {
			g_answer = 3;
			return;
		}
		if (ScreenOpen()) {
			g_answer = 2;
			return;
		}
		if (a_turn == g_remarking && !g_subtitle && GetTickCount64() - g_remarkingSince > 15000) {
			g_answer = 3;  // the moment has passed
			return;
		}
		if (a_turn == g_remarking && !g_subtitle && !a_goingOn && PlayerTalks()) {
			g_answer = 2;  // a remark was on its way, and the player began to talk: it waits, and what the player says takes its place
			return;
		}
		if (!a_file.empty()) {
			GameSound exitNow;
			using speak_t = float(RE::Actor*, const char*, GameSound&, void*, int, bool, void*, bool, bool, bool);
			const float r = reinterpret_cast<speak_t*>(RVA(0xD92090))(a, a_file.c_str(), exitNow, nullptr, static_cast<int>(a_content.size()), false, nullptr, false, false, false);
			logger::info("line: '{}' {:.2f} s, returned {:.2f}, sound {:08X}", a_file, a_seconds, r, exitNow.id);
			if (r <= 0.0F) {  // 0 = the game held it (another line in the middle); -1 = too far
				if (r < 0.0F) {
					Notify(a_settings, (g_everyone[static_cast<std::size_t>(whom)].c.name + " is too far away.").c_str());
				}
				g_answer = r < 0.0F ? 3 : 2;
				return;
			}
			if (a_come) {
				sound::Begin(a_come, exitNow.id);
			}
			lips::Begin(a, exitNow.id, a_come, a_whole);
			const auto proc = reinterpret_cast<std::byte*>(a->currentProcess);
			reinterpret_cast<void (*)(void*, bool)>(RVA(0xE3B320))(proc, true);
			reinterpret_cast<void (*)(void*, float)>(RVA(0xE3B360))(proc, a_seconds);
		}
		const auto finishAt = GetTickCount64() + static_cast<std::uint64_t>(a_seconds * 1000.0F);
		g_busy = finishAt;
		g_meeting.Spoke(a_seconds);
		if (a_turn == g_remarking) {  // a remark is not an exchange: it stays among what was heard, with their name
			const auto j = RE::PlayerCharacter::GetSingleton();
			if (j && g_body && !world::InCombat(a)) {
				g_meeting.Look(a, j, static_cast<std::uint64_t>(std::clamp(a_seconds, 1.5F, 3.0F) * 1000.0F));
			}
			if (g_hear && !a_goingOn) {
				Store(whom, g_everyone[static_cast<std::size_t>(whom)].c.name, a_content);
			}
		}
		// With no sound the subtitle is the only way to know what they said: it shows even when turned off.
		if (a_settings.subtitle || a_file.empty()) {
			if (g_subtitle.exchange(finishAt + 400)) {
				HideSubtitle();
			}
			if (const auto g = *reinterpret_cast<void**>(RVA(0x58D0AE0))) {
				const RE::BSFixedStringCS t(a_content.c_str());
				reinterpret_cast<void (*)(void*, RE::TESObjectREFR*, const RE::BSFixedStringCS&, void*, bool)>(RVA(0x12B2F70))(g, a, t, nullptr, true);
			}
		}
		g_answer = 1;
	}

	// What the companion sees now, in few words, for the model.
	// ------------------------------------------------------------ where they have walked
	std::vector<Trail> g_trail;  // one per companion; main thread only
	Trail::Period Place3(const RE::TESObjectREFR* a_r) { return { a_r->data.location.x, a_r->data.location.y, a_r->data.location.z }; }
	std::uintptr_t MapOf(const RE::TESObjectREFR* a_r)
	{
		const auto c = a_r->parentCell;
		return !c ? 0 : c->IsInterior() ? reinterpret_cast<std::uintptr_t>(c) : reinterpret_cast<std::uintptr_t>(c->worldSpace);
	}
	bool ScreenOpen();
	// Six numbers per companion nearby, every g_trailEvery seconds. With a menu or the box open it does not move.
	void Walk()
	{
		static std::uint64_t lastOne = 0;
		const auto t = GetTickCount64();
		if (!g_trailOn || !g_inGame || t - lastOne < static_cast<std::uint64_t>(g_trailEvery * 1000.0F) - 60) {
			return;
		}
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!j || (ScreenOpen() && !(Box::isOpen && Box::FreeOne()))) {  // talking with the symbol, the world goes on
			return;
		}
		lastOne = t;
		g_trail.resize(g_everyone.size());
		for (std::size_t i = 0; i < g_everyone.size(); ++i) {
			if (const auto a = Actor(static_cast<int>(i)); IsNearby(a) && world::SamePlace(a, j)) {
				world::Enemies(a, j);  // only so their view is up to date when the player talks
				g_trail[i].Note(Place3(j), Place3(a), MapOf(j), g_trailEvery);
			} else {
				g_trail[i].Forget();
			}
		}
	}

	std::string Situation(int a_whom, const std::string& a_saying)
	{
		const auto j = RE::PlayerCharacter::GetSingleton();
		const auto c = Actor(a_whom);
		if (!j || !c) {
			return {};
		}
		world::g_news.Begin(c->GetFormID(), g_loadId);
		if (!Speech(a_whom)) {
			return world::OfAnimal(c, j, !a_saying.empty());
		}
		std::string s;
		if (const auto n = j->GetNPC()) {
			// Their name does not go: the character only knows it if someone says it aloud.
			const bool she = (n->actorData.actorBaseFlags & 1) != 0;
			const auto& me = g_everyone[static_cast<std::size_t>(a_whom)].c;
			const auto& deal = she ? me.she : me.he;
			s += fmt::format(FMT_STRING("The player is a {}{}{}."), she ? "woman" : "man", world::Race(j).empty() ? "" : " (" + world::Race(j) + ")", deal.empty() ? "" : fmt::format(FMT_STRING(". Your usual word for them is \"{}\"; if they have asked to be called something else, only that"), deal));
		}
		s += world::Fixed(c, j, a_saying, g_loadId);
		const auto cell = j->GetParentCell();
		auto place = world::Name(j->currentLocation);
		if (place.empty() && cell) {
			place = world::Name(cell);
		}
		s += fmt::format(FMT_STRING(" Place: {}{}."), place.empty() ? "the open Commonwealth"s : place, cell && cell->IsInterior() ? ", indoors" : ", outdoors");
		if (const auto k = RE::Calendar::GetSingleton(); k && k->gameHour) {
			if (k->gameDaysPassed) {
				s += fmt::format(FMT_STRING(" Day {} of the player's journey."), static_cast<int>(k->gameDaysPassed->value) + 1);
			}
			if (k->gameYear && k->gameMonth && k->gameDay) {
				s += " Date: " + util::Data(k->gameYear->value, k->gameMonth->value, k->gameDay->value) + ".";
			}
			s += " Time: " + util::Hour(k->gameHour->value) + ".";
		}
		if (const auto value = RE::ActorValue::GetSingleton(); value && value->health) {
			const auto life = [&](const RE::Actor* a_it) {
				const auto m = a_it->GetPermanentActorValue(*value->health);
				return m > 0 ? std::clamp(static_cast<int>(a_it->GetActorValue(*value->health) * 100.0F / m), 0, 100) : 100;
			};
			const bool fight = world::InCombat(j) || world::InCombat(c);  // then every blow matters
			s += world::g_news.Tell("health", fmt::format(FMT_STRING(" Player health: {}%."), life(j)), fight || world::OfHealth(a_saying), life(j), 10);
			s += world::g_news.Tell("condition", fmt::format(FMT_STRING(" Your own condition: {}%."), life(c)), fight || world::Speech(a_saying, { "damage", "repair", "condition", "fix you", "are you", "hurt", "health" }), life(c), 10);
		}
		s += radio::Now(c, j) + world::StateOf(c, j, a_saying);
		if (g_trailOn && static_cast<std::size_t>(a_whom) < g_trail.size() && world::SamePlace(c, j)) {
			s += g_trail[static_cast<std::size_t>(a_whom)].Text(Place3(j), Place3(c), MapOf(j), static_cast<std::size_t>(g_trailCount.load()), g_trailEvery);
		}
		if (g_fitDanger) {
			if (const auto m = world::Manner(c, j); !m.empty()) {
				s += "\x02" + m;
			}
		}
		return s;
	}

	// For the memory: at what point it is, and the day, the hour and the place in one line.
	std::string Where(const RE::PlayerCharacter* j)
	{
		std::string s;
		if (const auto k = RE::Calendar::GetSingleton(); k && k->gameHour && k->gameYear && k->gameMonth && k->gameDay) {
			s = util::Data(k->gameYear->value, k->gameMonth->value, k->gameDay->value) + ", " + util::Hour(k->gameHour->value);
		}
		if (j) {
			auto place = j->currentLocation ? RE::TESFullName::GetFullName(*j->currentLocation) : ""sv;
			if (const auto c = j->GetParentCell(); place.empty() && c) {
				place = RE::TESFullName::GetFullName(*c);
			}
			s += (s.empty() ? "" : ", ") + (place.empty() ? "the open Commonwealth"s : std::string(place));
		}
		std::erase_if(s, [](unsigned char c) { return c < 0x20; });
		return s;
	}

	std::string When(const std::string& a_whom)
	{
		const auto j = RE::PlayerCharacter::GetSingleton();
		const auto n = j ? j->GetNPC() : nullptr;
		return MemoryOf(a_whom, n ? RE::TESFullName::GetFullName(*n) : ""sv) + "\t" + Where(j);
	}

	// ------------------------------------------------------------ hearing the game
	// Every line with a subtitle goes through SubtitleManager::ShowSubtitle, already with the final text (dialogue mods included) and before the
	// game checks whether subtitles are on. Each companion keeps only what was said near them.
	// Did the player choose this line, or did their character say it alone? A choice is one that is in one of the four responses of the scene.
	bool Chose(const RE::PlayerCharacter* a_j, const RE::TESTopicInfo* a_i)
	{
		const auto scene = a_j->GetCurrentScene();
		const auto t = a_i ? a_i->parentTopic : nullptr;
		if (!scene || !t) {
			return false;
		}
		for (const auto x : scene->actions) {
			const auto b = reinterpret_cast<const std::byte*>(x);
			const auto v = b ? *reinterpret_cast<const std::uintptr_t* const*>(b) : nullptr;
			if (!v || std::find(v, v + 12, RVA(0x2C4660)) == v + 12) {
				continue;  // only BGSSceneActionPlayerDialogue: 98 = the four lines, B8 = the four keywords
			}
			for (int k = 0; k < 4; ++k) {
				if (reinterpret_cast<RE::TESTopic* const*>(b + 0x98)[k] == t || (t->subtypeKeyword && reinterpret_cast<RE::BGSKeyword* const*>(b + 0xB8)[k] == t->subtypeKeyword)) {
					return true;
				}
			}
		}
		return false;
	}

	// Who is in the open conversation with the player (MenuTopicManager: 14 = who is talking, 18 = the previous one, 4C = open).
	RE::TESObjectREFR* WithWhom()
	{
		const auto m = *reinterpret_cast<std::byte**>(RVA(0x58CEB30));
		if (!m || m[0x4C] == std::byte{ 0 }) {
			return nullptr;
		}
		const auto j = RE::PlayerCharacter::GetSingleton();
		for (const int o : { 0x14, 0x18 }) {
			if (const auto r = reinterpret_cast<const RE::ObjectRefHandle*>(m + o)->get(); r && r.get() != j) {
				return r.get();
			}
		}
		return nullptr;
	}

	void Listened(RE::TESObjectREFR* a_q, const RE::BSFixedStringCS& a_t, const RE::TESTopicInfo* a_i)
	{
		const char* t = a_t.c_str();
		if (g_afterTalk && g_inGame && a_q && t && *t) {
			if (const auto j = RE::PlayerCharacter::GetSingleton(); a_q == j) {
				g_playerChose += Chose(j, a_i);
			} else if (a_q == WithWhom()) {
				++g_theyAnswered;
			}
		}
		if (!g_hear || !g_inGame || !a_q || !t || !*t || !a_q->data.objectReference) {
			return;
		}
		// Combat and alert shouts (3 and 5) would fill the memory without saying anything.
		if (const auto a = a_i ? a_i->parentTopic : nullptr; a && (a->data.type == 3 || a->data.type == 5)) {
			return;
		}
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!j || std::string_view(t).find_first_not_of(" \t\r\n") == std::string_view::npos || (a_q == j && !g_fromPlayer && !Chose(j, a_i))) {
			return;
		}
		for (int i = 0; i < static_cast<int>(g_everyone.size()); ++i) {
			const auto c = Speech(i) ? Actor(i) : nullptr;  // an animal does not keep conversations
			if (!c || !c->Get3D() || c->IsDead(true) || (c != a_q && (world::DistanceOf(c, a_q) > 1800 || !world::SamePlace(c, a_q)))) {
				continue;
			}
			const auto& me = g_everyone[static_cast<std::size_t>(i)].c;
			auto name = a_q == j ? "Player"s : a_q == c ? me.name : world::Name(a_q->data.objectReference);
			name = name.empty() ? "Someone"s : name;
			if (a_q == j) {  // who the player was talking to: without this, the model takes every line of theirs as its own
				const auto target = WithWhom();
				const auto n = !target ? ""s : target == c ? me.name : world::Name(target->data.objectReference);
				name += n.empty() ? "" : " (to " + n + ")";
			}
			Store(i, name, t);
		}
	}

	using ShowSpeech = void(void*, RE::TESObjectREFR*, const RE::BSFixedStringCS&, RE::TESTopicInfo*, bool);
	constexpr std::array SPEECHES{ 0x3EE9A8, 0x3EF081, 0xD92C22, 0xD93AC5, 0xDA9C7C };
	std::array<ShowSpeech*, SPEECHES.size()> g_showSpeech{};

	template <std::size_t I>
	void Hook(void* a_m, RE::TESObjectREFR* a_q, const RE::BSFixedStringCS& a_t, RE::TESTopicInfo* a_i, bool a_p)
	{
		Listened(a_q, a_t, a_i);
		g_showSpeech[I](a_m, a_q, a_t, a_i, a_p);
	}

	// Only where the game still has a plain call; if another mod already hooked it, theirs is still called after ours.
	template <std::size_t... I>
	int StartHearing(std::index_sequence<I...>)
	{
		auto& t = F4SE::GetTrampoline();
		int n = 0;
		((*reinterpret_cast<const std::uint8_t*>(RVA(SPEECHES[I])) == 0xE8 ? (g_showSpeech[I] = reinterpret_cast<ShowSpeech*>(t.write_call<5>(RVA(SPEECHES[I]), &Hook<I>)), ++n) : 0), ...);
		return n;
	}

	// Goes along with the player's line, one per line, marked with \x01.
	std::string HeardThis(const std::string& a_whom, bool a_send = true)
	{
		std::string s;
		NoteFacts(true);
		std::scoped_lock l(g_memoryGuard);
		if (g_inGame) {
			auto& mine = g_heard[a_whom];
			for (const auto& o : a_send ? mine.Send() : mine.Look()) {
				s += "\x01" + o + "\n";
			}
		}
		return s;
	}

	// ------------------------------------------------------------ the program beside
	std::mutex g_pipeGuard;
	HANDLE g_outbound = INVALID_HANDLE_VALUE;
	std::atomic<int> g_openings{ 0 };

	void HeardOpenly(std::string a_text);
	void NotifyLater(std::string a_t)
	{
		OnGameThread([settings = g_settings, t = std::move(a_t)] { Notify(settings, t.c_str()); });
	}

	// The companion wants to travel with the player. Nothing changes until the player says yes on their own screen, unless the menu says to skip the question. Main thread only.
	struct Wish
	{
		int whom{ -1 };
		std::uint32_t turn{ 0 };
		std::uint64_t since{ 0 };
	} g_wish;

	std::string WantsToJoin(std::uint32_t a_id, const RE::Actor* a_it)
	{
		if (!g_askJoin) {
			return "nothing: there is no such action.";
		}
		if (a_id == g_remarking) {  // neither the question nor a change of companion ever comes out of nowhere
			return "nothing: that is for when the player talks to you about it.";
		}
		if (auto s = world::MayNotJoin(a_it); !s.empty()) {
			return s;
		}
		g_wish = { g_whom, a_id, GetTickCount64() };
		return {};
	}

	// Waits for the end of the line and for a quiet moment: no menu, fight or scene of the game in the way.
	void AskToJoin()
	{
		if (g_wish.whom < 0) {
			return;
		}
		const auto now = GetTickCount64();
		const auto a = Actor(g_wish.whom);
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!g_inGame || !j || !g_askJoin || g_wish.turn != g_turn || !IsNearby(a) || now - g_wish.since > 45000) {
			logger::info("join: let go before asking");
			g_wish = {};
			return;
		}
		{
			std::scoped_lock l(g_queueGuard);
			if (!g_queueOf.empty()) {
				return;
			}
		}
		const auto ui = RE::UI::GetSingleton();
		if (g_waiting || now < g_busy + 600 || ScreenOpen() || !ui || ui->GetMenuOpen("WorkshopMenu") || ui->GetMenuOpen("MessageBoxMenu") || world::InCombat(a) || world::InCombat(j) || a->GetCurrentScene() || j->GetCurrentScene()) {
			return;
		}
		const int whom = std::exchange(g_wish, {}).whom;
		if (auto s = world::MayNotJoin(a); !s.empty()) {
			world::g_done = std::move(s);
			return;
		}
		const auto& name = g_everyone[static_cast<std::size_t>(whom)].c.name;
		const auto other = world::WhoGivesWay(a);
		if (g_joinAtOnce) {
			world::g_done = world::Join(a, false);
			logger::info("join: without asking -> {}; gives way: {}", world::g_done, other.empty() ? "nobody" : other);
			if (world::g_done.starts_with("you joined")) {
				Notify(g_settings, (name + " is now travelling with you.").c_str());
			}
			return;
		}
		const bool ok = question::Ask(name + " wants to travel with you." + (other.empty() ? ""s : "\n\n" + other + " will stop travelling with you."), "Travel together", "Not now",
			[whom, loadId = g_loadId.load()](std::uint32_t a_button) {
				OnGameThread([=] {
					const auto it = Actor(whom);
					if (!g_inGame || loadId != g_loadId || !it) {
						return;
					}
					world::g_done = a_button == 0 ? world::Join(it, true) : "you asked the player to travel together and they said not now.";
					logger::info("join: button {} -> {}", a_button, world::g_done);
				});
			});
		logger::info("join: {}; gives way: {}", ok ? "asked" : "the game has no message box yet", other.empty() ? "nobody" : other);
	}

	after::Silence g_silence;            // main thread only, like the next two
	std::uint32_t g_wordsThen = 0;         // Box::words when the wait began
	std::uint32_t g_afterSilence = 0;      // the line that came out of a silence: it does not wait again, so nobody is pestered

	std::uint32_t g_offered = 0;  // the answer in which a gesture of offering already handed something over

	// The model asked for something. One action and one feeling per answer, and nothing if the player already said something else or loaded a save.
	void Action(std::uint32_t a_id, const std::string& a_t)
	{
		static std::uint32_t did = 0, felt = 0;
		const auto c = Actor(g_whom);
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (a_id != g_turn || !g_inGame || !j || !IsNearby(c)) {
			return;
		}
		if (a_t == "expect reply") {
			const bool waits = g_askAgain && Speech(g_whom) && a_id != g_afterSilence;
			if (waits) {
				g_silence.Await(a_id, GetTickCount64());
				g_wordsThen = Box::words;
			}
			logger::info("question: {}", waits ? "waits for the answer" : "does not wait again");
		} else if (a_t.starts_with("do ") && g_actions && did != a_id) {
			did = a_id;
			if (a_t.starts_with("do give") && g_offered == a_id && hands::Busy(c)) {
				logger::info("action: {} -> already in their hands", a_t.substr(3));
				return;
			}
			for (const auto* v : { "do attack", "do take", "do open", "do unlock", "do hack", "do search", "do use", "do wear", "do get out", "do catch up", "do leave" }) {
				if (a_t.starts_with(v) && world::Travels(c)) {  // the others will be refused, and stay in the conversation
					g_meeting.Release("has something to do");
				}
			}
			if (a_t == "do follow" && g_come && g_body && !world::Travels(c) && !world::InCombat(c) && g_meeting.ComeOver()) {
				// "Come here" to someone who does not travel with the player: they cannot follow, but they can come closer.
				world::g_done = "you came over to the player. You are not travelling together"s + (g_askJoin ? ": that takes join." : ".");
				logger::info("action: follow -> comes to the player, without becoming a travelling companion");
				return;
			}
			if (a_t == "do follow") {
				g_meeting.Loose();
			}
			if (a_t == "do join") {
				world::g_done = WantsToJoin(a_id, c);
				logger::info("action: join -> {}", world::g_done.empty() ? "when the line ends" : world::g_done);
				return;
			}
			world::g_done = Speech(g_whom) ? hands::Ask(c, j, a_t.substr(3)) : ""s;  // the dog has no hands
			if (world::g_done.empty()) {
				world::g_done = world::Build(c, j, a_t.substr(3), Unlock(g_whom));
			}
			logger::info("action: {} -> {}", a_t.substr(3), world::g_done);
		} else if (a_t.starts_with("feel ") && g_affinity && felt != a_id) {
			felt = a_id;
			g_felt = GetTickCount64();
			logger::info("affinity: {} -> {}", a_t.substr(5), world::Feel(a_t.substr(5)) ? "sent to the game" : "ignored");
		}
	}

	// A gesture at its set time, on the main thread. "glance" is ours: in combat, a look at the player when they start talking.
	void Gesture(std::uint32_t a_id, const std::string& a_t)
	{
		const auto a = a_t.starts_with("step ") ? ActorItself(g_whom) : Actor(g_whom);
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!g_inGame || !j || !g_body || !IsNearby(a) || (a_id != g_turn && !a_t.starts_with("step "))) {
			return;
		}
		const auto cutAt = a_t.find(' ');
		const auto kind = a_t.substr(0, cutAt), name = cutAt == a_t.npos ? ""s : a_t.substr(cutAt + 1);
		const bool fight = world::InCombat(a);
		if (kind == "glance") {
			if (fight) {
				g_meeting.Look(a, j, 1600);
			}
		} else if (kind == "look") {
			const auto n = static_cast<std::size_t>(std::strtoul(name.c_str(), nullptr, 10));
			const auto target = n >= 1 && n <= world::g_list.size() ? world::g_list[n - 1].get() : nullptr;
			const auto o = name == "player" ? static_cast<RE::TESObjectREFR*>(j) : target.get();
			if (o && o != a && o->Get3D()) {
				g_meeting.Look(a, o, fight ? 1600 : 2400);
			}
			logger::info("gaze: {} -> {}", name, o ? "ok" : "no longer there");
		} else if (kind == "come") {
			logger::info("come: {}", g_come && !fight && g_meeting.ComeOver() ? "ok" : "not now");
		} else if (kind == "face") {
			const bool ok = Body::Face(a, name);
			g_face = g_face || ok;
			logger::info("face: {} -> {}", name, ok ? "ok" : "this body does not have it");
		} else if (kind == "emote" || kind == "step") {
			// "step 2 garden": the continuation of a gesture in several parts. This one always goes, so nothing gets stuck halfway.
			const std::size_t part = kind == "step" ? std::strtoul(name.c_str(), nullptr, 10) : 0;
			const auto which = kind == "step" ? name.substr(name.find(' ') + 1) : name;
			const auto g = Body::Find(which);
			if (!g || part >= g->pieces.size() || (!part && (fight || a->GetCurrentScene() || static_cast<int>(a->interactingState) != 0))) {
				logger::info("gesture: {} -> {}", which, g ? "not now" : "this body does not have it");
				return;
			}
			// Never an empty hand: a gesture of offering is the thing itself being handed over, and the task plays it on reaching the player.
			if (!part && (which.starts_with("offer ") || which == "hand over")) {
				if (hands::Busy(a)) {
					logger::info("gesture: {} -> comes with the item", which);
					return;
				}
				const auto r = g_offered == a_id ? "nothing: once is enough."s : !g_actions ? "nothing: they do not take orders."s : hands::Ask(a, j, which == "hand over" ? "give" : "give " + which.substr(6));
				g_offered = a_id;
				logger::info("gesture: {} -> {}", which, r);
				if (hands::Busy(a) || world::g_done.empty()) {
					world::g_done = r;
				}
				return;
			}
			const auto& p = g->pieces[part];
			const bool ok = Body::Build(a, p);
			logger::info("gesture: {} part {} -> {}", which, part + 1, ok ? "played" : "the game refused");
			g_meeting.Quiet(static_cast<std::uint64_t>(p.waiting * 1000.0F) + 3500);
			if (ok && part + 1 < g->pieces.size()) {
				std::scoped_lock l(g_scheduleGuard);
				g_schedule.push_back({ GetTickCount64() + static_cast<std::uint64_t>(p.waiting * 1000.0F), a_id, "step " + std::to_string(part + 1) + " " + which });
			}
		}
	}

	fs::path Personal();
	void ListenTo(HANDLE a_comeBack)
	{
		std::vector<std::pair<std::string, float>> gestures;  // those of the next line
		std::uint32_t ofWhom = 0;
		channel::Packet q;
		// The sentence that is arriving in chunks.
		std::shared_ptr<stream::Speech> come;
		std::unique_ptr<stream::Pauses> pauses;
		std::size_t letters = 0;
		float firstOf = 0;
		const auto letGo = [&] {  // the rest is not coming anymore
			if (come) {
				come->finishAt = true;
				come.reset();
			}
		};
		while (channel::Receive(a_comeBack, q)) {
			if (q.kind == channel::kHello) {
				logger::info("{}, link {}", q.text, q.id);
				if (!q.extra.empty()) {
					NotifyLater(q.extra);
				}
				continue;
			}
			if (q.kind == channel::kUse) {
				std::scoped_lock l(g_memoryGuard);
				Use u;
				int measured = 0;
				if (q.id == g_loadId && Companion::ValidId(q.text) && sscanf_s(q.extra.c_str(), "%d\t%d\t%d", &u.tokens, &u.limit, &measured) == 3) {
					u.measured = measured != 0;
					if (auto& mine = g_use[q.text]; u.measured || !mine.measured) {
						mine = u;
					}
				}
				continue;
			}
			if (q.kind == channel::kMemory) {  // counts even if the player already said something else
				std::scoped_lock l(g_memoryGuard);
				if (q.id == g_loadId && Companion::ValidId(q.text)) {
					g_remember[q.text] = static_cast<std::uint32_t>(std::strtoul(q.extra.c_str(), nullptr, 10));
					g_heard[q.text].sent.clear();  // it is already in their memory
				}
				continue;
			}
			if (g_openMic && q.id == g_openMic && (q.kind == channel::kDictation || q.kind == channel::kLevelOf)) {
				if (q.kind == channel::kLevelOf) {
					OpenMicrophoneMenu::level = q.text == "-" ? -1 : std::atoi(q.text.c_str());
					Box::words += q.text == "-";  // a whole sentence, for them or not
					continue;
				}
				OpenMicrophoneMenu::level = 0;
				if (!q.extra.empty()) {  // it closed by itself: no microphone or no model
					g_openMic = 0;
					g_openMicRetry = GetTickCount64() + 60000;
					NotifyLater(q.extra);
				} else if (!q.text.empty()) {
					OnGameThread([t = std::move(q.text)]() mutable { HeardOpenly(std::move(t)); });
				}
				continue;
			}
			if (q.kind == channel::kDictation || q.kind == channel::kLevelOf) {
				if (q.id != g_listenTo) {
					continue;  // from a listening the player already dropped
				}
				if (q.kind == channel::kLevelOf) {
					Box::Volume(q.text == "-" ? -1 : std::atoi(q.text.c_str()));
				} else {
					g_order = 'n';
					Box::HeardThis(std::move(q.text), std::move(q.extra));
				}
				continue;
			}
			if (q.id != g_turn) {
				continue;
			}
			if (ofWhom != q.id) {
				ofWhom = q.id;
				gestures.clear();
				letGo();
			}
			if (q.kind == channel::kFailed) {
				Failed(q.id);
				continue;
			}
			if (q.kind == channel::kFinishAt) {
				g_waiting = 0;
			}
			if (q.kind == channel::kGesture) {
				gestures.emplace_back(std::move(q.text), std::clamp(static_cast<float>(std::atof(q.extra.c_str())), 0.0F, 1.0F));
				continue;
			}
			if (q.kind == channel::kFinishAt && !gestures.empty()) {  // after the last word
				std::scoped_lock l(g_queueGuard);
				g_queueOf.push_back({ q.id, {}, {}, 0, std::exchange(gestures, {}) });
				continue;
			}
			if (q.kind == channel::kChunk) {
				auto w = util::ReadWav(q.extra).value_or(util::Wav{});
				if (!q.text.empty()) {
					letGo();
					come = std::make_shared<stream::Speech>();
					come->rate = w.rate;
					come->since = GetTickCount64();
					pauses = std::make_unique<stream::Pauses>(w.rate, g_settings.pauses);
					letters = q.text.size();
				}
				if (!come || !come->rate || (!w.samples.empty() && w.rate != come->rate)) {
					continue;
				}
				const bool finishAt = q.extra.empty();
				util::Wav fine{ come->rate, pauses->More(w.samples, finishAt) };
				util::Volume(fine, g_settings.volume);
				{
					std::scoped_lock l(come->guard);
					come->sound.insert(come->sound.end(), fine.samples.begin(), fine.samples.end());
				}
				if (!q.text.empty()) {
					firstOf = come->SecondsOf();
					if (!g_store) {
						std::scoped_lock l(g_memoryGuard);
						for (auto& [whom, o] : g_heard) {
							o.sent.clear();
						}
					}
					std::scoped_lock l(g_queueGuard);
					g_queueOf.push_back({ q.id, std::move(q.text), {}, 0, std::exchange(gestures, {}), come });
				}
				if (finishAt) {
					std::string pace;
					{
						std::scoped_lock l(g_paceGuard);
						g_pace.Learn(letters, come->SecondsOf(), come->SecondsOf() - firstOf, static_cast<float>(GetTickCount64() - come->since) / 1000.0F);
						pace = g_pace.Keep();
					}
					if (const auto p = Personal(); !p.empty() && !pace.empty()) {
						std::ofstream(p / "pace.txt", std::ios::trunc) << pace;
					}
					letGo();
				}
				continue;
			}
			if (q.kind == channel::kSpeech) {
				if (!g_store) {  // with no memory there is no confirmation: answering is enough
					std::scoped_lock l(g_memoryGuard);
					for (auto& [whom, o] : g_heard) {
						o.sent.clear();
					}
				}
				auto w = util::ReadWav(q.extra).value_or(util::Wav{});
				std::scoped_lock l(g_queueGuard);
				g_queueOf.push_back({ q.id, std::move(q.text), std::move(w), 0, std::exchange(gestures, {}) });
			} else if (q.kind == channel::kAction) {
				OnGameThread([id = q.id, t = std::move(q.text)] { Action(id, t); });
			} else if (q.kind == channel::kLook) {
				Photo::Ask(q.id, g_whom, Photo::Which(q.text));
			} else if (q.kind == channel::kNotice) {
				NotifyLater(q.text);
			} else if (q.kind == channel::kEngine) {
				OnGameThread([on = g_settings.loading, t = std::move(q.text)] {
					if (on) {
						RE::SendHUDMessage::ShowHUDMessage(t == "loading" ? "AI Companion loading..." : t == "ready" ? "AI Companion ready." : "AI Companion: the voice did not load. Subtitles only.", nullptr, true, false);
					}
				});
			}
		}
		letGo();
		CloseHandle(a_comeBack);
		std::scoped_lock l(g_pipeGuard);
		if (g_outbound != INVALID_HANDLE_VALUE) {
			CloseHandle(g_outbound);
			g_outbound = INVALID_HANDLE_VALUE;
		}
		logger::warn("the program beside closed");
	}

	// The AI Companion Framework comes ready inside the mod. What belongs to the player stays in Documents\\My Games\\Fallout4\\FullAICompanions.
	fs::path Program() { return g_dataFolder / "F4SE" / "Plugins" / MOD / "framework" / "AICompanionFramework.exe"; }
	std::wstring BundledVoice() { return L" /engine \"" + (Program().parent_path() / "engine").wstring() + L"\""; }  // the extra file with the voice, if it was installed
	fs::path Personal()
	{
		wchar_t docs[MAX_PATH]{};
		return SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, docs)) ? fs::path(docs) / "My Games" / "Fallout4" / MOD : fs::path{};
	}

	// Only on the plugin's threads: it may wait a few seconds. Call with g_pipeGuard held.
	bool TurnOn()
	{
		if (g_outbound != INVALID_HANDLE_VALUE) {
			return true;
		}
		const auto pid = GetCurrentProcessId();
		const auto exe = Program().wstring();
		if (g_openings >= 4) {
			return false;  // always crashes: do not insist
		}
		++g_openings;
		auto line = L"\"" + exe + L"\" /run " + std::to_wstring(pid) + L" /data \"" + Personal().wstring() + L"\" /logs \"" + (Personal().parent_path() / "F4SE").wstring() + L"\" /characters \"" + (g_dataFolder / "F4SE" / "Plugins" / MOD / "companions").wstring() + L"\"" + BundledVoice();
		STARTUPINFOW si{};
		si.cb = sizeof(si);
		PROCESS_INFORMATION pi{};
		if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
			logger::error("could not open the program beside (error {})", GetLastError());
			return false;
		}
		CloseHandle(pi.hThread);
		const auto open = [&](bool a_outbound) {
			for (int i = 0; i < 300 && WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT; ++i) {
				const auto h = CreateFileW(channel::Name(pid, a_outbound).c_str(), a_outbound ? GENERIC_WRITE : GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
				if (h != INVALID_HANDLE_VALUE) {
					return h;
				}
				Sleep(50);
			}
			return INVALID_HANDLE_VALUE;
		};
		const auto outbound = open(true);
		const auto comeBack = outbound != INVALID_HANDLE_VALUE ? open(false) : INVALID_HANDLE_VALUE;
		if (comeBack == INVALID_HANDLE_VALUE) {
			logger::error("the program beside did not answer");
			TerminateProcess(pi.hProcess, 1);
			CloseHandle(pi.hProcess);
			if (outbound != INVALID_HANDLE_VALUE) {
				CloseHandle(outbound);
			}
			return false;
		}
		CloseHandle(pi.hProcess);
		g_outbound = outbound;
		g_openMic = 0;  // the new program knows nothing of the old one's microphone
		channel::SendTo(g_outbound, game::Hello());
		channel::SendTo(g_outbound, { channel::kPreferences, 0, ProgramSettings(), {} });
		if (static bool first = true; std::exchange(first, false)) {
			std::ifstream f(Personal() / "pace.txt");
			std::string pace;
			std::getline(f, pace);
			std::scoped_lock l(g_paceGuard);
			g_pace.Recall(pace);
		}
		std::thread(ListenTo, comeBack).detach();
		logger::info("program beside started");
		return true;
	}

	// ------------------------------------------------------------ each one's voice, from the game of whoever plays
	// Once per companion: the lines of voice.txt go from the game to the player's folder of voices. Its own thread; from the game, only one line
	// at a time is asked, so the frame is not held.
	void PrepareVoices()
	{
		static std::atomic<bool> walking{ false };
		if (MenuValue("bVoiceFromGame", "1") == "0" || walking.exchange(true)) {
			return;
		}
		std::thread([settings = g_settings] {
			std::error_code ec;
			std::map<std::string, std::string> texts;  // by plugin, for as long as this takes
			const auto personal = Personal();
			wchar_t engine[16]{};  // without the voice engine there is no use for it
			GetPrivateProfileStringW(L"Voice", L"engine", L"", engine, 16, (personal / "settings.ini").c_str());
			const bool there = engine[0] || fs::exists(personal / "engine", ec) || fs::exists(Program().parent_path() / "engine", ec);
			for (int i = 0; there && !personal.empty() && i < static_cast<int>(g_everyone.size()); ++i) {
				const auto& c = g_everyone[static_cast<std::size_t>(i)].c;
				const auto t = util::Read(g_dataFolder / "F4SE" / "Plugins" / MOD / "companions" / c.id / "voice.txt");
				Recipe r;
				if (!t || !c.speech || TurnedOff(i)) {
					continue;
				}
				if (const auto errorText = Recipe::Read(*t, c.file, r); !errorText.empty()) {
					logger::warn("companion '{}': voice.txt ignored: {}", c.id, errorText);
					continue;
				}
				const auto folder = personal / "voices" / c.id;
				if (!r.Missing(folder)) {
					continue;
				}
				const auto beginning = GetTickCount64();
				const auto howMany = std::max<std::size_t>(1, r.voices.size());
				std::map<std::pair<std::uint32_t, int>, std::vector<Recipe::Speech>> speeches;
				std::vector<plugin_text::Key> notLoaded;
				std::atomic<std::uint64_t> worst{ 0 };  // the longest stop of the game, in microseconds
				bool came = true;
				for (const auto& o : r.occasions) {
					for (const auto& l : o.lines) {
						auto& f = speeches[{ l.ref, l.number }];
						if (!f.empty() || !came) {
							continue;
						}
						struct Request
						{
							recordings::RawOne rawOne;
							std::uint64_t took{ 0 };
							std::atomic<bool> readyNow{ false };
						};
						const auto p = std::make_shared<Request>();
						OnGameThread([p, r, l, i] {
							const auto a = std::chrono::steady_clock::now();
							p->rawOne = recordings::PickUp(Form(l.ref, r.file), l, r, ActorItself(i));
							p->took = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - a).count());
							p->readyNow = true;
						});
						for (int k = 0; k < 6000 && !p->readyNow; ++k) {
							Sleep(5);
						}
						came = p->readyNow;
						if (!came) {
							break;
						}
						worst = std::max(worst.load(), p->took);
						f.resize(howMany);
						if (p->rawOne.sounds.empty()) {
							notLoaded.emplace_back(l.ref, l.number);
						}
						for (std::size_t v = 0; v < p->rawOne.sounds.size(); ++v) {
							f[v] = { p->rawOne.sounds[v].empty() ? util::Wav{} : xwm::Read(p->rawOne.sounds[v]), p->rawOne.spoken };
							Recipe::Gain(f[v].sound);
							if (!f[v].Suits()) {
								logger::warn("companion '{}': line {:06X}_{} is not usable for voice {}", c.id, l.ref, l.number, v + 1);
							}
						}
					}
				}
				if (came && !notLoaded.empty()) {
					const auto ask = [&](auto a_what) {  // on the game's thread, one thing at a time
						struct Answer
						{
							decltype(a_what()) r;
							std::atomic<bool> readyNow{ false };
						};
						const auto p = std::make_shared<Answer>();
						OnGameThread([p, a_what] {
							p->r = a_what();
							p->readyNow = true;
						});
						for (int k = 0; k < 6000 && !p->readyNow; ++k) {
							Sleep(5);
						}
						return p->readyNow ? p->r : decltype(p->r){};
					};
					auto& words = texts[r.file];
					const plugin_text::Mapped plugin(g_dataFolder / r.file);
					const auto spoken = plugin_text::Read(plugin.All(), notLoaded, [&] {
						if (words.empty()) {
							words = ask([file = r.file] { return recordings::Texts(file); });
						}
						return words;
					});
					std::size_t found = 0;
					for (const auto& k : notLoaded) {
						const auto itsWords = spoken.find(k);
						const auto line = itsWords == spoken.end() ? std::string{} : Recipe::Text(itsWords->second);
						const auto sounds = line.empty() ? std::vector<std::string>{} : ask([r, l = Recipe::Line{ k.first, k.second }] { return recordings::SoundsOnly(l, r); });
						bool any = false;
						for (std::size_t v = 0; v < sounds.size() && v < howMany; ++v) {
							auto& s = speeches[k][v];
							s = { sounds[v].empty() ? util::Wav{} : xwm::Read(sounds[v]), line };
							Recipe::Gain(s.sound);
							any |= s.Suits();
						}
						found += any;
						if (!any) {
							logger::warn("companion '{}': line {:06X}_{} was not found in the game ({})", c.id, k.first, k.second, line.empty() ? "no words" : "no usable sound");
						}
					}
					logger::info("companion '{}': {} of {} lines of quests not running came from the files", c.id, found, notLoaded.size());
				}
				const auto newOne = personal / "voices" / (c.id + ".part");
				fs::remove_all(newOne, ec);
				int madeOnes = 0;
				for (std::size_t v = 0; came && v < howMany; ++v) {
					const auto n = r.Record(v ? newOne / Recipe::Lowercase(r.voices[v]) : newOne, [&](const Recipe::Line& l) { return &speeches[{ l.ref, l.number }][v]; });
					if (!v && !n) {
						break;
					}
					madeOnes += n;
				}
				const bool ok = madeOnes && Recipe::Exchange(newOne, folder, r.mark);
				fs::remove_all(newOne, ec);
				logger::info("voice of {}: {} occasions taken from the game in {} ms, longest stop {:.1f} ms{}", c.id, madeOnes, GetTickCount64() - beginning, static_cast<double>(worst) / 1000.0, ok ? "" : "; it did NOT work");
				if (!ok) {
					OnGameThread([settings, name = c.name] { Notify(settings, (name + "'s voice could not be read from your game. See FullAICompanions.log.").c_str()); });
				}
			}
			walking = false;
		}).detach();
	}

	// a_recording: only of a remark, as the game keeps it. The Framework receives WAV; opening the game's own is our job, off the main thread.
	void Send(channel::Packet a_q, std::string a_recording = {})
	{
		{
			std::scoped_lock l(g_queueGuard);
			g_queueOf.clear();
		}
		std::thread([q = std::move(a_q), g = std::move(a_recording)]() mutable {
			if (q.kind == channel::kComment) {
				const auto w = g.empty() ? util::Wav{} : xwm::Read(g);
				const auto sound = w.samples.empty() ? std::string{} : util::MakeWav(w);
				q.extra = std::to_string(sound.size()) + "\n" + sound + q.extra;
			}
			std::scoped_lock l(g_pipeGuard);
			if (q.kind == channel::kForget && g_outbound == INVALID_HANDLE_VALUE) {
				return;  // not even started yet: nothing to forget
			}
			if (q.id != g_turn) {
				return;
			}
			bool ok = TurnOn();
			if (ok && q.kind == channel::kComment) {  // their body and the menu may have changed since the last conversation
				ok = channel::SendTo(g_outbound, { channel::kPreferences, 0, ProgramSettings(), {} });
			}
			ok = ok && channel::SendTo(g_outbound, q);
			if (!ok && q.kind == channel::kLine) {
				g_waiting = 0;
				NotifyLater("The companion program is not running. Check FullAICompanions.log.");
			} else if (!ok && q.kind == channel::kComment) {
				Failed(q.id);
			}
		}).detach();
	}

	// ------------------------------------------------------------ remarks
	// The game chooses the time of a remark; the sentence is ours. One at a time, and never over a conversation.
	struct Pending
	{
		std::uint32_t id{ 0 };
		int whom{ -1 };
		std::uint64_t when{ 0 };
		remarks::Request p;
	};
	std::mutex g_pendingGuard;
	Pending g_pending;

	bool Busy()
	{
		const auto t = GetTickCount64();
		if (Box::isOpen || (g_waiting && t - g_waiting < 40000) || t < g_busy + 4000) {
			return true;
		}
		std::scoped_lock l(g_queueGuard);
		return !g_queueOf.empty();
	}

	int Which(const RE::TESObjectREFR* a_r)
	{
		for (int i = 0; a_r && i < static_cast<int>(g_everyone.size()); ++i) {
			if (g_everyone[static_cast<std::size_t>(i)].form == a_r->GetFormID()) {
				return TurnedOff(i) ? -1 : i;
			}
		}
		return -1;
	}

	// Called by the game, on any thread, with the original line ready to go out.
	remarks::Destination Decide(RE::Actor* a_it, bool a_affinity)
	{
		static std::atomic<std::uint64_t> lastOf{ 0 };
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!g_remark || !g_inGame || !j || Which(a_it) < 0 || !Speech(Which(a_it)) || !(g_standingOnes || world::Travels(a_it))) {
			return remarks::Destination::Original;
		}
		const auto ui = RE::UI::GetSingleton();
		if (!IsNearby(a_it) || world::InCombat(a_it) || world::Hostile(a_it, j) || world::DistanceOf(a_it, j) > 1800 || !ui || ui->GetMenuOpen("DialogueMenu")) {
			return remarks::Destination::Original;
		}
		const auto t = GetTickCount64();
		thread_local std::minstd_rand luck{ std::random_device{}() };
		if (a_affinity && !Busy()) {
			lastOf = t;
			return remarks::Destination::Exchange;
		}
		if (Busy() || t - lastOf < g_remarkPause || std::uniform_int_distribution<int>(1, 100)(luck) <= g_remarkKept) {
			return remarks::Destination::Note;
		}
		lastOf = t;
		return remarks::Destination::Exchange;
	}

	// Main thread. a_p.sound empty = the reason is ours, and there is no line of the game to take its place.
	void Remark(int a_whom, remarks::Request a_p)
	{
		const auto a = Actor(a_whom);
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!j || !g_inGame || !IsNearby(a) || Busy() || ScreenOpen()) {
			return;
		}
		const auto id = g_everyone[static_cast<std::size_t>(a_whom)].c.id;
		auto sound = a_p.sound.empty() || !g_intonation ? std::string{} : remarks::Recording(a_p.sound);
		if (g_whom != a_whom && g_subtitle.exchange(0)) {
			HideSubtitle();
		}
		g_whom = a_whom;
		Body::Dress(a);
		g_dressed = a_whom;
		const auto turn = ++g_turn;
		g_remarking = turn;
		g_remarkingSince = GetTickCount64();
		g_waiting = GetTickCount64();
		logger::info("remark {}: to {}, the game's recording has {} bytes", turn, id, sound.size());  // never the text
		auto extra = id + "\n" + When(id) + "\n" + HeardThis(id, false) + Situation(a_whom, {});
		channel::Packet q{ channel::kComment, turn, a_p.moment + "\x1F" + a_p.sentence, std::move(extra) };
		{
			std::scoped_lock l(g_pendingGuard);
			g_pending = { turn, a_whom, GetTickCount64(), std::move(a_p) };
		}
		Send(std::move(q), std::move(sound));
	}

	// The remark is not coming: says the game's own, if it still makes sense.
	void Failed(std::uint32_t a_id)
	{
		OnGameThread([a_id] {
			Pending p;
			{
				std::scoped_lock l(g_pendingGuard);
				if (g_pending.id != a_id) {
					return;
				}
				p = std::exchange(g_pending, {});
			}
			if (a_id != g_turn) {
				return;
			}
			g_waiting = 0;
			const auto a = Actor(p.whom);
			const bool serve = p.p.info && GetTickCount64() - p.when < 6000 && IsNearby(a) && !ScreenOpen();
			logger::info("remark {}: did not come out, {}", a_id, serve ? "the game's own goes" : "stays silent");
			if (serve) {
				remarks::Say(a, p.p);
			}
		});
	}

	// ---- liked or disliked
	struct Found
	{
		std::string sentence;
		std::uint64_t when{ 0 };
	};
	std::mutex g_foundGuard;
	std::map<std::uint32_t, Found> g_found;  // per companion, only the last one

	// From whatever thread: the game's line about this is going out now. Takes it out, so as not to remark twice.
	std::string TakeOutOpinion(RE::Actor* a_it)
	{
		std::scoped_lock l(g_foundGuard);
		const auto i = g_found.find(a_it->GetFormID());
		if (i == g_found.end()) {
			return {};
		}
		auto f = std::move(i->second.sentence);
		g_found.erase(i);
		return f;
	}
	void Liked()
	{
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!j || !g_inGame || !g_remark || !g_tastes) {
			return;
		}
		const auto t = GetTickCount64();
		for (const auto& deed : taste::FreshOnes(g_loadId)) {
			const auto name = remarks::Lowercase(deed.which->formEditorID.c_str());
			for (int i = 0; i < static_cast<int>(g_everyone.size()); ++i) {
				const auto a = Actor(i);
				// The same the game's script requires: having travelled with the player and being near.
				if (!IsNearby(a) || !Speech(i) || a->IsDead(true) || !(g_standingOnes || world::Travels(a)) || !world::InTheFaction(a, 0xA1B85) || world::DistanceOf(a, j) > 2500 || !world::SamePlace(a, j)) {
					continue;
				}
				const int degree = taste::Find(a, deed);
				const bool our = t - g_felt < 6000 && name.starts_with("ca__customevent_");
				logger::info("affinity: {} -> {} {}{}", deed.which->formEditorID.c_str(), g_everyone[static_cast<std::size_t>(i)].c.id, degree, our ? ", came from our conversation" : "");
				auto f = degree && !our ? taste::Sentence(name, [](const std::string& k) { return remarks::Occasion(k); }) : std::string{};
				if (!f.empty()) {
					std::scoped_lock l(g_foundGuard);
					g_found[a->GetFormID()] = { f + taste::Opinion(degree), t };
				}
			}
		}
		// The game waits a second before its own line. Past that and it did not come: the remark is only ours, with no recording to guide it.
		static std::uint64_t lastOf = 0;
		for (int i = 0; i < static_cast<int>(g_everyone.size()); ++i) {
			const auto a = Actor(i);
			if (!a) {
				continue;
			}
			std::string f;
			{
				std::scoped_lock l(g_foundGuard);
				const auto k = g_found.find(a->GetFormID());
				if (k == g_found.end() || t - k->second.when < 3500) {
					continue;
				}
				const auto ui = RE::UI::GetSingleton();
				const bool old = t - k->second.when > 45000;
				const bool now = IsNearby(a) && !ScreenOpen() && !Busy() && t - lastOf > g_remarkPause && !world::InCombat(a) && !world::InCombat(j) && !world::Hostile(a, j) && !a->GetCurrentScene() && ui && !ui->GetMenuOpen("DialogueMenu");
				if (!old && !now) {
					continue;
				}
				f = std::move(k->second.sentence);
				g_found.erase(k);
				if (old) {  // there was no good time: it stays among what they noticed
					std::scoped_lock m(g_memoryGuard);
					g_heard[g_everyone[static_cast<std::size_t>(i)].c.id].Note(f, Where(j));
					continue;
				}
			}
			lastOf = t;
			logger::info("affinity: the game said nothing, a remark of our own");
			remarks::Request p;
			p.moment = std::move(f);
			Remark(i, std::move(p));
			break;
		}
	}

	// A few times a second, on the main thread: is the player standing still, staring at a companion?
	void Stared()
	{
		static remarks::Stare account;
		static std::uint64_t lastOne = 0;
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!j || !g_stare || !g_inGame) {
			return;
		}
		const auto t = GetTickCount64();
		const auto r = Option::Target();
		const int i = Which(r.get());
		const auto a = i >= 0 ? Actor(i) : nullptr;
		const bool valid = a && (g_standingOnes || world::Travels(a)) && IsNearby(a) && !ScreenOpen() && !Busy() && t > g_busy + 15000 && !world::InCombat(j) && !world::InCombat(a) && !world::Hostile(a, j) && !a->GetCurrentScene() && !a->IsDead(true);
		if (!account.Look(j->data.location.x, j->data.location.y, valid ? r->GetFormID() : 0, t, g_stareMs)) {
			return;
		}
		auto m = remarks::Occasion("stare");
		if (m.empty() || (lastOne && t - lastOne < g_starePause)) {
			return;
		}
		lastOne = t;
		logger::info("stared: {:.1f} s", static_cast<double>(g_stareMs) / 1000.0);
		remarks::Request p;
		p.moment = std::move(m);
		Remark(i, std::move(p));
	}

	// A few times a second, on the main thread: they asked something, and the player has said nothing.
	void Unanswered()
	{
		if (!g_silence.Turn()) {
			return;
		}
		const auto t = GetTickCount64();
		const auto j = RE::PlayerCharacter::GetSingleton();
		const auto a = Actor(g_whom);
		const auto ui = RE::UI::GetSingleton();
		if (!j || !ui || !g_inGame || !g_askAgain || g_silence.Turn() != g_turn || !IsNearby(a) || world::DistanceOf(a, j) > 1800 || ui->GetMenuOpen("DialogueMenu")) {
			logger::info("question: no longer waiting");
			g_silence.LetGo();
			return;
		}
		bool quiet = !g_waiting && t > g_busy + 300 && !ScreenOpen() && !world::InCombat(j) && !world::InCombat(a) && !a->GetCurrentScene() && !j->GetCurrentScene();
		if (quiet) {
			std::scoped_lock l(g_queueGuard);
			quiet = g_queueOf.empty();
		}
		quiet = quiet && !PlayerTalks();
		if (!g_silence.Step(t, quiet, Box::words != g_wordsThen, g_silenceMs)) {
			if (!g_silence.Turn()) {
				logger::info("question: the player has spoken, or too long went by");
			}
			return;
		}
		remarks::Request p;
		p.moment = remarks::Occasion("silence");
		if (p.moment.empty()) {
			return;
		}
		logger::info("question: {:.0f} s of silence, they speak again", static_cast<double>(g_silenceMs) / 1000.0);
		Remark(g_whom, std::move(p));
		g_afterSilence = g_turn;
	}

	// A few times a second, on the main thread: the player's talk with somebody else is over, and whoever was beside them may speak of it.
	void AfterTalk()
	{
		static after::Talk talk;
		static std::uint32_t of = 0;
		static std::string who;  // who it was with, while the remark waits for a good moment
		static std::uint64_t since = 0;
		static std::minstd_rand luck{ std::random_device{}() };
		const auto j = RE::PlayerCharacter::GetSingleton();
		const auto ui = RE::UI::GetSingleton();
		if (!j || !ui || !g_inGame) {
			return;
		}
		const auto t = GetTickCount64();
		const auto other = WithWhom();
		after::Talk::Now now{ t, other ? other->GetFormID() : 0, ui->GetMenuOpen("BarterMenu") || ui->GetMenuOpen("ContainerMenu"), static_cast<int>(world::HowManyOf(j, 0xF)), g_playerChose, g_theyAnswered };
		if (const std::uint32_t save = g_loadId; of != save) {  // another save
			of = save;
			talk.Forget(now);
			who.clear();
			return;
		}
		if (const auto id = talk.Step(now)) {
			const auto r = RE::TESForm::GetFormByID<RE::TESObjectREFR>(id);
			const bool speaks = g_remark && std::uniform_int_distribution<int>(1, 100)(luck) <= g_afterTalk;
			logger::info("talk: the player finished with {:08X}, {}", id, speaks ? "a remark comes" : "nothing to say");
			if (speaks && r && Which(r) < 0) {
				who = r->data.objectReference ? world::Name(r->data.objectReference) : ""s;
				who = who.empty() ? "someone"s : who;
				since = t;
			}
		}
		if (who.empty()) {
			return;
		}
		if (t - since > 15000 || other) {  // the moment has passed
			who.clear();
			return;
		}
		if (ScreenOpen() || PlayerTalks() || Busy() || world::InCombat(j) || j->GetCurrentScene()) {
			return;
		}
		int nearest = -1;
		float far_ = 1800.0F;
		for (int i = 0; i < static_cast<int>(g_everyone.size()); ++i) {
			const auto a = Actor(i);
			if (TurnedOff(i) || !Speech(i) || !IsNearby(a) || !(g_standingOnes || world::Travels(a)) || !world::SamePlace(a, j) || world::InCombat(a) || world::Hostile(a, j) || a->GetCurrentScene()) {
				continue;
			}
			if (const float d = world::DistanceOf(a, j); d < far_) {
				far_ = d;
				nearest = i;
			}
		}
		auto m = remarks::Occasion("after talk");
		const auto name = std::exchange(who, {});
		if (nearest < 0 || m.empty()) {
			return;
		}
		if (const auto k = m.find("{who}"); k != m.npos) {
			m.replace(k, 5, name);
		}
		remarks::Request p;
		p.moment = std::move(m);
		Remark(nearest, std::move(p));
	}

	// ------------------------------------------------------------ what happened
	// Joins into a note what each one noticed. a_everything: right now, because the conversation or the save does not wait.
	void NoteFacts(bool a_everything)
	{
		const auto now = GetTickCount64();
		for (std::size_t i = 0; i < g_facts.size() && i < g_everyone.size(); ++i) {
			auto& f = g_facts[i];
			if (f.EmptyOne() || !(a_everything || f.ReadyOne(now, 45000))) {
				continue;
			}
			std::scoped_lock l(g_memoryGuard);
			g_heard[g_everyone[i].c.id].Note(f.Text(), f.When());
			f.Forget();
		}
	}
	// The fight between the lines: who was near sees where it began, turned and ended.
	void Fights()
	{
		static std::vector<after::Fight> fights;
		static std::uint32_t of = 0;
		const auto j = RE::PlayerCharacter::GetSingleton();
		const auto now = GetTickCount64();
		if (const std::uint32_t save = g_loadId; of != save || fights.size() != g_everyone.size()) {
			of = save;
			fights.assign(g_everyone.size(), {});
			std::scoped_lock l(g_memoryGuard);
			for (std::size_t i = 0; i < fights.size(); ++i) {
				const auto h = g_heard.find(g_everyone[i].c.id);
				fights[i].Begin(h != g_heard.end() && h->second.InFight());
			}
		}
		const bool ofPlayer = world::InCombat(j), searching = ofPlayer && world::LevelOf(j) == world::Alert::Caution;
		for (std::size_t i = 0; g_fightMarks && i < fights.size(); ++i) {
			const auto a = Actor(static_cast<int>(i));
			const bool near_ = IsNearby(a) && Speech(static_cast<int>(i)) && world::SamePlace(a, j) && world::DistanceOf(a, j) < 5000;
			const auto m = fights[i].Step(now, near_ && (ofPlayer || world::InCombat(a)), searching);
			if (!m) {
				continue;
			}
			NoteFacts(true);  // what happened until here stays on this side of the mark
			std::scoped_lock l(g_memoryGuard);
			g_heard[g_everyone[i].c.id].Mark(m);
			logger::info("fight: {} -> {}", m, g_everyone[i].c.id);
		}
	}

	void Happenings()
	{
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!j || !g_inGame) {
			return;
		}
		g_facts.resize(g_everyone.size());
		const auto rawOnes = events::Collect(j);
		const auto now = GetTickCount64();
		for (std::size_t i = 0; !rawOnes.empty() && i < g_everyone.size(); ++i) {
			const auto a = Actor(static_cast<int>(i));
			if (!IsNearby(a) || !Speech(static_cast<int>(i))) {
				continue;
			}
			for (const auto& c : rawOnes) {
				const auto d = events::Say(c, a, j);
				if (!d || (!d->undo.empty() && g_facts[i].TakeOut(d->undo, d->thing))) {
					continue;
				}
				if (d->exchange) {
					g_facts[i].Exchange(d->build, d->thing, Where(j), now);
				} else {
					g_facts[i].Put(d->build, d->thing, Where(j), now, d->sum);
				}
				if (static int n = 0; n < 40) {
					++n;
					logger::info("fact: {} {}", d->build, d->thing);
				}
			}
		}
		Fights();
		NoteFacts(false);
	}

	// ------------------------------------------------------------ Idiot Savant
	// The perk multiplies the experience on receiving it (entry 0x16). Nothing else in the game multiplies it that much.
	using Experience = void(int, RE::Actor*, void*, void*, float*);
	Experience* g_experience = nullptr;
	void Gained(int a_e, RE::Actor* a_it, void* a_weapon, void* a_target, float* a_n)
	{
		const float before = a_n ? *a_n : 0;
		g_experience(a_e, a_it, a_weapon, a_target, a_n);
		if (!a_n || before <= 0 || *a_n < before * 2.5F || a_it != RE::PlayerCharacter::GetSingleton()) {
			return;
		}
		logger::info("idiot savant: x{:.1f}", *a_n / before);
		OnGameThread([] {
			const auto m = remarks::Occasion("idiot savant");
			const auto j = RE::PlayerCharacter::GetSingleton();
			for (int i = 0; !m.empty() && g_idiot && g_inGame && j && i < static_cast<int>(g_everyone.size()); ++i) {
				if (const auto c = Actor(i); IsNearby(c) && Speech(i) && world::DistanceOf(c, j) < 1800 && world::SamePlace(c, j)) {
					std::scoped_lock l(g_memoryGuard);
					g_heard[g_everyone[static_cast<std::size_t>(i)].c.id].Note(m, Where(j));
				}
			}
		});
	}

	// Whoever is talking to the player stays: the game asks here, at each step of someone's routine, whether it may go on (AIProcess::CanProcessPackage),
	// and answers no by itself for whoever is held back or has a menu open. Only the calls of the step, and only if nobody touched them.
	using MayGoOn = bool(void*, RE::Actor*, void*);
	MayGoOn* g_mayGoOn = nullptr;
	constexpr std::array<std::uintptr_t, 5> ROUTINES{ 0xE4DFAE, 0xE4E6BE, 0xE4D036, 0xE7D3AA, 0xE7DC61 };
	bool Routine(void* a_process, RE::Actor* a_it, void* a_package)
	{
		return !(a_it && g_meeting.Holds(a_it->formID)) && g_mayGoOn(a_process, a_it, a_package);
	}
	std::size_t HoldRoutines()
	{
		g_mayGoOn = reinterpret_cast<MayGoOn*>(RVA(0xE2CC80));
		std::size_t n = 0;
		for (const auto r : ROUTINES) {
			const auto p = RVA(r);
			if (*reinterpret_cast<const std::uint8_t*>(p) == 0xE8 && p + 5 + *reinterpret_cast<const std::int32_t*>(p + 1) == RVA(0xE2CC80)) {
				F4SE::GetTrampoline().write_call<5>(p, &Routine);
				++n;
			}
		}
		return n;
	}

	// Everything that hooks the game's code, once, on loading.
	void InstallHooks()
	{
		F4SE::AllocTrampoline(14 * (SPEECHES.size() + ROUTINES.size() + 1) + 192);
		logger::info("talk: {} of {} points hooked", HoldRoutines(), ROUTINES.size());
		Photo::actor = [](std::uint32_t a_q) { return Actor(a_q); };
		Photo::onExit = [](std::uint32_t a_id, std::string a_b) {
			std::scoped_lock l(g_pipeGuard);
			if (a_id == g_turn && g_outbound != INVALID_HANDLE_VALUE) {
				channel::SendTo(g_outbound, { channel::kView, a_id, std::to_string(Photo::L) + " " + std::to_string(Photo::A), std::move(a_b) });
			}
		};
		logger::info("view: {}", Photo::TurnOn() ? "on" : "another mod already touched it; they will not be able to look");
		logger::info("heard: {} of {} points hooked", StartHearing(std::make_index_sequence<SPEECHES.size()>{}), SPEECHES.size());
		logger::info("remarks: {}", remarks::TurnOn() ? "on" : "another mod already touched it; the game's own stay");
		if (*reinterpret_cast<const std::uint8_t*>(RVA(0xDB917B)) == 0xE8) {
			g_experience = reinterpret_cast<Experience*>(F4SE::GetTrampoline().write_call<5>(RVA(0xDB917B), &Gained));
		}
		logger::info("story: {}", events::StartHistory() ? "on" : "another mod already touched it; crimes only by the counts");
		logger::info("idiot savant: {}", g_experience ? "on" : "place not found");
		logger::info("lip sync: {}", lips::Install(util::Read(g_dataFolder / "F4SE" / "Plugins" / MOD / "mouth.bin").value_or("")) ? "ready" : "mouth.bin is missing or another mod already touched it; mouths stay closed");
	}

	// Places, people and things of this world: speech-names.txt, read once. The lines go as they are; those with ; are notes.
	const std::string& WorldNames()
	{
		static const std::string s = [] {
			std::string r;
			std::ifstream f(g_dataFolder / "F4SE" / "Plugins" / MOD / "speech-names.txt");
			for (std::string l; std::getline(f, l);) {
				if (!l.empty() && l[0] != ';' && l[0] != '\r' && r.size() < 16000) {
					r += l + "\n";
				}
			}
			return r;
		}();
		return s;
	}

	// The microphone records in the program beside, and only from when the player asks until they finish, go quiet or give up.
	void Microphone(char a_order, const std::string& a_nameList)
	{
		if (a_order != '1') {
			g_order = a_order;  // the thread below gives the notice
			return;
		}
		g_order = 0;
		std::thread([a_nameList, id = ++g_listenTo] {
			const auto sendTo = [&](const char* a_t) {
				std::scoped_lock l(g_pipeGuard);
				return TurnOn() && channel::SendTo(g_outbound, { channel::kMicrophone, id, a_t, a_nameList });
			};
			bool ok = false;
			{
				std::scoped_lock l(g_pipeGuard);
				ok = TurnOn() && channel::SendTo(g_outbound, { channel::kPreferences, 0, ProgramSettings(), {} });
			}
			ok = ok && sendTo("1");
			while (ok && g_listenTo == id && !g_order) {
				Sleep(10);
			}
			if (ok && g_order != 'n') {
				ok = sendTo(g_listenTo == id && g_order == '0' ? "0" : "x");
			}
			if (!ok && g_listenTo == id) {
				Box::HeardThis({}, "The companion program is not running.");
			}
		}).detach();
	}

	// Who can be talked to now through the option on the screen.
	bool OptionSuits(const RE::TESObjectREFR* a_r)
	{
		const auto j = RE::PlayerCharacter::GetSingleton();
		for (int i = 0; g_option && g_inGame && j && i < static_cast<int>(g_everyone.size()); ++i) {
			if (g_everyone[static_cast<std::size_t>(i)].form == a_r->GetFormID()) {
				const auto a = Actor(i);
				return IsNearby(a) && !(g_notInFight && (world::InCombat(j) || world::InCombat(a))) && !world::Hostile(a, j);
			}
		}
		return false;
	}

	// ------------------------------------------------------------ text box (main thread)
	// The list of who is nearby, in the game's own message box: it moves with the controller and the keyboard.
	std::atomic<std::uint32_t> g_chosen{ 0 };
	struct Choice
	{
		virtual ~Choice() = default;
		virtual void Pressed(char a_n)
		{
			if (a_n >= 0 && static_cast<std::size_t>(a_n) < forms.size()) {
				g_chosen = forms[static_cast<std::size_t>(a_n)];  // the box is still on the screen: the key thread opens the conversation when it goes away
			}
		}
		volatile long usages{ 1 };  // lives until the game closes; the counter never reaches zero
		std::vector<std::uint32_t> forms;
	};
	static_assert(offsetof(Choice, usages) == 8);
	void ShowList(const std::vector<int>& a_whom)
	{
		static Choice comeBack;
		const auto boxes = *reinterpret_cast<void**>(RVA(0x58D0AE8));
		if (!boxes) {
			return;
		}
		using Name = RE::BSStringT<char>;
		RE::BSTArray<Name> buttons;
		const auto put = [&](const char* a_t) {
			Name n;
			reinterpret_cast<bool (*)(Name&, const char*, std::uint64_t)>(RVA(0x44040))(n, a_t, 0);
			buttons.push_back(std::move(n));
		};
		comeBack.forms.clear();
		for (const int i : a_whom) {
			const auto& t = g_everyone[static_cast<std::size_t>(i)];
			comeBack.forms.push_back(t.form);
			put(t.c.name.c_str());
		}
		put("Cancel");
		using show_t = void(void*, const char*, const char*, void*, int, const RE::BSTArray<Name>&, bool, bool);
		reinterpret_cast<show_t*>(RVA(0x12AD4E0))(boxes, "", "Talk to whom?", &comeBack, 0x1A, buttons, true, false);
	}

	// Names worth writing correctly. First who is being talked to, then the other companions and whoever is nearby: a misheard name is most likely theirs.
	// After an empty line, this place, the things nearby and the world's own list.
	std::string NamesAround(int a_who)
	{
		auto close = g_everyone[static_cast<std::size_t>(a_who)].c.name + "\n";
		for (const auto& t : g_everyone) {
			close += t.c.name + "\n";
		}
		const auto player = RE::PlayerCharacter::GetSingleton();
		auto rest = "\n" + world::Name(player->currentLocation) + "\n";
		world::List(Actor(a_who), player);
		for (const auto& h : world::g_list) {
			if (const auto ref = h.get(); ref && ref->data.objectReference) {
				(ref->formType == RE::ENUM_FORM_ID::kACHR ? close : rest) += world::Name(ref->data.objectReference) + "\n";
			}
		}
		return close + rest + WorldNames();
	}

	// Only now the voice takes graphics memory: who never talks never pays for it. The other recordings are prepared only while the game is paused.
	void WakeVoice(const std::string& a_id, bool a_paused)
	{
		std::thread([a_id, a_paused] {
			std::scoped_lock l(g_pipeGuard);
			if (TurnOn()) {
				channel::SendTo(g_outbound, { channel::kPreferences, 0, ProgramSettings(), {} });
				channel::SendTo(g_outbound, { channel::kPrepare, 0, a_id, a_paused ? "1" : "0" });
			}
		}).detach();
	}

	int Whole(const RE::Scaleform::GFx::Value& a_v)  // the library can only read the number with a comma
	{
		static_assert(sizeof(a_v) == 0x20);
		return *reinterpret_cast<const int*>(reinterpret_cast<const char*>(&a_v) + 0x10);
	}

	// Whose use the menu shows: who the player last spoke with, or else who travels with them.
	int ContextWhom()
	{
		if (const int w = g_whom; w >= 0 && w < static_cast<int>(g_everyone.size()) && Actor(w)) {
			return w;
		}
		for (int i = 0; i < static_cast<int>(g_everyone.size()); ++i) {
			if (const auto a = TurnedOff(i) ? nullptr : Actor(i); a && Speech(i) && world::Travels(a)) {
				return i;
			}
		}
		return -1;
	}

	void AskForUse(const std::string& a_id)
	{
		{
			std::scoped_lock l(g_memoryGuard);
			if (g_use.contains(a_id) || std::exchange(g_useAsked, a_id) == a_id) {
				return;
			}
		}
		std::thread([a_id, moment = a_id + "\n" + When(a_id) + "\n"] {
			std::scoped_lock l(g_pipeGuard);
			if (TurnOn()) {
				channel::SendTo(g_outbound, { channel::kPreferences, 0, ProgramSettings(), {} });
				channel::SendTo(g_outbound, { channel::kMeasure, 0, {}, moment });
			}
		}).detach();
	}

	// The MCM has no text that changes: while its page is on the screen, the line under the setting is written here.
	void ShowContextUse()
	{
		const auto ui = RE::UI::GetSingleton();
		const auto menu = ui && ui->GetMenuOpen("PauseMenu") ? ui->GetMenu("PauseMenu") : nullptr;
		if (!menu || !menu->uiMovie) {
			return;
		}
		RE::Scaleform::GFx::Value list, all, one, v;
		if (!menu->uiMovie->GetVariable(&list, "root.mcm_loader.content.mcmMenu.configPanel_mc.configList_mc") || !list.IsObject() || !list.GetMember("entryList", &all) || !all.GetMember("length", &v)) {
			return;
		}
		const int n = v.IsNumber() ? static_cast<int>(v.GetNumber()) : v.IsInt() || v.IsUInt() ? Whole(v) : 0;
		int chosen = 0;
		for (int i = 0; i < std::min(n, 200); ++i) {
			if (!all.GetMember(std::to_string(i).c_str(), &one) || !one.IsObject() || !one.GetMember("id", &v) || !v.IsString()) {
				continue;
			}
			const std::string id(v.GetString());
			if (id == "fContext:General" && one.GetMember("value", &v)) {
				chosen = v.IsNumber() ? static_cast<int>(v.GetNumber()) : v.IsInt() || v.IsUInt() ? Whole(v) : 0;
			} else if (id == "contextUse") {
				const int whom = g_inGame ? ContextWhom() : -1;
				Use u;
				std::string name;
				if (whom >= 0) {
					const auto& who = g_everyone[static_cast<std::size_t>(whom)].c;
					if (Speech(whom)) {  // an animal is only measured
						AskForUse(who.id);
					}
					name = world::Name(Actor(whom)->data.objectReference);
					std::scoped_lock l(g_memoryGuard);
					if (const auto it = g_use.find(who.id); it != g_use.end()) {
						u = it->second;
					}
				}
				const auto text = util::ContextUse(name, u.tokens, u.limit && u.limit < chosen ? u.limit : chosen, u.measured);
				if (one.GetMember("text", &v) && v.IsString() && text != v.GetString()) {
					v = text.c_str();
					one.SetMember("text", v);
					list.Invoke("UpdateList");
				}
				return;
			}
		}
	}

	void SayTo(int a_who, std::string a_text, bool a_spoken)
	{
		const auto id = g_everyone[static_cast<std::size_t>(a_who)].c.id;
		logger::info("line sent to {} ({} letters)", id, a_text.size());
		if (g_whom != a_who && g_subtitle.exchange(0)) {
			HideSubtitle();  // the previous companion's
		}
		g_whom = a_who;
		g_waiting = GetTickCount64();
		auto scene = Situation(a_who, a_text);
		if (a_spoken) {
			scene += " The player's line was written down from speech: a word or a name may be wrong. Take the meaning that fits, and never mention it.";
		}
		Send({ channel::kLine, ++g_turn, std::move(a_text), id + "\n" + When(id) + "\n" + HeardThis(id) + scene });
		if (const auto a = Actor(a_who)) {
			g_meeting.Begin(a);
		}
	}

	// a_form: the reference chosen on the screen; 0 = the shortcut: only who travels with the player, or the list of who is nearby.
	std::atomic<bool> g_list{ false };
	void ReadSymbol()
	{
		const auto number = [](const char* k, const char* d, float a_from, float a_until) { return std::clamp(static_cast<float>(std::atof(MenuValue(k, d).c_str())), a_from, a_until) / 100; };
		Box::byCompass = MenuValue("bSymbolByCompass", "1") != "0";
		Box::symbolSize = number("fSymbolSize", "100", 40, 300);
		Box::symbolX = number("fSymbolX", "50", 0, 100);
		Box::symbolY = number("fSymbolY", "72", 0, 100);
	}
	void OpenTalkBox(const Preferences& a_settings, std::uint32_t a_form = 0)
	{
		if (ScreenOpen()) {
			return;
		}
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!j) {
			return;
		}
		if (g_everyone.empty()) {
			Notify(a_settings, "No companion was loaded. Check FullAICompanions.log.");
			return;
		}
		int enabledOnes = 0;
		for (int i = 0; i < static_cast<int>(g_everyone.size()); ++i) {
			enabledOnes += !TurnedOff(i);
		}
		if (!enabledOnes) {
			Notify(a_settings, "Every companion is turned off in the menu.");
			return;
		}
		std::vector<int> nearby;
		int standingOnes = 0;
		int whom = -1;
		float smallest = 2500.0F;  // about 35 meters
		bool farAway = false;
		for (int i = 0; i < static_cast<int>(g_everyone.size()); ++i) {
			const auto a = Actor(i);
			if (!IsNearby(a)) {
				continue;
			}
			const auto &p = a->data.location, &o = j->data.location;
			const float d = std::hypot(p.x - o.x, p.y - o.y, p.z - o.z);
			if (a_form ? g_everyone[static_cast<std::size_t>(i)].form == a_form : d < smallest && world::Travels(a)) {
				smallest = d;
				whom = i;
			}
			if (!a_form && d < 2500.0F) {
				standingOnes += !world::Travels(a);
				if (nearby.size() < 9 && (world::Travels(a) || !(world::InCombat(a) || world::Hostile(a, j)))) {
					nearby.push_back(i);
				}
			}
			farAway = true;
		}
		if (!a_form && g_list && nearby.size() > 1) {
			std::stable_sort(nearby.begin(), nearby.end(), [&](int a, int b) { return world::DistanceOf(Actor(a), j) < world::DistanceOf(Actor(b), j); });
			ShowList(nearby);
			return;
		}
		if (!a_form && g_list && whom < 0 && !nearby.empty()) {
			whom = nearby.front();
		}
		if (whom < 0 && standingOnes) {
			Notify(a_settings, "No companion is travelling with you. Look at one and choose Talk (AI).");
			return;
		}
		const auto name = g_everyone[static_cast<std::size_t>(std::max(whom, 0))].c.name;
		if (whom < 0) {
			bool travels = false;  // whoever is elsewhere on the map counts too
			for (int i = 0; i < static_cast<int>(g_everyone.size()); ++i) {
				const auto a = Actor(i);
				travels |= a && world::Travels(a);
			}
			logger::info("no companion nearby (loaded but far: {}, any travelling: {})", farAway, travels);
			if (!travels) {
				Notify(a_settings, "No companion is travelling with you. Find one, look at them and choose Talk (AI).");
				return;
			}
			Notify(a_settings, ((g_everyone.size() == 1 ? name : "Your companion"s) + (farAway ? " is too far away." : " is not nearby.")).c_str());
			return;
		}
		const auto id = g_everyone[static_cast<std::size_t>(whom)].c.id;
		Box::title = "Talk to " + name;
		Body::Dress(Actor(whom));
		g_dressed = whom;
		const auto turnOn = [](const char* k, const char* d) { return MenuValue(k, d) != "0"; };
		const auto number = [](const char* k, const char* d, float a_from, float a_until) { return std::clamp(static_cast<float>(std::atof(MenuValue(k, d).c_str())), a_from, a_until); };
		Box::microphone = turnOn("bMicrophone", "0");
		Box::symbol = Box::microphone && turnOn("bSymbol", "0");
		Box::pause = Box::symbol ? turnOn("bPauseWhileTalking", "0") : turnOn("bPause", "1");
		Box::onItsOwn = turnOn("bSilence", "1");
		Box::sends = turnOn("bSend", "1");
		Box::check = number("fReview", "1", 0, 10);
		Box::listensOnOpen = turnOn("bListenOnOpen", "1");
		ReadSymbol();
		const auto names = Box::microphone ? NamesAround(whom) : std::string{};
		Box::onSpeak = [names](const char* a_order) { Microphone(a_order[0], names); };
		Box::onError = [a_settings](std::string t) { Notify(a_settings, t.c_str()); };
		Box::onSend = [whom](std::string t) { SayTo(whom, std::move(t), Box::dictated); };
		world::StoreGaze(Actor(whom), j);
		Box::Display(true);
		g_meeting.Begin(Actor(whom));  // they stop to listen while the player writes or speaks
		WakeVoice(id, Box::pause);
	}

	// ------------------------------------------------------------ listening without the button
	// Off by default. The microphone stays open while the game runs, a companion is near and no screen is open, and closes when the player
	// leaves the game's window. Their voice coming out of the speakers must not answer itself: while it plays, the ears are covered.
	bool GameWindowInFront();

	void CloseMicrophone()
	{
		OpenMicrophoneMenu::Show(false);
		if (const auto id = g_openMic.exchange(0)) {
			std::thread([id] {
				std::scoped_lock l(g_pipeGuard);
				if (g_outbound != INVALID_HANDLE_VALUE) {
					channel::SendTo(g_outbound, { channel::kMicrophone, id, "x", {} });
				}
			}).detach();
		}
	}

	// Who may be spoken to without a button: the same ones the talk key reaches.
	std::vector<int> Reachable()
	{
		std::vector<int> r;
		const auto player = RE::PlayerCharacter::GetSingleton();
		for (int i = 0; player && i < static_cast<int>(g_everyone.size()); ++i) {
			const auto a = TurnedOff(i) ? nullptr : Actor(i);
			if (IsNearby(a) && world::DistanceOf(a, player) < 2500.0F && (world::Travels(a) || (g_list && !world::InCombat(a) && !world::Hostile(a, player)))) {
				r.push_back(i);
			}
		}
		std::stable_sort(r.begin(), r.end(), [&](int a, int b) { return world::DistanceOf(Actor(a), player) < world::DistanceOf(Actor(b), player); });
		return r;
	}

	// Called by name, the symbol is on screen only from when a name was understood until the answer comes. Listening to everything, all the time.
	std::uint64_t g_called = 0;  // when a name was understood
	void KeepSymbol()
	{
		const auto since = GetTickCount64() - g_called;
		const bool called = !g_hearEverything && g_called && (since < 1500 || (g_waiting && since < 10000));
		const bool show = g_openMic && (g_hearEverything || called);
		if (show) {
			ReadSymbol();
		}
		OpenMicrophoneMenu::called = called;
		OpenMicrophoneMenu::Show(show);
	}

	// Twice a second, on the game's main thread.
	void KeepMicrophone()
	{
		static std::string opened;  // who could be called when it was opened
		const bool wanted = (g_answerToName || g_hearEverything) && g_settings.active && g_inGame && !ScreenOpen() && GameWindowInFront() && GetTickCount64() >= g_openMicRetry;
		const auto who = wanted ? Reachable() : std::vector<int>{};
		if (who.empty()) {
			return CloseMicrophone();
		}
		std::string names;
		for (auto sorted = who; std::sort(sorted.begin(), sorted.end()), !sorted.empty(); sorted.pop_back()) {
			const auto& c = g_everyone[static_cast<std::size_t>(sorted.back())].c;
			for (const auto& n : c.names) {
				names += (names.empty() ? "" : ", ") + n;
			}
		}
		const auto now = (g_hearEverything ? "*" : "") + names;
		if (g_openMic && now == opened) {
			return KeepSymbol();
		}
		CloseMicrophone();
		opened = now;
		OpenMicrophoneMenu::level = 0;
		const auto id = ++g_listenTo;
		g_openMic = id;
		std::thread([id, extra = (g_hearEverything ? "\n" : names + "\n") + NamesAround(who.front())] {
			std::scoped_lock l(g_pipeGuard);
			if (!(TurnOn() && channel::SendTo(g_outbound, { channel::kPreferences, 0, ProgramSettings(), {} }) && channel::SendTo(g_outbound, { channel::kMicrophone, id, "2", extra }))) {
				g_openMicRetry = GetTickCount64() + 30000;
				g_openMic = 0;
			}
		}).detach();
	}

	// Every 20 ms, away from the main thread.
	void CoverEars()
	{
		static std::uint32_t whose = 0;
		static bool covered = false;
		const std::uint32_t id = g_openMic;
		if (whose != id) {
			whose = id;
			covered = false;
		}
		if (const bool speaking = GetTickCount64() < g_busy + 400; id && speaking != covered) {
			covered = speaking;
			std::scoped_lock l(g_pipeGuard);
			if (g_outbound != INVALID_HANDLE_VALUE) {
				channel::SendTo(g_outbound, { channel::kMicrophone, id, speaking ? "-" : "+", {} });
			}
		}
	}

	// A sentence heard by the open microphone, on the main thread.
	void HeardOpenly(std::string a_text)
	{
		const auto who = g_openMic && !ScreenOpen() ? Reachable() : std::vector<int>{};
		if (who.empty()) {
			return;
		}
		std::vector<std::string> names;
		std::vector<int> whose;  // of each name, the position in who
		for (std::size_t k = 0; k < who.size(); ++k) {
			for (const auto& n : g_everyone[static_cast<std::size_t>(who[k])].c.names) {
				names.push_back(n);
				whose.push_back(static_cast<int>(k));
			}
		}
		const int said = called::Who(a_text, names), named = said < 0 ? -1 : whose[static_cast<std::size_t>(said)];
		if (named < 0 && !g_hearEverything) {
			return;
		}
		const int i = who[static_cast<std::size_t>(std::max(named, 0))];
		const auto& t = g_everyone[static_cast<std::size_t>(i)];
		if (named >= 0 && called::OnlyTheName(a_text, t.c.names)) {  // "Hey, Curie": now say the rest
			OpenTalkBox(g_settings, t.form);
			Box::listensOnOpen = true;
			return;
		}
		// Two sentences with a pause between them are one line, when the first has no answer yet.
		static std::string last;
		static std::uint32_t lastTurn = 0;
		if (g_waiting && lastTurn && lastTurn == g_turn && g_whom == i) {
			a_text = last + " " + a_text;
		} else if (static std::minstd_rand luck{ std::random_device{}() }; named < 0 && std::uniform_int_distribution<int>(1, 100)(luck) > g_unnamedAnswered) {
			for (const int k : who) {  // nobody answers, but whoever is near heard it, and it goes along with the next line
				if (Speech(k)) {
					Store(k, "Player", a_text);
				}
			}
			logger::info("open microphone: heard and kept, not sent");  // never the text
			return;
		}
		last = a_text;
		Notify(g_settings, ("You: " + (a_text.size() > 90 ? a_text.substr(0, 90) + "..." : a_text)).c_str());
		Body::Dress(Actor(i));
		g_dressed = i;
		world::StoreGaze(Actor(i), RE::PlayerCharacter::GetSingleton());
		SayTo(i, std::move(a_text), true);
		lastTurn = g_turn;
		if (named >= 0) {
			g_called = GetTickCount64();
			KeepSymbol();
		}
		WakeVoice(t.c.id, false);
	}

	// ------------------------------------------------------------ queue of the lines (its own thread, never holds the game)
	void QueueOf()
	{
		static std::uint32_t slot = 0, wholeSlot = 0;
		std::uint32_t looked = 0;  // the last answer that already started with a glance
		// The line that started before it was whole.
		struct
		{
			std::shared_ptr<stream::Speech> f;
			std::uint32_t id{ 0 };
			std::uint64_t began{ 0 };
			std::string text;
			bool adjusted{ false };
		} play;
		int refused = 0;  // in a row
		const auto finishNow = [&](std::uint16_t a_ms, std::uint64_t a_subtitle, std::uint32_t a_id) {
			const auto now = GetTickCount64();
			g_busy = now + a_ms;
			g_subtitle = g_subtitle ? now + a_subtitle : 0;
			OnGameThread([f = std::exchange(play.f, nullptr), a_ms, a_id] {
				sound::FinishNow(f, a_id, a_ms);
				g_meeting.Spoke(0);
				if (const auto a = ActorItself(g_whom); a && a->currentProcess) {
					reinterpret_cast<void (*)(void*, float)>(RVA(0xE3B360))(a->currentProcess, 0.0F);
				}
			});
		};
		// With play.f->guard held: this file is over; if there is voice left, it is the next to play. The sound is stopped first, by its own number.
		const auto goOn = [&](std::uint16_t a_ms) {
			const auto f = play.f;
			const auto id = f->id.load();
			const bool more = play.id == g_turn && f->GoOn();
			if (more) {
				std::scoped_lock l(g_queueGuard);
				g_queueOf.push_front({ play.id, play.text, {}, 0, {}, f, false, true });
			}
			finishNow(a_ms, 400, id);
		};
		bool listening = false;
		std::uint32_t turnAtOpening = 0;
		std::uint64_t kept = 0;
		for (;;) {
			Sleep(20);
			const auto ui = RE::UI::GetSingleton();
			if (!g_inGame || !ui) {
				continue;
			}
			// While the player writes or speaks, they wait. If nothing was said in the end, they go back to what they were doing.
			if (const auto t = GetTickCount64(); Box::isOpen) {
				if (!listening) {
					listening = true;
					turnAtOpening = g_turn;
				}
				if (!ui->menuMode && t - kept >= 1000) {
					kept = t;
					OnGameThread([] { g_meeting.Keep(); });
				}
			} else if (std::exchange(listening, false) && turnAtOpening == g_turn) {
				OnGameThread([] { g_meeting.Spoke(0); });
			}
			if (ui->menuMode) {  // game paused: the sound stops too, so the clock waits along
				g_busy = g_busy ? g_busy + 20 : 0;
				g_subtitle = g_subtitle ? g_subtitle + 20 : 0;
				g_meeting.Pause(20);
				play.began += 20;
				if (static std::uint64_t shown = 0; GetTickCount64() - shown >= 250) {  // the menu is only there while the game is paused
					shown = GetTickCount64();
					OnGameThread(ShowContextUse);
				}
				std::scoped_lock l(g_scheduleGuard);
				for (auto& m : g_schedule) {
					m.when += 20;
				}
				continue;
			}
			const auto now = GetTickCount64();
			{
				std::scoped_lock l(g_scheduleGuard);
				std::erase_if(g_schedule, [&](const Marked& m) {
					if (m.id != g_turn && !m.whatIs.starts_with("step ")) {
						return true;  // the player already said something else
					}
					if (now < m.when) {
						return false;
					}
					OnGameThread([id = m.id, t = m.whatIs] { Gesture(id, t); });
					return true;
				});
			}
			if (play.f) {
				const auto keep = play.f;
				auto& f = *keep;
				const bool halted = !f.alive && !f.doesNotFit && now - play.began > 2500;
				if (play.id != g_turn && !f.finishAt) {  // the player already said something else, and the rest is not coming
					finishNow(150, 200, f.id);
				} else if (f.doesNotFit || halted) {
					// The game opened the sound another way: plays only the beginning. When that ends, the rest goes on in another file.
					std::scoped_lock l(f.guard);
					if (now - play.began >= static_cast<std::uint64_t>(f.written) * 1000 / f.rate || halted) {
						logger::warn("line bit by bit: the sound refused the rest ({}): asked for {} samples; it has {}, channels {}, bytes {}, from the disk {}, position {}",
							f.doesNotFit ? "opened another way" : "stopped", f.fits, f.opened[0], f.opened[1], f.opened[2], f.opened[3], f.opened[4]);
						if (++refused == 3) {
							g_noChunks = true;
							logger::warn("line bit by bit: refused three times in a row; back to whole sentences");
						}
						goOn(60);
					} else {
						g_busy = now + 200;
					}
				} else if (f.Finished() || now - play.began > 60000) {
					refused = 0;
					logger::info("line bit by bit: {:.1f} s, ran out of sound {} times ({:.2f} s)", f.SecondsOf(), f.times, static_cast<float>(f.lacked) / static_cast<float>(f.rate));
					std::scoped_lock l(f.guard);
					goOn(40);
				} else {
					g_busy = now + 200;
					g_subtitle = g_subtitle ? now + 1000 : 0;
					if (f.finishAt && f.alive && !play.adjusted) {  // now its length is known: the remaining gestures go to the right time
						play.adjusted = true;
						float total = 0, went = 0;
						{
							std::scoped_lock l(f.guard);
							total = static_cast<float>(f.sound.size() + f.lacked) / static_cast<float>(f.rate);
							went = static_cast<float>(f.base + f.cursor) / static_cast<float>(f.rate);
						}
						std::scoped_lock l(g_scheduleGuard);
						for (auto& m : g_schedule) {
							if (m.id == play.id && m.where >= 0) {
								m.when = now + static_cast<std::uint64_t>(std::max(0.0F, m.where * total - went) * 1000.0F);
							}
						}
						OnGameThread([missing = std::max(0.1F, total - went)] {
							if (const auto a = ActorItself(g_whom); a && a->currentProcess) {
								reinterpret_cast<void (*)(void*, float)>(RVA(0xE3B360))(a->currentProcess, missing);
							}
						});
					}
				}
			}
			if (g_face && now > g_busy + 2500) {
				g_face = false;
				OnGameThread([] {
					if (const auto a = ActorItself(g_whom); IsNearby(a)) {
						Body::Face(a, {});
					}
				});
			}
			if (static std::uint64_t step = 0; g_meeting.Active() && now - step >= 200) {
				step = now;
				OnGameThread([] { g_meeting.Step(RE::PlayerCharacter::GetSingleton()); });
			}
			if (static std::uint64_t iLooked = 0; now - iLooked >= 250) {
				iLooked = now;
				OnGameThread([] {
					Unanswered();
					AfterTalk();
					Stared();
					Liked();
					hands::Step(RE::PlayerCharacter::GetSingleton());
					AskToJoin();
					Walk();
					Happenings();
				});
			}
			if (const auto l = g_subtitle.load(); l && now >= l) {
				g_subtitle = 0;
				OnGameThread(HideSubtitle);
			}
			if (now < g_busy + 120) {
				continue;
			}
			ReadyOne p;
			{
				std::scoped_lock l(g_queueGuard);
				if (g_queueOf.empty()) {
					continue;
				}
				if (auto& u = g_queueOf.front(); !u.since || (u.come && !u.come->finishAt)) {  // the deadline only counts after the whole voice arrived
					g_queueOf.front().since = now;
				}
				p = g_queueOf.front();
				if (p.text.empty()) {  // only gestures, after the last word
					g_queueOf.pop_front();
				}
			}
			const auto mark = [&](float a_seconds) {
				const auto already = GetTickCount64();
				std::scoped_lock l(g_scheduleGuard);
				const bool gaze = std::any_of(p.gestures.begin(), p.gestures.end(), [](const auto& g) { return g.first.starts_with("look ") && g.second < 0.3F; });
				if (std::exchange(looked, p.id) != p.id && !gaze) {
					g_schedule.push_back({ already + 150, p.id, "glance" });
				}
				for (const auto& [t, where] : p.gestures) {
					g_schedule.push_back({ already + static_cast<std::uint64_t>(where * a_seconds * 1000.0F), p.id, t, where });
				}
			};
			if (p.text.empty()) {
				mark(0.0F);
				continue;
			}
			std::string file;
			float spokenSeconds = std::clamp(static_cast<float>(p.text.size()) / 14.0F, 1.5F, 12.0F);
			bool bitByBit = false;
			float total = 0;
			if (p.come) {
				const bool wholeOne = p.come->finishAt;
				{
					std::scoped_lock l(g_paceGuard, p.come->guard);
					const float has = p.come->Waiting();
					if (!wholeOne && (g_noChunks || !g_chunks || !g_pace.Can(p.text.size(), has))) {
						continue;  // gather a little more
					}
					p.sound = { p.come->rate, { p.come->sound.begin() + static_cast<std::ptrdiff_t>(p.come->base), p.come->sound.end() } };
					bitByBit = !wholeOne;
					total = std::max(has + 0.5F, g_pace.Total(p.text.size()) - static_cast<float>(p.come->base) / static_cast<float>(p.come->rate));
					if (bitByBit) {
						p.come->written = p.sound.samples.size();
						p.come->readSoFar = p.come->base + p.come->written;
						p.come->fits = std::max(stream::Fits(p.sound.rate), p.sound.samples.size() + p.sound.rate * 5);
						p.sound.samples.resize(p.come->fits);
					}
				}
				p.readyNow = true;
			}
			if (!p.sound.samples.empty()) {
				if (!p.readyNow) {
					util::Pauses(p.sound, g_settings.pauses);
					util::Volume(p.sound, g_settings.volume);
				}
				const auto name = fmt::format(FMT_STRING("slot{}.wav"), bitByBit ? slot++ % (SLOTS - WHOLE) : SLOTS - WHOLE + wholeSlot++ % WHOLE);
				if (util::SaveWav(g_dataFolder / "Sound" / "Voice" / MOD / name, p.sound)) {
					file = fmt::format(FMT_STRING("Voice\\{}\\{}"), MOD, name);
					spokenSeconds = bitByBit ? total : p.sound.SecondsOf();
				} else {
					logger::warn("could not write {}", name);
				}
			}
			g_answer = 0;
			OnGameThread([settings = g_settings, id = p.id, file, text = p.text, spokenSeconds, come = bitByBit && !file.empty() ? p.come : nullptr, whole = bitByBit || file.empty() ? nullptr : std::make_shared<const util::Wav>(p.sound), goingOn = p.goingOn] { Speech(settings, id, file, text, spokenSeconds, come, goingOn, whole); });
			for (int i = 0; i < 250 && !g_answer; ++i) {
				Sleep(10);
			}
			if (g_answer == 1) {
				if (bitByBit && !file.empty()) {
					play = { p.come, p.id, GetTickCount64(), p.text, false };
					logger::info("line bit by bit: started {} ms after the first chunk", GetTickCount64() - p.come->since);
				}
				mark(spokenSeconds);
			}
			const bool takeOut = g_answer == 1 || g_answer == 3 || now - p.since > 15000;
			if (takeOut) {
				std::scoped_lock l(g_queueGuard);
				if (!g_queueOf.empty() && g_queueOf.front().id == p.id && g_queueOf.front().text == p.text) {
					g_queueOf.pop_front();
				}
			} else {
				Sleep(250);
			}
		}
	}

	// ------------------------------------------------------------ controller
	using getstate_t = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
	getstate_t g_getState = nullptr;

	// With the box open the controller is all its own: A sends, B leaves, X talks while pressed. It counts on release, as on the keyboard,
	// and only what was pressed with it already open.
	bool ToTheBox(DWORD a_n, XINPUT_STATE& a_s)
	{
		struct StateOf
		{
			bool isOpen{ false };
			std::uint16_t before{ 0 }, inside{ 0 };
		};
		static StateOf everyone[XUSER_MAX_COUNT];
		auto& e = everyone[a_n];
		const std::uint16_t b = a_s.Gamepad.wButtons;
		if (!Box::isOpen || Box::FreeOne()) {
			// What was still pressed on closing does not leak to the game.
			e.inside &= b;
			if (e.inside) {
				a_s.Gamepad.wButtons &= ~e.inside;
				a_s.dwPacketNumber += 0x20000000;
			}
			e.isOpen = false;
			return false;
		}
		if (!e.isOpen) {
			e = { true, b, 0 };
		}
		const std::uint16_t wentDown = b & ~e.before, wentUp = static_cast<std::uint16_t>(~b & e.before) & e.inside;
		e.inside = (e.inside | wentDown) & (b | wentUp);
		std::uint32_t p = 0;
		p |= wentDown & XINPUT_GAMEPAD_X ? Box::kTalking : 0;
		p |= wentUp & XINPUT_GAMEPAD_X ? Box::kWentSilent : 0;
		p |= wentUp & XINPUT_GAMEPAD_A ? Box::kSendTo : 0;
		p |= wentUp & XINPUT_GAMEPAD_B ? Box::kExitNow : 0;
		e.inside &= b;
		e.before = b;
		if (p) {
			Box::buttons |= p;
		}
		a_s.Gamepad = {};
		a_s.dwPacketNumber += 0x20000000;
		return true;
	}

	// Nothing A would activate: not in the crosshair, not chosen by a selection mod, not on a screen that uses A.
	bool NothingMarked()
	{
		const auto ui = RE::UI::GetSingleton();
		return ui && !Option::Target() && !ui->GetMenuOpen("DialogueMenu") && !ui->GetMenuOpen("WorkshopMenu") && !ui->GetMenuOpen("VATSMenu") && !ui->GetMenuOpen("MultiActivateMenu") && !ui->GetMenuOpen("PipboyMenu");
	}

	DWORD WINAPI GetState(DWORD a_n, XINPUT_STATE* a_s)
	{
		static Shortcut shortcuts[XUSER_MAX_COUNT];
		const auto r = g_getState(a_n, a_s);
		if (r == ERROR_SUCCESS && a_s && a_n < XUSER_MAX_COUNT) {
			Box::controller = GetTickCount64();
			if (ToTheBox(a_n, *a_s)) {
				return r;
			}
			// With a menu open the game receives everything as always.
			const auto ui = RE::UI::GetSingleton();
			const std::uint16_t pairDown = ui && ui->menuMode == 0 ? g_pairOf.load() : std::uint16_t{ 0 };
			bool fired = false;
			const auto& g = a_s->Gamepad;
			const bool freeOne = pairDown == Shortcut::DOUBLE_TAP ? !(g.wButtons & Shortcut::A) || NothingMarked() : std::abs(int(g.sThumbLX)) < 10000 && std::abs(int(g.sThumbLY)) < 10000 && g.bLeftTrigger < XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
			const auto before = a_s->Gamepad.wButtons;
			a_s->Gamepad.wButtons = shortcuts[a_n].Pass(before, pairDown, GetTickCount64(), fired, freeOne);
			if (a_s->Gamepad.wButtons != before) {
				a_s->dwPacketNumber += 0x40000000;  // what the game sees changed
			}
			if (fired) {
				g_fromController = true;
			}
		}
		return r;
	}

	// XINPUT1_3.dll, ordinal 2 (XInputGetState), in the game's import table.
	bool HookController()
	{
		const auto slot = reinterpret_cast<getstate_t*>(RVA(0x2C183E8));
		const auto currentOne = *slot;
		MEMORY_BASIC_INFORMATION m{};
		if (!currentOne || !VirtualQuery(reinterpret_cast<const void*>(currentOne), &m, sizeof(m)) || !(m.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) {
			return false;
		}
		g_getState = currentOne;
		const auto fresh = reinterpret_cast<std::uintptr_t>(&GetState);
		REL::safe_write(reinterpret_cast<std::uintptr_t>(slot), &fresh, sizeof(fresh));
		return true;
	}

	bool GameWindowInFront()
	{
		DWORD p = 0;
		GetWindowThreadProcessId(GetForegroundWindow(), &p);
		return p == GetCurrentProcessId();
	}

	void Watcher()
	{
		bool before = false;
		for (std::uint32_t n = 0;; ++n) {
			Sleep(20);
			CoverEars();
			if (n % 10 == 0 && g_inGame) {
				OnGameThread([] {
					if (const auto ui = RE::UI::GetSingleton(); ui && !ui->menuMode) {
						Option::Refresh();
					}
				});
			}
			if (n % 25 == 0 && (g_openMic || ((g_answerToName || g_hearEverything) && g_inGame))) {
				OnGameThread(KeepMicrophone);
			}
			if (n % 50 == 0) {
				ReadPreferences();
				if (static std::atomic<bool> posted{ false }; g_inGame && !posted) {
					OnGameThread([] {
						if (!posted && Option::TurnOn()) {
							posted = true;
							logger::info("option to talk: on");
						}
					});
				}
			}
			if (const auto ui = RE::UI::GetSingleton(); g_chosen && ui && !ui->menuMode) {
				OnGameThread([settings = g_settings, f = g_chosen.exchange(0)] { OpenTalkBox(settings, f); });
			}
			const bool now = (GetAsyncKeyState(g_settings.keyCode) & 0x8000) != 0;
			// On releasing the key, so its letter does not fall into the box.
			const bool pressed = (!now && before) || g_fromController.exchange(false);
			before = now;
			if (pressed && g_settings.active && g_inGame && GameWindowInFront()) {
				OnGameThread([settings = g_settings] {
					if (Box::isOpen && Box::symbol) {
						Box::FinishNow();  // the same shortcut says they are done talking
					} else {
						OpenTalkBox(settings);
					}
				});
			}
		}
	}

	// ------------------------------------------------------------ "AI Key" button of the menu
	// The key is pasted in the program's window and goes straight to the Windows vault: it never enters the game or the menu.
	// A window of the program beside, on top of the game.
	void OpenModWindow(const std::wstring& a_request)
	{
		const auto exe = Program().wstring();
		auto line = L"\"" + exe + L"\" " + a_request + L" /data \"" + Personal().wstring() + L"\"" + BundledVoice();
		STARTUPINFOW si{};
		si.cb = sizeof(si);
		PROCESS_INFORMATION pi{};
		if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
			logger::error("could not open the window (error {})", GetLastError());
			return;
		}
		AllowSetForegroundWindow(pi.dwProcessId);
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
	}
	std::wstring LetGo(const std::string& a_s) { return { a_s.begin(), a_s.end() }; }  // only addresses, names and numbers

	// The program has a single window: key, plan and microphone are sections of it. It takes the current settings, and the color of the game's menus, softened.
	void OpenSection(const wchar_t* a_sectionOf)
	{
		std::string bare = "Window.title=Full AI Companions\nWindow.color=84,186,92";
		std::istringstream f(ProgramSettings());
		for (std::string l; std::getline(f, l);) {
			if ((l.starts_with("Microphone.") || l.starts_with("Model.") || l.starts_with("Voice.backend=")) && l.find('"') == std::string::npos) {
				bare += "\n" + l;
			}
		}
		OpenModWindow(L"/window "s + a_sectionOf + L" /settings \"" + LetGo(bare) + L"\"");
	}
	class OpenKeyWindow : public RE::Scaleform::GFx::FunctionHandler
	{
	public:
		void Call(const Params&) override { OpenSection(L"service"); }
	};
	class MicrophoneOpener : public RE::Scaleform::GFx::FunctionHandler
	{
	public:
		void Call(const Params&) override { OpenSection(L"microphone"); }
	};

	// "Open Folder" button: Documents\My Games\Fallout4\FullAICompanions, where the voices and the engine are.
	class OpenFolder : public RE::Scaleform::GFx::FunctionHandler
	{
	public:
		void Call(const Params&) override
		{
			std::thread([] {
				if (const auto p = Personal(); !p.empty()) {
					std::error_code ec;
					fs::create_directories(p / "voices", ec);
					ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
				}
			}).detach();
		}
	};

	// The MCM only hides by a switch: this one keeps whether the current service accepts temperature. Reads and writes in the MCM itself, which has not saved the file yet.
	class ServiceChanged : public RE::Scaleform::GFx::FunctionHandler
	{
	public:
		void Call(const Params& a_p) override
		{
			const auto m = a_p.movie ? a_p.movie->asMovieRoot.get() : nullptr;
			if (!m) {
				return;
			}
			RE::Scaleform::GFx::Value q[3], n, e;
			q[0] = "FullAICompanions";
			q[1] = "iService:General";
			if (!m->Invoke("root.mcm.GetModSettingInt", &n, q, 2)) {
				logger::warn("menu: could not read the service");
				return;
			}
			q[1] = "sAddress:General";
			m->Invoke("root.mcm.GetModSettingString", &e, q, 2);
			const int service = n.IsNumber() ? static_cast<int>(n.GetNumber()) : n.IsInt() || n.IsUInt() ? Whole(n) : 0;
			const bool valid = util::AcceptsTemperature(service, e.IsString() ? std::string(e.GetString()) : std::string());
			q[1] = "bTemperatureCounts:General";
			q[2] = valid;
			const bool ok = m->Invoke("root.mcm.SetModSettingBool", nullptr, q, 3);
			logger::info("menu: service {}, temperature {}{}", service, valid ? "shown" : "hidden", ok ? "" : " (could not keep it)");
		}
	};

	bool F4SEAPI InTheMenu(RE::Scaleform::GFx::Movie* a_film, RE::Scaleform::GFx::Value* a_v)
	{
		const auto m = a_film ? a_film->asMovieRoot.get() : nullptr;
		if (m && a_v) {
			// live until the game closes
			static OpenKeyWindow* key = new OpenKeyWindow;
			static OpenFolder* folder = new OpenFolder;
			static MicrophoneOpener* microphone = new MicrophoneOpener;
			static ServiceChanged* changed = new ServiceChanged;
			RE::Scaleform::GFx::Value a, b, c, d;
			m->CreateFunction(&a, key);
			m->CreateFunction(&b, folder);
			m->CreateFunction(&c, microphone);
			a_v->SetMember("OpenKeyWindow", a);
			a_v->SetMember("OpenFolder", b);
			a_v->SetMember("OpenMicrophone", c);
			m->CreateFunction(&d, changed);
			a_v->SetMember("ServiceChanged", d);
		}
		return true;
	}

	// The box uses the color the player chose for the screen.
	void ScreenColor()
	{
		wchar_t docs[MAX_PATH]{};
		if (FAILED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, docs))) {
			return;
		}
		const auto ini = (fs::path(docs) / "My Games" / "Fallout4" / "Fallout4Prefs.ini").wstring();
		const auto read = [&](const wchar_t* k, UINT d) { return std::min<UINT>(GetPrivateProfileIntW(L"Interface", k, static_cast<int>(d), ini.c_str()), 255); };
		wchar_t strong[16]{};
		GetPrivateProfileStringW(L"MAIN", L"fHUDOpacity", L"1", strong, 16, ini.c_str());
		Box::strong = std::clamp(static_cast<float>(_wtof(strong)), 0.2F, 1.0F);
		Box::colorOf = (read(L"iHUDColorR", 26) << 16) | (read(L"iHUDColorG", 255) << 8) | read(L"iHUDColorB", 128);
	}

	void OnMessage(F4SE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) {
			return;
		}
		switch (a_msg->type) {
		case F4SE::MessagingInterface::kGameDataReady:
			{
				static std::once_flag single;
				std::call_once(single, [] {
					ScreenColor();
					LoadCompanions();
					world::g_robotLock = Form(0x8BF6, "DLCRobot.esm");  // DLC01_Ability_Lockpicking and _Hacking; 0 without the DLC
					world::g_robotTerminal = Form(0x8BF5, "DLCRobot.esm");
					{
						std::vector<std::string> ourOnes;
						for (int i = 0; i < SLOTS; ++i) {
							ourOnes.push_back(fmt::format(FMT_STRING("Sound\\Voice\\{}\\slot{}.wav"), MOD, i));
						}
						g_noChunks = !sound::Install(ourOnes);
						logger::info("line bit by bit: {}", g_noChunks ? "another mod already touched it; the voice waits for the whole sentence" : "ready");
					}
					radio::Prepare(g_dataFolder);
					Box::RegisterAll();
					OpenMicrophoneMenu::Register();
					events::TurnOn();
					Option::serve = OptionSuits;
					remarks::decide = Decide;
					remarks::ask = [](RE::Actor* a_it, remarks::Request a_p) {
						OnGameThread([i = Which(a_it), p = std::move(a_p)] { Remark(i, p); });
					};
					remarks::opinion = TakeOutOpinion;
					world::g_hands = hands::Say;
					hands::release = [] { g_meeting.Release("going to cook"); };
					hands::still = [](std::uint64_t a_ms) { g_meeting.Quiet(a_ms); };
					hands::callOut = [](RE::Actor* a_it) {
						g_meeting.Begin(a_it);
						g_meeting.ComeOver();
					};
					remarks::repeatedOne = [](const std::string& a_k) { if (facts::PickedUp(a_k)) { return true; } const auto g = facts::AlreadyCounts(a_k); return g < facts::GROUPS && events::Wants(static_cast<facts::Group>(g)); };
					remarks::note = [](RE::Actor* a_it, remarks::Request a_p) {
						OnGameThread([i = Which(a_it), t = std::move(a_p.remarkNote)] {
							if (i < 0 || !g_inGame) {
								return;
							}
							const auto where = Where(RE::PlayerCharacter::GetSingleton());
							std::scoped_lock l(g_memoryGuard);
							const bool fresh = g_heard[g_everyone[static_cast<std::size_t>(i)].c.id].Note(t, where);
							logger::info("kept to themselves: {}", fresh ? "noted" : "already noted");
						});
					};
					Option::onChoose = [](std::uint32_t a_f) { OnGameThread([settings = g_settings, a_f] { OpenTalkBox(settings, a_f); }); };
					std::thread(Watcher).detach();
					std::thread(QueueOf).detach();
				});
				break;
			}
		case F4SE::MessagingInterface::kPreLoadGame:
			g_inGame = false;
			CloseMicrophone();
			if (Box::isOpen) {
				Box::Display(false);
			}
			g_busy = 0;
			g_chosen = 0;
			g_subtitle = 0;
			g_waiting = 0;
			g_meeting.Forget();
			hands::Forget();
			g_face = false;
			{
				std::scoped_lock l(g_scheduleGuard);
				g_schedule.clear();
			}
			world::g_list.clear();
			world::g_done.clear();
			g_wish = {};
			g_trail.clear();
			events::Forget();
			g_facts.clear();
			ForgetEverything();
			Send({ channel::kForget, ++g_turn, {}, {} });
			break;
		case F4SE::MessagingInterface::kNewGame:
			ForgetEverything();
			events::Begin();
			g_inGame = true;
			PrepareVoices();
			break;
		case F4SE::MessagingInterface::kPostLoadGame:
			events::Begin();
			g_inGame = true;
			PrepareVoices();
			break;
		default:
			break;
		}
	}
}

extern "C" DLLEXPORT bool F4SEAPI F4SEPlugin_Query(const F4SE::QueryInterface* a_f4se, F4SE::PluginInfo* a_info)
{
	auto path = logger::log_directory();
	if (!path) {
		return false;
	}
	*path /= fmt::format(FMT_STRING("{}.log"), Version::PROJECT);
	auto log = std::make_shared<spdlog::logger>("global log"s, std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true));
	log->set_level(spdlog::level::info);
	log->flush_on(spdlog::level::info);
	spdlog::set_default_logger(std::move(log));
	spdlog::set_pattern("[%H:%M:%S.%e] %v"s);
	logger::info("{} v{}", Version::PROJECT, Version::NAME);
	a_info->infoVersion = F4SE::PluginInfo::kVersion;
	a_info->name = Version::PROJECT.data();
	a_info->version = 1;
	return !a_f4se->IsEditor() && a_f4se->RuntimeVersion() == F4SE::RUNTIME_1_10_163;
}

extern "C" DLLEXPORT bool F4SEAPI F4SEPlugin_Load(const F4SE::LoadInterface* a_f4se)
{
	F4SE::Init(a_f4se);
	wchar_t exe[MAX_PATH]{};
	GetModuleFileNameW(nullptr, exe, MAX_PATH);
	g_dataFolder = fs::path(exe).parent_path() / "Data";
	InstallHooks();
	logger::info("controller: {}", HookController() ? "on" : "could not find where the controller is read");
	F4SE::GetMessagingInterface()->RegisterListener(OnMessage);
	if (const auto s = F4SE::GetSerializationInterface()) {
		const_cast<F4SE::SerializationInterface*>(s)->SetUniqueID('FAIC');  // the library forgot the const
		s->SetRevertCallback(OnClear);
		s->SetSaveCallback(OnSave);
		s->SetLoadCallback(OnLoad);
	}
	if (const auto e = F4SE::GetScaleformInterface()) {
		e->Register(MOD, InTheMenu);
	}
	logger::info("plugin ready");
	return true;
}
