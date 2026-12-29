#pragma once
// Caixa de texto: um menu do proprio jogo que recebe as teclas como o console. Pausar a partida e escolha do jogador.
// O SWF vem vazio (ferramentas em swf_vazio.py); fundo e textos sao criados daqui.
// Com o microfone ligado, a caixa mostra um microfone a esquerda: apagado = fechado, aceso com barras = ouvindo, pontos correndo = escrevendo.
// Com o simbolo de voz ligado nao ha caixa: so um microfone com barras, na cor da tela, enquanto o jogador fala. Sem pausa, o jogo continua com todos os botoes.
#include "edita.h"

#include <atomic>
#include <functional>
#include <mutex>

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
	// a_x and a_y go from 0 to 1, across the screen. The 1280x720 stage sits in the middle: a wider (21:9) or taller (16:10) screen has room around it.
	bool CreateOnScreen(RE::Scaleform::GFx::Movie& a_movie, double a_x, double a_y, double a_scale)
	{
		Value root;
		if (!a_movie.asMovieRoot || !a_movie.GetVariable(&root, "root") || !root.IsObject()) {
			return false;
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
		for (const bool shadow : { true, false }) {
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
				call("drawRoundRect", { x + d, y + d, l, a, r, r });
				pen.Invoke("endFill");
			};
			fill(-7, -26, 14, 28, 14);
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
			pen.Invoke("lineStyle");
			for (int i = 0; i < 5; ++i) {
				constexpr double height[]{ 0.75, 1.0, 0.6, 0.85, 0.45 };
				// Writing: a wave of dots runs outwards. Listening: the height is the volume of the voice.
				const double a = writing ? (static_cast<int>(clock * 5.0F) % 4 == i ? 8.0 : 3.0) : 3.0 + 31.0 * height[i] * bar;
				for (const double side : { -1.0, 1.0 }) {
					fill(side * (24.0 + 7.0 * i) - 1.5, -5.0 - a / 2, 3, a, 0);
				}
			}
		}
	}

private:
	Value pen, shape;
	float bar{ 0 }, clock{ 0 };
	int drawn{ -1 };
};

class Caixa : public RE::IMenu
{
public:
	static constexpr const char* NOME = "FullAICompanionsTalkMenu";

	// Preenchido por main.cpp. Tudo no fio principal do jogo.
	static inline std::function<void(std::string)> aoEnviar;
	static inline std::string titulo;
	static inline bool ditou{ false };  // parte do texto veio do microfone
	static inline std::uint32_t cor{ 0x1AFF80 };
	static inline std::function<void(const char*)> aoFalar;  // microfone: "1" comeca, "0" ja falei, "x" desisti
	static inline std::function<void(std::string)> aoErro;   // so do simbolo, que nao tem onde escrever
	// Do MCM, lidos a cada vez que abre.
	static inline bool microfone{ false };
	static inline bool pausa{ true };
	static inline bool sozinho{ true };   // para quando o jogador se cala
	static inline bool envia{ true };     // e envia sem esperar por ele
	static inline float confere{ 1.0F };  // segundos com o texto na caixa antes de enviar
	static inline bool jaOuve{ true };   // abre ouvindo
	static inline bool simbolo{ false };  // sem caixa
	static inline float simTam{ 1.0F }, simX{ 0.5F }, simY{ 0.72F }, forte{ 1.0F };

	// Do controle (outro fio) para a caixa: atendido a cada quadro.
	enum Botao : std::uint32_t
	{
		kManda = 1,
		kSai = 2,
		kFalando = 4,
		kCalou = 8
	};
	static inline std::atomic<bool> aberta{ false };
	static inline std::atomic<std::uint32_t> botoes{ 0 };
	static inline std::atomic<std::uint64_t> controle{ 0 };  // ultima vez que um controle respondeu ao jogo
	static bool TemControle() { return GetTickCount64() - controle < 3000; }

	// So o simbolo, com a partida andando: os botoes seguem do jogo.
	static bool Livre() { return simbolo && !pausa; }
	// O atalho outra vez, com o simbolo na tela: ja falei.
	static void Termina() { botoes |= kManda; }

	// Dez vezes por segundo enquanto o microfone esta aberto; -1 = parou e esta escrevendo.
	static void Volume(int a_n) { volume = a_n; }

	// Resposta do microfone: o texto ouvido, ou por que nao deu.
	static void Ouviu(std::string a_texto, std::string a_erro)
	{
		std::scoped_lock l(trava);
		ouvido = std::move(a_texto);
		erro = std::move(a_erro);
		chegou = true;
	}

	static void Registra()
	{
		if (const auto ui = RE::UI::GetSingleton()) {
			ui->RegisterMenu(NOME, [](const RE::UIMessage&) -> RE::IMenu* { return new Caixa(); });
		}
	}
	static void Mostra(bool a_abre)
	{
		if (const auto q = RE::UIMessageQueue::GetSingleton()) {
			q->AddMessage(NOME, a_abre ? RE::UI_MESSAGE_TYPE::kShow : RE::UI_MESSAGE_TYPE::kHide);
		}
	}

	Caixa()
	{
		using F = RE::UI_MENU_FLAGS;
		if (Livre()) {
			menuFlags.set(F::kAllowSaving);
		} else {
			menuFlags.set(F::kUsesMenuContext, F::kDisablePauseMenu, F::kModal);
		}
		if (pausa) {
			menuFlags.set(F::kPausesGame);
		}
		depthPriority = RE::UI_DEPTH_PRIORITY::kDebug;
		const auto g = RE::BSScaleformManager::GetSingleton();
		pronta = g && g->LoadMovie(*this, uiMovie, "FullAICompanionsTalk", nullptr, RE::Scaleform::GFx::Movie::ScaleModeType::kShowAll, 0.0F) && uiMovie && (simbolo ? icon.CreateOnScreen(*uiMovie, simX, simY, simTam) : Monta());
		ditou = false;
		if (!pronta) {
			logger::error("caixa de texto: nao consegui montar");
		}
		{
			std::scoped_lock l(trava);
			chegou = false;
		}
		volume = 0;
		botoes = 0;
		aberta = pronta;
	}
	~Caixa() override
	{
		aberta = false;
		Larga();
		Teclado(false);
	}

	RE::UI_MESSAGE_RESULTS ProcessMessage(RE::UIMessage& a_m) override
	{
		using R = RE::UI_MESSAGE_RESULTS;
		switch (*a_m.type) {
		case RE::UI_MESSAGE_TYPE::kShow:
			if (!pronta) {
				return R::kIgnore;
			}
			if (!simbolo) {
				Teclado(true);
			}
			return R::kHandled;
		case RE::UI_MESSAGE_TYPE::kHide:
		case RE::UI_MESSAGE_TYPE::kForceHide:
			Teclado(false);
			return R::kHandled;
		case RE::UI_MESSAGE_TYPE::kScaleformEvent:
			if (const auto d = static_cast<const RE::BSUIScaleformData*>(a_m.QData()); d && d->scaleformEvent && !fechando) {
				Evento(reinterpret_cast<const std::uint32_t*>(d->scaleformEvent));
			}
			return R::kHandled;
		default:
			return IMenu::ProcessMessage(a_m);
		}
	}

	void AdvanceMovie(float a_dt, std::uint64_t a_t) override
	{
		relogio += a_dt;
		if (std::exchange(nova, false) && (simbolo || jaOuve)) {
			Comeca();
			sozinha = ouve == Ouve::kSim;
		}
		Atende();
		if (volume < 0 && ouve == Ouve::kSim) {
			ouve = Ouve::kEscreve;  // o programa parou sozinho
		}
		if (simbolo) {
			DrawIcon(a_dt);
			return IMenu::AdvanceMovie(a_dt, a_t);
		}
		if (microfone) {
			DrawIcon(a_dt);
		}
		if (enviaEm && GetTickCount64() >= enviaEm) {
			Manda();
		}
		const bool aceso = static_cast<int>(relogio * 2.0F) % 2 == 0;
		if (mudou || aceso != antes) {
			antes = aceso;
			mudou = false;
			const auto s = linha.ComCursor(aceso);
			campo.SetMember("text", Valor(s.c_str()));
		}
		if (const auto d = Dica(); d != dica) {
			dica = d;
			rodape.SetMember("text", Valor(dica.c_str()));
		}
		IMenu::AdvanceMovie(a_dt, a_t);
	}

private:
	using Valor = RE::Scaleform::GFx::Value;

	Edicao linha;
	Valor campo, rodape;
	std::string dica;
	float relogio{ 0 };
	bool pronta{ false }, digitando{ false }, prende{ false }, fechando{ false }, mudou{ true }, antes{ false };
	bool enter{ false }, esc{ false };
	enum class Ouve
	{
		kNao,
		kSim,
		kEscreve
	};
	Ouve ouve{ Ouve::kNao };
	bool nova{ true }, tab{ false };
	bool sozinha{ false };       // a escuta abriu com a caixa, sem o jogador apertar o botao de falar
	std::uint64_t desde{ 0 };    // quando a escuta comecou
	std::uint64_t enviaEm{ 0 };  // 0 = so quando o jogador mandar
	MicrophoneIcon icon;
	std::string problema;

	static inline std::mutex trava;
	static inline std::string ouvido, erro;
	static inline bool chegou{ false };
	static inline std::atomic<int> volume{ 0 };

	void DrawIcon(float a_dt)
	{
		using S = MicrophoneIcon::State;
		icon.Draw(a_dt, ouve == Ouve::kSim ? S::kListening : ouve == Ouve::kEscreve ? S::kWriting : S::kIdle, volume, cor, simbolo ? forte : ouve == Ouve::kNao ? 0.35F : 1.0F);
	}

	// Com um controle ligado, so os botoes dele; sem controle, so as teclas.
	std::string Dica() const
	{
		const bool c = TemControle();
		if (ouve == Ouve::kSim) {
			return std::string(sozinha ? "Listening... speak or type" : "Listening...") + (sozinho ? c ? "    X) Done" : "    Tab) Done" : "");
		}
		if (ouve == Ouve::kEscreve) {
			return "Writing it down...";
		}
		if (enviaEm) {
			return c ? "Sending...    X) Say it again    B) Never mind" : "Sending...    Any key) Edit first    Esc) Never mind";
		}
		const std::string fala = !microfone ? "" : std::string(sozinho ? "" : "Hold ") + (c ? "X) Speak    " : "Tab) Speak    ");
		return (problema.empty() ? "" : problema + "    ") + fala + (c ? "A) Say it    B) Never mind" : "Enter) Say it    Esc) Never mind");
	}

	void Comeca()
	{
		if (ouve != Ouve::kNao || !microfone || fechando) {
			return;
		}
		ouve = Ouve::kSim;
		sozinha = false;
		enviaEm = 0;
		volume = 0;
		desde = GetTickCount64();
		problema.clear();
		if (aoFalar) {
			aoFalar("1");
		}
	}
	void Para()
	{
		if (ouve == Ouve::kSim) {
			ouve = Ouve::kEscreve;
			if (aoFalar) {
				aoFalar("0");
			}
		}
	}
	void Larga()
	{
		if (std::exchange(ouve, Ouve::kNao) != Ouve::kNao && aoFalar) {
			aoFalar("x");
		}
	}
	// Quando para sozinho: um toque comeca, outro termina antes da hora. Quem segura e fala tambem e atendido.
	void Aperta() { sozinho && ouve == Ouve::kSim ? Para() : Comeca(); }
	void Solta()
	{
		if (!sozinho || GetTickCount64() - desde > 600) {
			Para();
		}
	}

	void Manda()
	{
		if (ouve != Ouve::kNao) {
			return;  // o texto ainda esta vindo
		}
		if (auto t = linha.Texto(); !t.empty()) {
			Fecha();
			if (aoEnviar) {
				aoEnviar(std::move(t));
			}
		}
	}

	void Atende()
	{
		if (const auto b = botoes.exchange(0); b && !fechando) {
			if (b & kFalando) {
				Aperta();
			}
			if (b & kCalou) {
				Solta();
			}
			if (b & kSai) {
				Fecha();
			} else if (b & kManda) {
				simbolo ? Para() : Manda();
			}
		}
		std::unique_lock l(trava);
		if (!std::exchange(chegou, false) || ouve == Ouve::kNao) {
			return;
		}
		const auto dito = ouvido, falha = erro;
		l.unlock();
		ouve = Ouve::kNao;
		if (simbolo) {
			Fecha();
			if (dito.empty()) {
				if (aoErro) {
					aoErro(falha);
				}
			} else if (aoEnviar) {
				ditou = true;
				aoEnviar(dito);
			}
			return;
		}
		problema = std::exchange(sozinha, false) && falha == "I did not hear you." ? "" : falha;  // quem abriu a caixa para digitar nao precisa saber disso
		const int n = MultiByteToWideChar(CP_UTF8, 0, dito.c_str(), -1, nullptr, 0);
		std::wstring w(static_cast<std::size_t>(std::max(n, 1)), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, dito.c_str(), -1, w.data(), n);
		linha.Dita(w.c_str());
		ditou = ditou || !dito.empty();
		mudou = true;
		if (envia && !dito.empty()) {
			enviaEm = GetTickCount64() + static_cast<std::uint64_t>(confere * 1000.0F);
		}
	}

	// Enquanto o contador esta acima de zero o jogo trata o teclado como texto (o console faz o mesmo).
	void Teclado(bool a_liga)
	{
		if (const auto c = RE::ControlMap::GetSingleton(); c && a_liga != digitando) {
			digitando = a_liga;
			c->byTextEntryCount = static_cast<std::int8_t>(std::max(0, c->byTextEntryCount + (a_liga ? 1 : -1)));
		}
		// Com a partida andando, o personagem fica parado: o que se digita e o mouse nao podem mexer nele.
		if (const auto p = RE::PlayerControls::GetSingleton(); p && a_liga != prende && (prende || (!pausa && !p->blockPlayerInput))) {
			prende = a_liga;
			p->blockPlayerInput = a_liga;
			p->data.moveInputVec = p->data.lookInputVec = {};
		}
	}

	void Fecha()
	{
		Larga();
		enviaEm = 0;
		fechando = true;
		Mostra(false);
	}

	// Evento do Scaleform: [0] tipo (5 tecla desce, 6 tecla sobe, 29 letra), [2] codigo.
	void Evento(const std::uint32_t* a_e)
	{
		const auto tipo = a_e[0], cod = a_e[2];
		mudou = true;
		relogio = 0;  // o cursor fica aceso enquanto se digita
		if (tipo == 5 || tipo == 29) {
			enviaEm = 0;  // quer corrigir
		}
		if (tipo == 29 && ouve == Ouve::kSim && cod != 9 && cod != 13 && cod != 27) {
			Larga();  // comecou a digitar: fecha o microfone
			problema.clear();
		}
		if (tipo == 29) {
			if (cod == 8) {
				linha.Volta();
			} else if (cod == 22) {
				Cola();
			} else {
				linha.Letra(cod);
			}
		} else if (tipo == 5) {
			switch (cod) {
			case 0x0D: enter = true; break;
			case 0x1B: esc = true; break;
			case 0x09:
				if (!std::exchange(tab, true)) {  // a tecla repete enquanto esta presa
					Aperta();
				}
				break;
			case 0x25: linha.Anda(-1); break;
			case 0x27: linha.Anda(1); break;
			case 0x24: linha.Inicio(); break;
			case 0x23: linha.Final(); break;
			case 0x2E: linha.Apaga(); break;
			default: break;
			}
		} else if (tipo == 6) {
			// So ao soltar, e so se desceu aqui dentro: a tecla nao sobra para o jogo, nem vem de antes.
			if (cod == 0x1B && esc) {
				Fecha();
			} else if (cod == 0x0D && enter) {
				enter = false;
				simbolo ? Para() : Manda();
			} else if (cod == 0x09) {
				tab = false;
				Solta();
			}
		}
	}

	void Cola()
	{
		if (!OpenClipboard(nullptr)) {
			return;
		}
		if (const auto h = GetClipboardData(CF_UNICODETEXT)) {
			if (const auto p = static_cast<const wchar_t*>(GlobalLock(h))) {
				linha.Cola(p);
				GlobalUnlock(h);
			}
		}
		CloseClipboard();
	}

	bool Texto(Valor& a_raiz, Valor& a_campo, double a_x, double a_y, double a_l, double a_a, double a_tam, const char* a_lado, const char* a_t, double a_alfa)
	{
		const auto m = uiMovie->asMovieRoot.get();
		Valor f;
		const Valor arg[]{ "$MAIN_Font", a_tam, cor };
		m->CreateObject(&a_campo, "flash.text.TextField");
		m->CreateObject(&f, "flash.text.TextFormat", arg, 3);
		if (!a_campo.IsObject() || !f.IsObject()) {
			return false;
		}
		f.SetMember("align", Valor(a_lado));
		a_campo.SetMember("x", Valor(a_x));
		a_campo.SetMember("y", Valor(a_y));
		a_campo.SetMember("width", Valor(a_l));
		a_campo.SetMember("height", Valor(a_a));
		a_campo.SetMember("selectable", Valor(false));
		a_campo.SetMember("multiline", Valor(true));
		a_campo.SetMember("wordWrap", Valor(true));
		a_campo.SetMember("alpha", Valor(a_alfa));
		a_campo.SetMember("defaultTextFormat", f);
		a_campo.SetMember("text", Valor(a_t));
		return a_raiz.Invoke("addChild", nullptr, &a_campo, 1);
	}

	// Palco de 1280x720, centrado em qualquer proporcao de tela.
	bool Monta()
	{
		const auto m = uiMovie->asMovieRoot.get();
		Valor raiz, fundo, g;
		if (!m || !uiMovie->GetVariable(&raiz, "root") || !raiz.IsObject()) {
			logger::error("caixa de texto: o filme nao tem raiz");
			return false;
		}
		constexpr double X = 230, Y = 500, L = 820, A = 150;
		m->CreateObject(&fundo, "flash.display.Shape");
		if (!fundo.IsObject() || !fundo.GetMember("graphics", &g) || !g.IsObject()) {
			logger::error("caixa de texto: sem fundo");
			return false;
		}
		const auto cheio = [&](std::uint32_t a_c, double a_f, double x, double y, double l, double a) {
			const Valor p[]{ a_c, a_f };
			const Valor r[]{ x, y, l, a };
			g.Invoke("beginFill", nullptr, p, 2);
			g.Invoke("drawRect", nullptr, r, 4);
			g.Invoke("endFill");
		};
		cheio(0x000000, 0.82, X, Y, L, A);
		cheio(cor, 1.0, X, Y, L, 2);
		cheio(cor, 1.0, X, Y + A - 2, L, 2);
		Valor t;
		dica = Dica();
		ditou = false;
		const double M = microfone ? 118 : 0;  // a coluna do microfone, de 106 de largura
		const bool ok = raiz.Invoke("addChild", nullptr, &fundo, 1) &&
		                (!microfone || icon.Create(*uiMovie, raiz, X + 12 + M / 2, Y + A / 2 + 5)) &&
		                Texto(raiz, t, X + 20 + M, Y + 10, L - 40 - M, 26, 17, "left", titulo.c_str(), 0.75) &&
		                Texto(raiz, campo, X + 20 + M, Y + 38, L - 40 - M, 82, 21, "left", "", 1.0) &&
		                Texto(raiz, rodape, X + 20, Y + A - 30, L - 40, 24, 15, "right", dica.c_str(), 0.75);
		if (!ok) {
			logger::error("caixa de texto: sem os textos");
		}
		return ok;
	}
};

// On screen while the player left the microphone open (listening without the button). Dim: open, nobody speaking.
// Bars: it hears a voice. Running dots: writing it down. It takes no key and pauses nothing.
class OpenMicrophoneMenu : public RE::IMenu
{
public:
	static constexpr const char* NAME = "FullAICompanionsOpenMicrophoneMenu";
	static inline std::atomic<int> level{ 0 };  // -1 = writing it down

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
		ready = g && g->LoadMovie(*this, uiMovie, "FullAICompanionsTalk", nullptr, RE::Scaleform::GFx::Movie::ScaleModeType::kShowAll, 0.0F) && uiMovie && icon.CreateOnScreen(*uiMovie, Caixa::simX, Caixa::simY, Caixa::simTam);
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
			const int n = level;
			icon.Draw(a_dt, n > 0 ? S::kListening : n < 0 ? S::kWriting : S::kIdle, n, Caixa::cor, Caixa::forte * (n ? 1.0F : 0.3F));
		}
		IMenu::AdvanceMovie(a_dt, a_t);
	}

private:
	MicrophoneIcon icon;
	bool ready{ false };
};
