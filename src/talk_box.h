#pragma once
// Text box: a menu of the game itself that receives the keys like the console. Pausing the game is the player's choice.
// The SWF comes empty (tools/empty_swf.py); background and texts are created from here.
// With the microphone on, the box shows a microphone on the left: dim = closed, lit with bars = listening, running dots = writing.
// With the voice symbol on there is no box: only a microphone with bars, in the color of the screen, while the player talks. Without a pause, the game goes on with all the buttons.
#include "edit.h"

#include <atomic>
#include <functional>
#include <mutex>

// Where the compass is now, on the 1280x720 stage. HUD mods move it and change its size, so it is asked every time. Without an answer, its place in the original game.
namespace compass
{
	struct Place
	{
		double right{ 640.0 + 180.0 }, middle{ 684.0 - 24.0 - 8.0 };
	};
	// x, y and the scale of one piece of the HUD. The kinds of number in the header do not match the game's: 3 = whole, 4 = whole and positive, 5 = with decimals.
	inline bool Read(RE::Scaleform::GFx::Movie& a_hud, const char* a_piece, double (&a_out)[4])
	{
		RE::Scaleform::GFx::Value o, v;
		if (!a_hud.GetVariable(&o, a_piece) || !o.IsObject()) {
			return false;
		}
		int i = 0;
		for (const char* k : { "x", "y", "scaleX", "scaleY" }) {
			if (!o.GetMember(k, &v)) {
				return false;
			}
			const auto raw = reinterpret_cast<const std::byte*>(&v);
			const auto kind = *reinterpret_cast<const std::int32_t*>(raw + 0x08);
			if (kind < 3 || kind > 5) {
				return false;
			}
			a_out[i++] = kind == 5 ? *reinterpret_cast<const double*>(raw + 0x10) : *reinterpret_cast<const std::int32_t*>(raw + 0x10);
		}
		return true;
	}
	inline Place Find()
	{
		static const RE::BSFixedString hud{ "HUDMenu" };
		const auto ui = RE::UI::GetSingleton();
		const auto menu = ui ? ui->GetMenu(hud) : nullptr;
		double group[4]{}, own[4]{};
		if (!menu || !menu->uiMovie || !Read(*menu->uiMovie, "root.BottomCenterGroup_mc", group) || !Read(*menu->uiMovie, "root.BottomCenterGroup_mc.CompassWidget_mc", own)) {
			return {};
		}
		// Its marks reach 180 to each side; the bar is 8 high and its marks rise above it.
		const Place r{ group[0] + (own[0] + 180.0 * own[2]) * group[2], group[1] + (own[1] - 8.0 * own[3]) * group[3] };
		const bool onScreen = r.right > 0 && r.right < 1500 && r.middle > 0 && r.middle < 720;
		static bool said = false;
		if (!std::exchange(said, true)) {
			logger::info("compass: ends at {:.0f}, {:.0f} of 1280x720{}", r.right, r.middle, onScreen ? "" : "; off the screen, using the original place");
		}
		return onScreen ? r : Place{};
	}
}

// The microphone drawn with lines, bars on both sides and the short shadow the game's own texts have.
class MicrophoneIcon
{
public:
	enum class State
	{
		kIdle,
		kListening,
		kWriting
	};
	using Value = RE::Scaleform::GFx::Value;

	bool Create(RE::Scaleform::GFx::Movie& a_movie, Value& a_parent, double a_x, double a_y, double a_scale = 1.0)
	{
		a_movie.asMovieRoot.get()->CreateObject(&shape, "flash.display.Shape");
		if (!shape.IsObject() || !shape.GetMember("graphics", &pen) || !pen.IsObject()) {
			return false;
		}
		shape.SetMember("x", Value(a_x));
		shape.SetMember("y", Value(a_y));
		shape.SetMember("scaleX", Value(a_scale));
		shape.SetMember("scaleY", Value(a_scale));
		return a_parent.Invoke("addChild", nullptr, &shape, 1);
	}
	// Small and narrow. Beside the compass, or a_x and a_y from 0 to 1, across the screen.
	// The 1280x720 stage sits in the middle: a wider (21:9) or taller (16:10) screen has room around it.
	bool CreateOnScreen(RE::Scaleform::GFx::Movie& a_movie, bool a_compass, double a_x, double a_y, double a_scale)
	{
		Value root;
		if (!a_movie.asMovieRoot || !a_movie.GetVariable(&root, "root") || !root.IsObject()) {
			return false;
		}
		constexpr double SMALL = 0.55;  // the HUD's own icons are about this big
		a_scale *= SMALL;
		bars = 3;
		firstBar = 19;
		if (a_compass) {
			const auto c = compass::Find();
			return Create(a_movie, root, c.right + 6 + 32 * a_scale, c.middle + 4 * a_scale, a_scale);  // it is drawn from 26 above to 18 below its center
		}
		RECT t{};
		GetClientRect(GetForegroundWindow(), &t);
		const double wide = t.right > 0 && t.bottom > 0 ? std::clamp(static_cast<double>(t.right) / t.bottom, 1.0, 4.0) : 16.0 / 9.0;
		return Create(a_movie, root, 640.0 + (a_x - 0.5) * std::max(1280.0, 720.0 * wide), 360.0 + (a_y - 0.5) * std::max(720.0, 1280.0 / wide), a_scale);
	}
	// a_level: 0 to 100. Draws again only when something changed.
	void Draw(float a_dt, State a_state, int a_level, std::uint32_t color, float a_alpha)
	{
		clock += a_dt;
		const bool writing = a_state == State::kWriting;
		const float target = a_state == State::kListening ? static_cast<float>(std::max(a_level, 0)) / 100.0F : 0.0F;
		bar += (target - bar) * std::min(1.0F, a_dt * (target > bar ? 18.0F : 7.0F));
		const int now = static_cast<int>(bar * 60.0F) + (writing ? 100 + static_cast<int>(clock * 5.0F) % 4 : 0) + 1000 * static_cast<int>(a_alpha * 100.0F);
		if (now == drawn) {
			return;
		}
		drawn = now;
		pen.Invoke("clear");
		// Every filled piece first: once a line style is on, the game draws lines around and between the fills too.
		for (const int step : { 0, 1, 2, 3 }) {
			const bool shadow = step % 2 == 0, lines = step >= 2;
			const double d = shadow ? 1.6 : 0.0, alpha = (shadow ? 0.55 : 1.0) * a_alpha;
			const std::uint32_t c = shadow ? 0x000000 : color;
			const auto call = [&](const char* f, std::initializer_list<double> a) {
				Value v[6];
				UINT n = 0;
				for (const auto x : a) {
					v[n++] = Value(x);
				}
				pen.Invoke(f, nullptr, v, n);
			};
			const auto fill = [&](double x, double y, double l, double a, double r) {
				const Value p[]{ c, alpha };
				pen.Invoke("beginFill", nullptr, p, 2);
				r > 0 ? call("drawRoundRect", { x + d, y + d, l, a, r, r }) : call("drawRect", { x + d, y + d, l, a });
				pen.Invoke("endFill");
			};
			if (!lines) {
				fill(-7, -26, 14, 28, 14);
				for (int i = 0; i < bars; ++i) {
					constexpr double height[]{ 0.75, 1.0, 0.6, 0.85, 0.45 };
					// Writing: a wave of dots runs outwards. Listening: the height is the volume of the voice.
					const double a = writing ? (static_cast<int>(clock * 5.0F) % 4 == i ? 8.0 : 3.0) : 3.0 + 31.0 * height[i] * bar;
					for (const double side : { -1.0, 1.0 }) {
						fill(side * (firstBar + (bars < 5 ? 6.0 : 7.0) * i) - 1.5, -5.0 - a / 2, 3, a, 0);
					}
				}
				continue;
			}
			const Value p[]{ 2.5, c, alpha };
			pen.Invoke("lineStyle", nullptr, p, 3);
			call("moveTo", { -13 + d, -9 + d });
			call("lineTo", { -13 + d, -4 + d });
			call("curveTo", { -13 + d, 9 + d, 0 + d, 9 + d });
			call("curveTo", { 13 + d, 9 + d, 13 + d, -4 + d });
			call("lineTo", { 13 + d, -9 + d });
			call("moveTo", { 0 + d, 9 + d });
			call("lineTo", { 0 + d, 17 + d });
			call("moveTo", { -8 + d, 17 + d });
			call("lineTo", { 8 + d, 17 + d });
		}
	}

private:
	Value pen, shape;
	float bar{ 0 }, clock{ 0 };
	int drawn{ -1 }, bars{ 5 };
	double firstBar{ 24.0 };
};

class Box : public RE::IMenu
{
public:
	static constexpr const char* MENU_ID = "FullAICompanionsTalkMenu";

	// Filled in by main.cpp. All on the game's main thread.
	static inline std::function<void(std::string)> onSend;
	static inline std::string title;
	static inline bool dictated{ false };  // part of the text came from the microphone
	static inline std::uint32_t colorOf{ 0x1AFF80 };
	static inline std::function<void(const char*)> onSpeak;  // microphone: "1" start, "0" I am done, "x" never mind
	static inline std::function<void(std::string)> onError;   // only from the symbol, which has nowhere to write
	// From the MCM, read every time it opens.
	static inline bool microphone{ false };
	static inline bool pause{ true };
	static inline bool onItsOwn{ true };   // stops when the player goes quiet
	static inline bool sends{ true };     // and sends without waiting for them
	static inline float check{ 1.0F };  // seconds with the text in the box before sending
	static inline bool listensOnOpen{ true };   // opens listening
	static inline bool symbol{ false };  // without a box
	static inline bool byCompass{ true };  // the symbol; if not, at symbolX and symbolY
	static inline float symbolSize{ 1.0F }, symbolX{ 0.5F }, symbolY{ 0.72F }, strong{ 1.0F };

	// From the controller (another thread) to the box: served every frame.
	enum Button : std::uint32_t
	{
		kSendTo = 1,
		kExitNow = 2,
		kTalking = 4,
		kWentSilent = 8
	};
	static inline std::atomic<bool> isOpen{ false };
	static inline std::atomic<std::uint32_t> words{ 0 };  // goes up with each letter typed and each speech understood: open and silent, it stays
	static inline std::atomic<std::uint32_t> buttons{ 0 };
	static inline std::atomic<std::uint64_t> controller{ 0 };  // last time a controller answered the game
	static bool HasController() { return GetTickCount64() - controller < 3000; }

	// Only the symbol, with the game running: the buttons still belong to the game.
	static bool FreeOne() { return symbol && !pause; }
	// The shortcut again, with the symbol on the screen: I am done.
	static void FinishNow() { buttons |= kSendTo; }

	// Ten times a second while the microphone is open; -1 = it stopped and is writing.
	static void Volume(int a_n) { volume = a_n; }

	// Answer from the microphone: the text heard, or why it did not work.
	static void HeardThis(std::string a_content, std::string a_errorText)
	{
		std::scoped_lock l(guard);
		heard = std::move(a_content);
		errorText = std::move(a_errorText);
		arrived = true;
	}

	static void RegisterAll()
	{
		if (const auto ui = RE::UI::GetSingleton()) {
			ui->RegisterMenu(MENU_ID, [](const RE::UIMessage&) -> RE::IMenu* { return new Box(); });
		}
	}
	static void Display(bool a_show)
	{
		if (const auto q = RE::UIMessageQueue::GetSingleton()) {
			q->AddMessage(MENU_ID, a_show ? RE::UI_MESSAGE_TYPE::kShow : RE::UI_MESSAGE_TYPE::kHide);
		}
	}

	Box()
	{
		using F = RE::UI_MENU_FLAGS;
		if (FreeOne()) {
			menuFlags.set(F::kAllowSaving);
		} else {
			menuFlags.set(F::kUsesMenuContext, F::kDisablePauseMenu, F::kModal);
		}
		if (pause) {
			menuFlags.set(F::kPausesGame);
		}
		depthPriority = RE::UI_DEPTH_PRIORITY::kDebug;
		const auto g = RE::BSScaleformManager::GetSingleton();
		readyOne = g && g->LoadMovie(*this, uiMovie, "FullAICompanionsTalk", nullptr, RE::Scaleform::GFx::Movie::ScaleModeType::kShowAll, 0.0F) && uiMovie && (symbol ? icon.CreateOnScreen(*uiMovie, byCompass, symbolX, symbolY, symbolSize) : Assemble());
		dictated = false;
		if (!readyOne) {
			logger::error("text box: could not build it");
		}
		{
			std::scoped_lock l(guard);
			arrived = false;
		}
		volume = 0;
		buttons = 0;
		isOpen = readyOne;
	}
	~Box() override
	{
		isOpen = false;
		LetGo();
		Keyboard(false);
	}

	RE::UI_MESSAGE_RESULTS ProcessMessage(RE::UIMessage& a_m) override
	{
		using R = RE::UI_MESSAGE_RESULTS;
		switch (*a_m.type) {
		case RE::UI_MESSAGE_TYPE::kShow:
			if (!readyOne) {
				return R::kIgnore;
			}
			if (!symbol) {
				Keyboard(true);
			}
			return R::kHandled;
		case RE::UI_MESSAGE_TYPE::kHide:
		case RE::UI_MESSAGE_TYPE::kForceHide:
			Keyboard(false);
			return R::kHandled;
		case RE::UI_MESSAGE_TYPE::kScaleformEvent:
			if (const auto d = static_cast<const RE::BSUIScaleformData*>(a_m.QData()); d && d->scaleformEvent && !closing) {
				Event(reinterpret_cast<const std::uint32_t*>(d->scaleformEvent));
			}
			return R::kHandled;
		default:
			return IMenu::ProcessMessage(a_m);
		}
	}

	void AdvanceMovie(float a_dt, std::uint64_t a_t) override
	{
		clockTime += a_dt;
		if (std::exchange(newOne, false) && (symbol || listensOnOpen)) {
			Begin();
			byItself = hear == Hear::kYes;
		}
		Serve();
		if (volume < 0 && hear == Hear::kYes) {
			hear = Hear::kWriteDown;  // the program stopped by itself
		}
		if (symbol) {
			DrawIcon(a_dt);
			return IMenu::AdvanceMovie(a_dt, a_t);
		}
		if (microphone) {
			DrawIcon(a_dt);
		}
		if (sendAt && GetTickCount64() >= sendAt) {
			SendTo();
		}
		const bool lit = static_cast<int>(clockTime * 2.0F) % 2 == 0;
		if (changed || lit != before) {
			before = lit;
			changed = false;
			const auto s = line.WithCursor(lit);
			field.SetMember("text", ValueOf(s.c_str()));
		}
		if (const auto d = Hint(); d != hint) {
			hint = d;
			footer.SetMember("text", ValueOf(hint.c_str()));
		}
		IMenu::AdvanceMovie(a_dt, a_t);
	}

private:
	using ValueOf = RE::Scaleform::GFx::Value;

	Edition line;
	ValueOf field, footer;
	std::string hint;
	float clockTime{ 0 };
	bool readyOne{ false }, typing{ false }, hold{ false }, closing{ false }, changed{ true }, before{ false };
	bool enter{ false }, esc{ false };
	enum class Hear
	{
		kNotThis,
		kYes,
		kWriteDown
	};
	Hear hear{ Hear::kNotThis };
	bool newOne{ true }, tab{ false };
	bool byItself{ false };       // the listening opened with the box, without the player pressing the talk button
	std::uint64_t since{ 0 };    // when the listening started
	std::uint64_t sendAt{ 0 };  // 0 = only when the player says so
	MicrophoneIcon icon;
	std::string problem;

	static inline std::mutex guard;
	static inline std::string heard, errorText;
	static inline bool arrived{ false };
	static inline std::atomic<int> volume{ 0 };

	void DrawIcon(float a_dt)
	{
		using S = MicrophoneIcon::State;
		icon.Draw(a_dt, hear == Hear::kYes ? S::kListening : hear == Hear::kWriteDown ? S::kWriting : S::kIdle, volume, colorOf, symbol ? strong : hear == Hear::kNotThis ? 0.35F : 1.0F);
	}

	// With a controller connected, only its buttons; without one, only the keys.
	std::string Hint() const
	{
		const bool c = HasController();
		if (hear == Hear::kYes) {
			return std::string(byItself ? "Listening... speak or type" : "Listening...") + (onItsOwn ? c ? "    X) Done" : "    Tab) Done" : "");
		}
		if (hear == Hear::kWriteDown) {
			return "Writing it down...";
		}
		if (sendAt) {
			return c ? "Sending...    X) Say it again    B) Never mind" : "Sending...    Any key) Edit first    Esc) Never mind";
		}
		const std::string speech = !microphone ? "" : std::string(onItsOwn ? "" : "Hold ") + (c ? "X) Speak    " : "Tab) Speak    ");
		return (problem.empty() ? "" : problem + "    ") + speech + (c ? "A) Say it    B) Never mind" : "Enter) Say it    Esc) Never mind");
	}

	void Begin()
	{
		if (hear != Hear::kNotThis || !microphone || closing) {
			return;
		}
		hear = Hear::kYes;
		byItself = false;
		sendAt = 0;
		volume = 0;
		since = GetTickCount64();
		problem.clear();
		if (onSpeak) {
			onSpeak("1");
		}
	}
	void Stop()
	{
		if (hear == Hear::kYes) {
			hear = Hear::kWriteDown;
			if (onSpeak) {
				onSpeak("0");
			}
		}
	}
	void LetGo()
	{
		if (std::exchange(hear, Hear::kNotThis) != Hear::kNotThis && onSpeak) {
			onSpeak("x");
		}
	}
	// When it stops by itself: one touch starts, another ends it early. Holding to talk works too.
	void Press() { onItsOwn && hear == Hear::kYes ? Stop() : Begin(); }
	void Release()
	{
		if (!onItsOwn || GetTickCount64() - since > 600) {
			Stop();
		}
	}

	void SendTo()
	{
		if (hear != Hear::kNotThis) {
			return;  // the text is still coming
		}
		if (auto t = line.Text(); !t.empty()) {
			CloseIt();
			if (onSend) {
				onSend(std::move(t));
			}
		}
	}

	void Serve()
	{
		if (const auto b = buttons.exchange(0); b && !closing) {
			if (b & kTalking) {
				Press();
			}
			if (b & kWentSilent) {
				Release();
			}
			if (b & kExitNow) {
				CloseIt();
			} else if (b & kSendTo) {
				symbol ? Stop() : SendTo();
			}
		}
		std::unique_lock l(guard);
		if (!std::exchange(arrived, false) || hear == Hear::kNotThis) {
			return;
		}
		const auto spoken = heard, failure = errorText;
		l.unlock();
		hear = Hear::kNotThis;
		if (symbol) {
			CloseIt();
			if (spoken.empty()) {
				if (onError) {
					onError(failure);
				}
			} else if (onSend) {
				dictated = true;
				onSend(spoken);
			}
			return;
		}
		problem = std::exchange(byItself, false) && failure == "I did not hear you." ? "" : failure;  // whoever opened the box to type does not need to know this
		const int n = MultiByteToWideChar(CP_UTF8, 0, spoken.c_str(), -1, nullptr, 0);
		std::wstring w(static_cast<std::size_t>(std::max(n, 1)), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, spoken.c_str(), -1, w.data(), n);
		line.Dictate(w.c_str());
		dictated = dictated || !spoken.empty();
		words += !spoken.empty();
		changed = true;
		if (sends && !spoken.empty()) {
			sendAt = GetTickCount64() + static_cast<std::uint64_t>(check * 1000.0F);
		}
	}

	// While the counter is above zero the game treats the keyboard as text (the console does the same).
	void Keyboard(bool a_turnOn)
	{
		if (const auto c = RE::ControlMap::GetSingleton(); c && a_turnOn != typing) {
			typing = a_turnOn;
			c->byTextEntryCount = static_cast<std::int8_t>(std::max(0, c->byTextEntryCount + (a_turnOn ? 1 : -1)));
		}
		// With the game running, the character stands still: what is typed and the mouse cannot move them.
		if (const auto p = RE::PlayerControls::GetSingleton(); p && a_turnOn != hold && (hold || (!pause && !p->blockPlayerInput))) {
			hold = a_turnOn;
			p->blockPlayerInput = a_turnOn;
			p->data.moveInputVec = p->data.lookInputVec = {};
		}
	}

	void CloseIt()
	{
		LetGo();
		sendAt = 0;
		closing = true;
		Display(false);
	}

	// Scaleform event: [0] type (5 key down, 6 key up, 29 letter), [2] code.
	void Event(const std::uint32_t* a_e)
	{
		const auto kind = a_e[0], codeOf = a_e[2];
		changed = true;
		clockTime = 0;  // the cursor stays lit while typing
		if (kind == 5 || kind == 29) {
			sendAt = 0;  // wants to correct
		}
		if (kind == 29 && hear == Hear::kYes && codeOf != 9 && codeOf != 13 && codeOf != 27) {
			LetGo();  // started typing: closes the microphone
			problem.clear();
		}
		if (kind == 29) {
			words += codeOf >= 32 || codeOf == 22;
			if (codeOf == 8) {
				line.ComeBack();
			} else if (codeOf == 22) {
				Paste();
			} else {
				line.Letter(codeOf);
			}
		} else if (kind == 5) {
			switch (codeOf) {
			case 0x0D: enter = true; break;
			case 0x1B: esc = true; break;
			case 0x09:
				if (!std::exchange(tab, true)) {  // the key repeats while it is held
					Press();
				}
				break;
			case 0x25: line.Walk(-1); break;
			case 0x27: line.Walk(1); break;
			case 0x24: line.StartOf(); break;
			case 0x23: line.Final(); break;
			case 0x2E: line.Erase(); break;
			default: break;
			}
		} else if (kind == 6) {
			// Only on release, and only if it went down in here: the key does not leak to the game, nor come from before.
			if (codeOf == 0x1B && esc) {
				CloseIt();
			} else if (codeOf == 0x0D && enter) {
				enter = false;
				symbol ? Stop() : SendTo();
			} else if (codeOf == 0x09) {
				tab = false;
				Release();
			}
		}
	}

	void Paste()
	{
		if (!OpenClipboard(nullptr)) {
			return;
		}
		if (const auto h = GetClipboardData(CF_UNICODETEXT)) {
			if (const auto p = static_cast<const wchar_t*>(GlobalLock(h))) {
				line.Paste(p);
				GlobalUnlock(h);
			}
		}
		CloseClipboard();
	}

	bool Text(ValueOf& a_root, ValueOf& a_field, double a_x, double a_y, double a_l, double a_it, double a_sizeOf, const char* a_side, const char* a_t, double a_opacity)
	{
		const auto m = uiMovie->asMovieRoot.get();
		ValueOf f;
		const ValueOf arg[]{ "$MAIN_Font", a_sizeOf, colorOf };
		m->CreateObject(&a_field, "flash.text.TextField");
		m->CreateObject(&f, "flash.text.TextFormat", arg, 3);
		if (!a_field.IsObject() || !f.IsObject()) {
			return false;
		}
		f.SetMember("align", ValueOf(a_side));
		a_field.SetMember("x", ValueOf(a_x));
		a_field.SetMember("y", ValueOf(a_y));
		a_field.SetMember("width", ValueOf(a_l));
		a_field.SetMember("height", ValueOf(a_it));
		a_field.SetMember("selectable", ValueOf(false));
		a_field.SetMember("multiline", ValueOf(true));
		a_field.SetMember("wordWrap", ValueOf(true));
		a_field.SetMember("alpha", ValueOf(a_opacity));
		a_field.SetMember("defaultTextFormat", f);
		a_field.SetMember("text", ValueOf(a_t));
		return a_root.Invoke("addChild", nullptr, &a_field, 1);
	}

	// Stage of 1280x720, centered in any screen ratio.
	bool Assemble()
	{
		const auto m = uiMovie->asMovieRoot.get();
		ValueOf root, background, g;
		if (!m || !uiMovie->GetVariable(&root, "root") || !root.IsObject()) {
			logger::error("text box: the movie has no root");
			return false;
		}
		constexpr double X = 230, Y = 500, L = 820, A = 150;
		m->CreateObject(&background, "flash.display.Shape");
		if (!background.IsObject() || !background.GetMember("graphics", &g) || !g.IsObject()) {
			logger::error("text box: no background");
			return false;
		}
		const auto filled = [&](std::uint32_t a_c, double a_f, double x, double y, double l, double a) {
			const ValueOf p[]{ a_c, a_f };
			const ValueOf r[]{ x, y, l, a };
			g.Invoke("beginFill", nullptr, p, 2);
			g.Invoke("drawRect", nullptr, r, 4);
			g.Invoke("endFill");
		};
		filled(0x000000, 0.82, X, Y, L, A);
		filled(colorOf, 1.0, X, Y, L, 2);
		filled(colorOf, 1.0, X, Y + A - 2, L, 2);
		ValueOf t;
		hint = Hint();
		dictated = false;
		const double M = microphone ? 118 : 0;  // the microphone column, 106 wide
		const bool ok = root.Invoke("addChild", nullptr, &background, 1) &&
		                (!microphone || icon.Create(*uiMovie, root, X + 12 + M / 2, Y + A / 2 + 5)) &&
		                Text(root, t, X + 20 + M, Y + 10, L - 40 - M, 26, 17, "left", title.c_str(), 0.75) &&
		                Text(root, field, X + 20 + M, Y + 38, L - 40 - M, 82, 21, "left", "", 1.0) &&
		                Text(root, footer, X + 20, Y + A - 30, L - 40, 24, 15, "right", hint.c_str(), 0.75);
		if (!ok) {
			logger::error("text box: no texts");
		}
		return ok;
	}
};

// Listening without the button. It takes no key and pauses nothing.
// When everything is listened to, it stays on screen. Dim: open, nobody speaking. Bars: it hears a voice. Running dots: writing it down.
// When the companion is called by name, it shows up only after a name was understood, with running dots, until the answer comes.
class OpenMicrophoneMenu : public RE::IMenu
{
public:
	static constexpr const char* NAME = "FullAICompanionsOpenMicrophoneMenu";
	static inline std::atomic<int> level{ 0 };  // -1 = writing it down
	static inline std::atomic<bool> called{ false };  // on screen because of a name

	static void Register()
	{
		if (const auto ui = RE::UI::GetSingleton()) {
			ui->RegisterMenu(NAME, [](const RE::UIMessage&) -> RE::IMenu* { return new OpenMicrophoneMenu(); });
		}
	}
	static void Show(bool a_open)
	{
		const auto ui = RE::UI::GetSingleton();
		const auto queue = RE::UIMessageQueue::GetSingleton();
		if (ui && queue && ui->GetMenuOpen(NAME) != a_open) {
			queue->AddMessage(NAME, a_open ? RE::UI_MESSAGE_TYPE::kShow : RE::UI_MESSAGE_TYPE::kHide);
		}
	}

	OpenMicrophoneMenu()
	{
		menuFlags.set(RE::UI_MENU_FLAGS::kAllowSaving);
		depthPriority = RE::UI_DEPTH_PRIORITY::kDebug;
		const auto g = RE::BSScaleformManager::GetSingleton();
		ready = g && g->LoadMovie(*this, uiMovie, "FullAICompanionsTalk", nullptr, RE::Scaleform::GFx::Movie::ScaleModeType::kShowAll, 0.0F) && uiMovie && icon.CreateOnScreen(*uiMovie, Box::byCompass, Box::symbolX, Box::symbolY, Box::symbolSize);
		if (!ready) {
			logger::error("open microphone: could not draw the icon");
		}
	}
	RE::UI_MESSAGE_RESULTS ProcessMessage(RE::UIMessage& a_m) override
	{
		switch (*a_m.type) {
		case RE::UI_MESSAGE_TYPE::kShow:
			return ready ? RE::UI_MESSAGE_RESULTS::kHandled : RE::UI_MESSAGE_RESULTS::kIgnore;
		case RE::UI_MESSAGE_TYPE::kHide:
		case RE::UI_MESSAGE_TYPE::kForceHide:
			return RE::UI_MESSAGE_RESULTS::kHandled;
		default:
			return IMenu::ProcessMessage(a_m);
		}
	}
	void AdvanceMovie(float a_dt, std::uint64_t a_t) override
	{
		if (ready) {
			using S = MicrophoneIcon::State;
			const int n = called ? -1 : level.load();
			icon.Draw(a_dt, n > 0 ? S::kListening : n < 0 ? S::kWriting : S::kIdle, n, Box::colorOf, Box::strong * (n ? 1.0F : 0.3F));
		}
		IMenu::AdvanceMovie(a_dt, a_t);
	}

private:
	MicrophoneIcon icon;
	bool ready{ false };
};
