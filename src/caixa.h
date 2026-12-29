#pragma once
// Caixa de texto: um menu do proprio jogo que recebe as teclas como o console. Pausar a partida e escolha do jogador.
// O SWF vem vazio (ferramentas em swf_vazio.py); fundo e textos sao criados daqui.
// Com o microfone ligado, a caixa mostra um microfone a esquerda: apagado = fechado, aceso com barras = ouvindo, pontos correndo = escrevendo.
// Com o simbolo de voz ligado nao ha caixa: so um microfone com barras, na cor da tela, enquanto o jogador fala. Sem pausa, o jogo continua com todos os botoes.
#include "edita.h"

#include <atomic>
#include <functional>
#include <mutex>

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
		pronta = g && g->LoadMovie(*this, uiMovie, "FullAICompanionsTalk", nullptr, RE::Scaleform::GFx::Movie::ScaleModeType::kShowAll, 0.0F) && uiMovie && (simbolo ? MontaSimbolo() : Monta());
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
			Desenha(a_dt);
			return IMenu::AdvanceMovie(a_dt, a_t);
		}
		if (microfone) {
			Desenha(a_dt);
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
	Valor traco, forma;          // do simbolo
	float barra{ 0 }, tempo{ 0 };
	int desenhado{ -1 };
	std::string problema;

	static inline std::mutex trava;
	static inline std::string ouvido, erro;
	static inline bool chegou{ false };
	static inline std::atomic<int> volume{ 0 };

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

	// O simbolo: um microfone de linhas com barras dos dois lados, sem fundo, com a sombra curta que os textos do jogo tem.
	bool MontaSimbolo()
	{
		const auto m = uiMovie->asMovieRoot.get();
		Valor raiz;
		if (!m || !uiMovie->GetVariable(&raiz, "root") || !raiz.IsObject()) {
			return false;
		}
		m->CreateObject(&forma, "flash.display.Shape");
		if (!forma.IsObject() || !forma.GetMember("graphics", &traco) || !traco.IsObject()) {
			return false;
		}
		// O palco de 1280x720 fica no meio; numa tela mais larga (21:9) ou mais alta (16:10) sobra em volta, e as bordas sao as da tela.
		RECT t{};
		GetClientRect(GetForegroundWindow(), &t);
		const double larga = t.right > 0 && t.bottom > 0 ? std::clamp(static_cast<double>(t.right) / t.bottom, 1.0, 4.0) : 16.0 / 9.0;
		forma.SetMember("x", Valor(640.0 + (static_cast<double>(simX) - 0.5) * std::max(1280.0, 720.0 * larga)));
		forma.SetMember("y", Valor(360.0 + (static_cast<double>(simY) - 0.5) * std::max(720.0, 1280.0 / larga)));
		forma.SetMember("scaleX", Valor(static_cast<double>(simTam)));
		forma.SetMember("scaleY", Valor(static_cast<double>(simTam)));
		ditou = false;
		return raiz.Invoke("addChild", nullptr, &forma, 1);
	}
	// O mesmo microfone dentro da caixa, no meio de uma coluna so dele.
	bool PoeMicrofone(Valor& a_raiz, double a_x, double a_y)
	{
		uiMovie->asMovieRoot.get()->CreateObject(&forma, "flash.display.Shape");
		if (!forma.IsObject() || !forma.GetMember("graphics", &traco) || !traco.IsObject()) {
			return false;
		}
		forma.SetMember("x", Valor(a_x));
		forma.SetMember("y", Valor(a_y));
		return a_raiz.Invoke("addChild", nullptr, &forma, 1);
	}

	void Desenha(float a_dt)
	{
		tempo += a_dt;
		const bool escreve = ouve == Ouve::kEscreve;
		const float quer = ouve == Ouve::kSim ? static_cast<float>(std::max(volume.load(), 0)) / 100.0F : 0.0F;
		barra += (quer - barra) * std::min(1.0F, a_dt * (quer > barra ? 18.0F : 7.0F));
		const bool apagado = !simbolo && ouve == Ouve::kNao;
		const int agora = static_cast<int>(barra * 60.0F) + (escreve ? 100 + static_cast<int>(tempo * 5.0F) % 4 : apagado ? 200 : 0);
		if (agora == desenhado) {
			return;
		}
		desenhado = agora;
		traco.Invoke("clear");
		for (const bool sombra : { true, false }) {
			const double d = sombra ? 1.6 : 0.0, alfa = (sombra ? 0.55 : 1.0) * (simbolo ? forte : apagado ? 0.35F : 1.0F);
			const std::uint32_t c = sombra ? 0x000000 : cor;
			const auto chama = [&](const char* f, std::initializer_list<double> a) {
				Valor v[6];
				UINT n = 0;
				for (const auto x : a) {
					v[n++] = Valor(x);
				}
				traco.Invoke(f, nullptr, v, n);
			};
			const auto cheio = [&](double x, double y, double l, double a, double r) {
				const Valor p[]{ c, alfa };
				traco.Invoke("beginFill", nullptr, p, 2);
				chama("drawRoundRect", { x + d, y + d, l, a, r, r });
				traco.Invoke("endFill");
			};
			cheio(-7, -26, 14, 28, 14);
			const Valor p[]{ 2.5, c, alfa };
			traco.Invoke("lineStyle", nullptr, p, 3);
			chama("moveTo", { -13 + d, -9 + d });
			chama("lineTo", { -13 + d, -4 + d });
			chama("curveTo", { -13 + d, 9 + d, 0 + d, 9 + d });
			chama("curveTo", { 13 + d, 9 + d, 13 + d, -4 + d });
			chama("lineTo", { 13 + d, -9 + d });
			chama("moveTo", { 0 + d, 9 + d });
			chama("lineTo", { 0 + d, 17 + d });
			chama("moveTo", { -8 + d, 17 + d });
			chama("lineTo", { 8 + d, 17 + d });
			traco.Invoke("lineStyle");
			for (int i = 0; i < 5; ++i) {
				constexpr double alto[]{ 0.75, 1.0, 0.6, 0.85, 0.45 };
				// Escrevendo, uma onda de pontos corre para fora; ouvindo, a altura e a da voz.
				const double a = escreve ? (static_cast<int>(tempo * 5.0F) % 4 == i ? 8.0 : 3.0) : 3.0 + 31.0 * alto[i] * barra;
				for (const double lado : { -1.0, 1.0 }) {
					cheio(lado * (24.0 + 7.0 * i) - 1.5, -5.0 - a / 2, 3, a, 0);
				}
			}
		}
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
		                (!microfone || PoeMicrofone(raiz, X + 12 + M / 2, Y + A / 2 + 5)) &&
		                Texto(raiz, t, X + 20 + M, Y + 10, L - 40 - M, 26, 17, "left", titulo.c_str(), 0.75) &&
		                Texto(raiz, campo, X + 20 + M, Y + 38, L - 40 - M, 82, 21, "left", "", 1.0) &&
		                Texto(raiz, rodape, X + 20, Y + A - 30, L - 40, 24, 15, "right", dica.c_str(), 0.75);
		if (!ok) {
			logger::error("caixa de texto: sem os textos");
		}
		return ok;
	}
};
