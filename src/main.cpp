// Full AI Companions: uma tecla abre a caixa de texto; o que o jogador escreve vai ao AI Companion Framework, um programa a parte
// que roda ao lado, e as frases que voltam sao ditas pelo companion, uma depois da outra, com legenda.
// Nenhum personagem mora aqui: quem fala vem das pastas em companions (companion.h).
// O som vai para um arquivo que ja existe no mod (vaga0..7.wav): o jogo so acha por nome o que estava la ao abrir.
// Enderecos: Fallout 4 1.10.163.
#define NOMINMAX
#include <Windows.h>
#include <Xinput.h>
#include <shlobj.h>

#include "companion.h"
#include "comum/protocolo.h"
#include "acontece.h"
#include "caixa.h"
#include "called.h"
#include "foto.h"
#include "chega.h"
#include "comentario.h"
#include "controle.h"
#include "corpo.h"
#include "mundo.h"
#include "som.h"
#include "gosto.h"
#include "gravacoes.h"
#include "maos.h"
#include "opcao.h"
#include "radio.h"
#include "rastro.h"
#include "jogo.h"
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
	constexpr int VAGAS = 8;

	struct SomDoJogo
	{
		std::uint32_t id{ 0xFFFFFFFF };
		bool certo{ false };
		std::uint8_t estado{ 0 };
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

	struct Ajustes
	{
		bool ativo{ true };
		bool legenda{ true };
		bool avisos{ true };
		float volume{ 1.0F };
		float pausas{ 0.35F };
		int tecla{ 'K' };
		bool acoes{ true };
		bool afinidade{ true };
		int controle{ 7 };  // 0 = desligado, 1 a 4 = View+A/B/X/Y, 5 = segurar R3, 6 = L3 parado, 7 = A duas vezes
		bool operator==(const Ajustes&) const = default;
	};

	fs::path g_dados;
	Ajustes g_aj;  // so o fio da tecla mexe
	std::atomic<std::uint32_t> g_escuta{ 0 };    // idem, do microfone
	std::atomic<std::uint32_t> g_openMic{ 0 };  // number of the open listening; 0 = closed
	std::atomic<std::uint64_t> g_openMicRetry{ 0 };
	std::atomic<char> g_ordem{ 0 };              // do microfone: nulo = ouvindo; '0' ja falei; 'x' desisti; 'n' o programa ja terminou
	std::atomic<std::uint32_t> g_vez{ 0 };       // conversa em curso; o que chegar de outra e jogado fora
	std::atomic<std::uint64_t> g_ocupado{ 0 };   // ate quando a nossa fala esta tocando
	std::atomic<std::uint64_t> g_legenda{ 0 };   // quando esconder a legenda; 0 = nao ha

	struct NoJogo
	{
		Companion c;
		std::uint32_t forma{ 0 };  // numero completo nesta lista de mods
	};
	std::vector<NoJogo> g_todos;        // preenchido uma vez, antes dos fios comecarem
	std::array<std::atomic<bool>, 256> g_desligado{};  // no menu, um por um: esse volta a ser so o personagem do jogo
	std::atomic<int> g_quem{ -1 };      // com quem o jogador esta falando

	struct Pronta
	{
		std::uint32_t id;
		std::string texto;
		util::Wav som;
		std::uint64_t desde;
		std::vector<std::pair<std::string, float>> gestos{};  // o que fazer e em que ponto da fala, de 0 a 1
		std::shared_ptr<corrente::Fala> vem{};                // a voz ainda esta chegando, ja com pausas e volume
		bool pronto{ false };                                 // som ja passou por pausas e volume
	};
	struct Marcado
	{
		std::uint64_t quando;
		std::uint32_t id;
		std::string oque;
		float onde{ -1.0F };  // ponto da fala que esta tocando, para acertar a hora quando se souber quanto ela dura
	};
	std::mutex g_agendaTrava;
	std::vector<Marcado> g_agenda;             // gestos com hora marcada
	std::atomic<bool> g_corpo{ true };         // ligado no MCM
	std::atomic<bool> g_rosto{ false };        // a expressao foi mudada e tem de voltar
	std::mutex g_filaTrava;
	std::deque<Pronta> g_fila;
	std::atomic<int> g_resposta{ 0 };  // da ultima tentativa de falar: 0 = esperando, 1 = falou, 2 = tente de novo, 3 = desista
	std::atomic<bool> g_emJogo{ false };
	std::atomic<bool> g_pedacos{ true };      // no MCM: a voz comeca antes de estar inteira
	std::atomic<bool> g_semPedacos{ false };  // este jogo nao deixou: ate fechar, so a frase inteira
	std::mutex g_ritmoTrava;
	corrente::Ritmo g_ritmo;
	std::atomic<bool> g_rastroLiga{ true };
	std::atomic<float> g_rastroCada{ 2.0F };
	std::atomic<int> g_rastroQuantas{ 5 };
	std::atomic<int> g_comentaGuarda{ 40 };  // de cada 100 motivos, quantos ele so guarda para si
	std::atomic<bool> g_comenta{ true }, g_encara{ true }, g_doJogador{ false };
	std::atomic<bool> g_idiota{ true }, g_entonacao{ true };
	std::atomic<std::uint64_t> g_comentaPausa{ 15000 };
	std::atomic<std::uint64_t> g_encaraMs{ 6000 }, g_encaraPausa{ 180000 };
	std::atomic<std::uint32_t> g_comento{ 0 };   // o id do comentario em curso; 0 = nenhum
	std::atomic<std::uint64_t> g_comentoDesde{ 0 };
	std::atomic<std::uint64_t> g_espera{ 0 };    // quando foi a ultima linha ou comentario ainda sem resposta completa
	void Falhou(std::uint32_t a_id);
	std::atomic<bool> g_acoes{ true }, g_afinidade{ true }, g_ouve{ true }, g_guarda{ true };
	std::atomic<std::uint16_t> g_par{ 0 };       // botao que acompanha o View; 0 = atalho desligado
	std::atomic<bool> g_doControle{ false };     // o par foi apertado e ainda nao foi atendido
	std::atomic<bool> g_opcao{ true }, g_vem{ true };
	Encontro g_encontro;                         // so o fio principal mexe

	std::uintptr_t RVA(std::uintptr_t a_r) { return REL::Module::get().base() + a_r; }

	// ------------------------------------------------------------ memoria ligada ao save
	// O texto mora em Documentos; o save guarda so a partida e o numero do ultimo item que cada companion lembra.
	std::mutex g_memoriaTrava;
	std::string g_partida;                            // vazia = esta partida ainda nao tem memoria
	std::map<std::string, std::uint32_t> g_lembra;
	std::map<std::string, util::Ouvido> g_ouvido;     // o que cada um ouviu e ainda nao entrou em uma conversa
	std::atomic<std::uint32_t> g_carga{ 1 };          // muda a cada save carregado: o que chegar de antes e jogado fora

	void EsqueceTudo()
	{
		std::scoped_lock l(g_memoriaTrava);
		++g_carga;
		g_partida.clear();
		g_lembra.clear();
		g_ouvido.clear();
	}

	std::vector<fatos::Conta> g_fatos;  // um por companion, na ordem de g_todos; so no fio principal
	void AnotaFatos(bool a_tudo);

	void F4SEAPI AoSalvar(const F4SE::SerializationInterface* a_s)
	{
		AnotaFatos(true);
		std::scoped_lock l(g_memoriaTrava);
		if (const auto o = util::EscreveOuvido(g_ouvido); !o.empty() && !a_s->WriteRecord('OUVI', 1, o.data(), static_cast<std::uint32_t>(o.size()))) {
			logger::error("ouvido: nao consegui guardar no save");
		}
		if (g_partida.empty()) {
			return;
		}
		std::string t = g_partida + "\n";
		for (const auto& [quem, item] : g_lembra) {
			t += quem + "=" + std::to_string(item) + "\n";
		}
		if (!a_s->WriteRecord('MEMO', 1, t.data(), static_cast<std::uint32_t>(t.size()))) {
			logger::error("memoria: nao consegui guardar no save");
		}
	}

	void F4SEAPI AoCarregar(const F4SE::SerializationInterface* a_s)
	{
		std::uint32_t tipo = 0, versao = 0, n = 0;
		while (a_s->GetNextRecordInfo(tipo, versao, n)) {
			if ((tipo != 'MEMO' && tipo != 'OUVI') || versao != 1 || !n || n > 512 * 1024) {
				continue;
			}
			std::string t(n, '\0');
			t.resize(a_s->ReadRecordData(t.data(), n));
			if (tipo == 'OUVI') {
				std::scoped_lock l(g_memoriaTrava);
				g_ouvido = util::LeOuvido(t);
				continue;
			}
			std::string partida;
			std::map<std::string, std::uint32_t> lembra;
			if (!util::LeSave(t, partida, lembra)) {
				logger::warn("memoria: o registro do save nao serve");
				continue;
			}
			std::scoped_lock l(g_memoriaTrava);
			g_partida = std::move(partida);
			g_lembra = std::move(lembra);
			logger::info("memoria: partida {}, {} companions", g_partida, g_lembra.size());
		}
	}

	void F4SEAPI AoLimpar(const F4SE::SerializationInterface*) { EsqueceTudo(); }

	// "carga \t partida \t item": a partida ganha nome na primeira conversa.
	std::string Lembranca(const std::string& a_quem, std::string_view a_jogador)
	{
		std::scoped_lock l(g_memoriaTrava);
		if (g_partida.empty()) {
			std::random_device r;
			g_partida = util::NomeDaPartida(a_jogador, r());
		}
		const auto i = g_lembra.find(a_quem);
		return std::to_string(g_carga.load()) + "\t" + g_partida + "\t" + std::to_string(i == g_lembra.end() ? 0 : i->second);
	}

	// ------------------------------------------------------------ ajustes (MCM)
	// Um texto do menu; o que o jogador mudou vale mais que o padrao.
	std::string DoMenu(const char* a_k, const char* a_d = "")
	{
		for (const auto& f : { g_dados / "MCM" / "Settings" / "FullAICompanions.ini", g_dados / "MCM" / "Config" / MOD / "settings.ini" }) {
			char b[512]{};
			GetPrivateProfileStringA("Geral", a_k, "", b, sizeof(b), f.string().c_str());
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

	constexpr int CONTA = 5;  // na lista do menu: a conta do jogador, em vez de uma chave
	bool PorConta() { return std::atoi(DoMenu("iServico", "0").c_str()) == CONTA; }
	constexpr const char* ENDERECO_DA_CONTA = "https://fiandra.app/api/games";
	constexpr int PLANO = 8;  // e o plano do ChatGPT do jogador, tambem sem chave
	bool PeloPlano() { return std::atoi(DoMenu("iServico", "0").c_str()) == PLANO; }

	// Servico escolhido no menu: endereco e modelo.
	std::pair<std::string, std::string> Servico()
	{
		constexpr std::pair<const char*, const char*> todos[]{
			{ "https://api.deepseek.com/chat/completions", "deepseek-flash" },
			{ "https://openrouter.ai/api/v1/chat/completions", "openrouter/auto" },
			{ "http://127.0.0.1:11434/v1/chat/completions", "" },  // Ollama
			{ "http://127.0.0.1:1234/v1/chat/completions", "" },   // LM Studio
			{ nullptr, "" },                                        // o endereco escrito a mao
			{ nullptr, "" },                                        // CONTA
			{ "https://api.openai.com/v1/responses", "gpt-6-luna" },
			{ "https://api.anthropic.com/v1/messages", "claude-haiku-5-5" },
			{ "https://api.openai.com/v1/responses", "auto" },      // PLANO: o programa escolhe entre os que a conta tem
		};
		if (PorConta()) {
			return { ENDERECO_DA_CONTA, "account" };  // o modelo e do servidor
		}
		const int n = std::atoi(DoMenu("iServico", "0").c_str());
		const bool meu = n < 0 || n >= static_cast<int>(std::size(todos)) || !todos[n].first;
		const auto modelo = DoMenu("sModelo");
		return { meu ? DoMenu("sEndereco") : todos[n].first, !modelo.empty() ? modelo : meu ? "" : todos[n].second };
	}

	std::string Transcricao()
	{
		constexpr const char* quem[]{ "best", "cohere_asr2", "parakeet_tdt", "moonshine_asr", "windows" };
		const auto n = static_cast<std::size_t>(std::atoi(DoMenu("iTranscricao", "0").c_str()));
		return "\nMicrophone.enabled="s + (DoMenu("bMicrofone", "0") == "1" ? "1" : "0") + "\nMicrophone.engine=" + quem[n < std::size(quem) ? n : 0] + "\nMicrophone.device=" + (DoMenu("iTransOnde", "0") == "1" ? "gpu" : "cpu") +
		       "\nMicrophone.silence=" + (DoMenu("bSilencio", "1") == "0" ? "0" : DoMenu("fSilencio", "1.5")) + "\nMicrophone.giveUp=" + DoMenu("fDesiste", "8") + "\nMicrophone.longest=" + DoMenu("fMicMax", "30") + "\nMicrophone.sensitivity=" + DoMenu("fSensivel", "5");
	}

	// O que o programa precisa saber do menu. A chave nunca passa por aqui.
	RE::Actor* Ator(int a_i);
	bool Fala(int a_i);
	std::atomic<bool> g_gostos{ true };        // no MCM
	std::atomic<std::uint64_t> g_sentiu{ 0 };  // quando nos mesmos mandamos um sentimento ao jogo: esse ja foi conversado
	std::atomic<int> g_vestido{ 0 };  // com quem e a conversa ou o comentario que esta comecando
	std::atomic<bool> g_trancas{ true };  // no MCM
	tranca::Sabe Destranca(int a_i);
	std::string AjustesDoPrograma()
	{
		const auto [url, modelo] = Servico();
		const auto liga = [](const char* k) { return DoMenu(k, "1") == "0" ? "0" : "1"; };
		const auto numero = [](const char* k, int d) { return std::to_string(std::max(1, static_cast<int>(std::atof(DoMenu(k, std::to_string(d).c_str()).c_str())))); };
		const int deste = g_vestido;  // de quem sao o corpo e as ordens
		const bool fala = Fala(deste);
		const auto sabe = Destranca(deste);
		// Na ordem do menu. Vazio = a do jogador.
		constexpr const char* LINGUAS[]{ "", "English", "Brazilian Portuguese", "Spanish", "French", "German", "Italian", "Polish", "Russian", "Simplified Chinese", "Japanese", "Korean" };
		const auto l = static_cast<std::size_t>(std::atoi(DoMenu("iLingua", "0").c_str()));
		return "Model.kind="s + (PorConta() ? "account" : PeloPlano() ? "chatgpt" : "chat") + "\nModel.url=" + url + "\nModel.model=" + modelo + "\nModel.language=" + LINGUAS[l < std::size(LINGUAS) ? l : 0] + "\nLimits.perMinute=" + numero("fPorMinuto", 12) + "\nLimits.perSession=" + numero("fPorPartida", 300) + "\nModel.costLog=" + liga("bCusto") +
		       "\nModel.temperature=" + DoMenu("fTempModelo", "1.0") + "\nGame.actions=" + liga("bAcoes") + "\nBody.speech=" + (fala ? "1" : "0") + "\nGame.actionList=" + (fala ? jogo::Acoes(liga("bAlcanca")[0] == '1', mundo::CabeNaArmadura(Ator(deste)), liga("bDestino")[0] == '1', maos::g_entrega, maos::g_aplica, maos::g_granada, maos::g_cozinha, sabe.ligado && sabe.fechaduras, sabe.ligado && sabe.terminais) : jogo::AcoesDeBicho(liga("bAlcanca")[0] == '1')) + "\nGame.actionNotes=" + jogo::NOTAS_DAS_ACOES + (fala ? " " + tranca::Nota(sabe) : ""s) + "\nGame.sight=" + liga("bVisao") + "\nGame.feelings=" + liga("bAfinidade") + "\nMemory.enabled=" + liga("bMemoria") + "\nMemory.aboutPlayer=" + liga("bResumo") + "\nGame.mirror=" + liga("bEspelho") + "\nGame.lookAround=" + liga("bLados") + Transcricao() + "\nVoice.device=" + (DoMenu("iVozOnde", "0") == "1" ? "cpu" : "gpu") + "\nVoice.gpu=" + DoMenu("iPlaca", "0") + "\nModel.context=" + numero("fContexto", 8000) + "\nVoice.maxSeconds=" + numero("fResposta", 60) + "\nVoice.temperature=" + DoMenu("fTemperatura", "1.8") + "\nVoice.stream=" + (g_semPedacos ? "0" : liga("bPedacos")) +
		       (liga("bGestos")[0] == '1' ? "\nBody.look=1" + (liga("bVem")[0] == '1' ? "\nBody.come=1"s : ""s) + Corpo::Lista() : "\nBody.look=0") + Corpo::Voz() + "\n";
	}

	extern std::atomic<bool> g_lista;
	std::atomic<bool> g_parados{ false };  // quem nao viaja com o jogador tambem comenta sozinho
	std::atomic<bool> g_answerToName{ false }, g_hearEverything{ false };  // listening without the button
	void LeAjustes()
	{
		// O que o jogador muda vai para Settings; os padroes ficam em Config.
		const auto escolhido = (g_dados / "MCM" / "Settings" / "FullAICompanions.ini").string();
		const auto padrao = (g_dados / "MCM" / "Config" / MOD / "settings.ini").string();
		const auto le = [&](const char* k, float d) {
			for (const auto* f : { &escolhido, &padrao }) {
				char b[32]{};
				GetPrivateProfileStringA("Geral", k, "", b, sizeof(b), f->c_str());
				if (b[0]) {
					return static_cast<float>(std::atof(b));
				}
			}
			return d;
		};
		Ajustes a;
		a.ativo = le("bAtivo", 1) != 0;
		a.legenda = le("bLegenda", 1) != 0;
		a.avisos = le("bAvisos", 1) != 0;
		a.acoes = le("bAcoes", 1) != 0;
		a.afinidade = le("bAfinidade", 1) != 0;
		a.volume = std::clamp(le("fVolume", 100), 0.0F, 200.0F) / 100.0F;
		a.pausas = std::clamp(le("fPausas", 35), 0.0F, 100.0F) / 100.0F;
		a.controle = std::clamp(static_cast<int>(le("iControle", 7)), 0, 7);
		if (const auto j = util::Le(g_dados / "MCM" / "Settings" / "Keybinds.json")) {
			a.tecla = util::Tecla(*j, MOD, "falar").value_or(a.tecla);
		}
		if (!(a == g_aj)) {
			logger::info("ajustes: ativo={} legenda={} volume={:.0f}% pausas={:.0f}% tecla={} controle={}", a.ativo, a.legenda, a.volume * 100, a.pausas * 100, a.tecla, a.controle);
			g_aj = a;
		}
		constexpr std::uint16_t pares[]{ 0, XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B, XINPUT_GAMEPAD_X, XINPUT_GAMEPAD_Y, XINPUT_GAMEPAD_RIGHT_THUMB, XINPUT_GAMEPAD_LEFT_THUMB, Atalho::DUPLO };
		g_acoes = a.acoes;
		g_answerToName = a.ativo && le("bMicrofone", 0) != 0 && le("bChama", 0) != 0;
		g_hearEverything = a.ativo && le("bMicrofone", 0) != 0 && le("bOuveTudo", 0) != 0;
		g_afinidade = a.afinidade;
		g_ouve = a.ativo && le("bOuvir", 1) != 0;
		g_guarda = le("bMemoria", 1) != 0;
		g_opcao = a.ativo && le("bOpcao", 1) != 0;
		g_vem = le("bVem", 1) != 0;
		g_lista = le("iAtalhoQuem", 0) != 0;
		g_parados = le("bParados", 0) != 0;
		g_corpo = le("bGestos", 1) != 0;
		g_pedacos = le("bPedacos", 1) != 0;
		g_trancas = le("bTrancas", 1) != 0;
		g_comenta = a.ativo && le("bComentarios", 1) != 0;
		comentario::g_lugares = le("bComLugares", 1) != 0;
		comentario::g_atos = le("bComAtos", 1) != 0;
		comentario::g_ocio = le("bComOcio", 1) != 0;
		g_gostos = le("bComGosto", 1) != 0;
		comentario::g_lutas = le("bComLutas", 1) != 0;
		g_comentaGuarda = static_cast<int>(std::clamp(le("fComGuarda", 40), 0.0F, 100.0F));
		g_comentaPausa = static_cast<std::uint64_t>(std::clamp(le("fComPausa", 15), 0.0F, 600.0F) * 1000.0F);
		g_entonacao = le("bEntonacao", 1) != 0;
		g_idiota = le("bIdiota", 1) != 0;
		mundo::g_diario = le("bDiario", 1) != 0;
		for (std::size_t i = 0; i < fatos::GRUPOS; ++i) {
			acontece::g_ve[i] = a.ativo && le(fatos::OPCOES[i], fatos::Irreal(i) ? 0.0F : 1.0F) != 0;
		}
		mundo::g_rendidos = acontece::Quer(fatos::Rendicao);
		mundo::g_lendario = acontece::Quer(fatos::Lendario);
		mundo::g_tampinhas = acontece::Quer(fatos::Tampinhas);
		mundo::g_colonia = acontece::Quer(fatos::Colonia);
		mundo::g_contas = acontece::Quer(fatos::Contas);
		mundo::g_nivel = acontece::Quer(fatos::Nivel);
		mundo::g_destino = le("bDestino", 1) != 0;
		mundo::g_veste = le("bVesteArmadura", 1) != 0;
		maos::g_entrega = le("bEntrega", 1) != 0;
		maos::g_aplica = le("bAplica", 1) != 0;
		maos::g_granada = le("bGranada", 1) != 0;
		maos::g_cozinha = le("bCozinha", 1) != 0;
		mundo::g_alcanca = le("bAlcanca", 1) != 0;
		mundo::g_estados = le("bEstados", 1) != 0;
		radio::g_liga = le("bRadio", 1) != 0;
		g_rastroLiga = le("bRastro", 1) != 0;
		g_rastroCada = std::clamp(le("fRastroCada", 2), 0.5F, 30.0F);
		g_rastroQuantas = static_cast<int>(std::clamp(le("fRastroQuantas", 5), 2.0F, 10.0F));
		mundo::g_posicoes = le("bPosicoes", 1) != 0;
		mundo::g_olhar = le("bOlhar", 1) != 0;
		Foto::comCeu = le("bCeu", 1) != 0;
		mundo::g_da = a.acoes && le("bPresente", 1) != 0;
		g_encara = a.ativo && le("bEncara", 1) != 0;
		g_encaraMs = static_cast<std::uint64_t>(std::clamp(le("fEncara", 6), 2.0F, 60.0F) * 1000.0F);
		g_encaraPausa = static_cast<std::uint64_t>(std::clamp(le("fEncaraPausa", 3), 0.0F, 120.0F) * 60000.0F);
		g_doJogador = le("bFalasJogador", 0) != 0;
		g_par = a.ativo && g_emJogo ? pares[a.controle] : std::uint16_t{ 0 };
		for (std::size_t i = 0; i < g_todos.size() && i < g_desligado.size(); ++i) {
			const auto& c = g_todos[i].c;
			if (const bool d = le(("bQuem_" + c.id).c_str(), 1) == 0; g_desligado[i].exchange(d) != d) {
				logger::info("companion '{}': {}", c.id, d ? "desligado" : "ligado");
			}
		}
	}

	// ------------------------------------------------------------ fala (fio principal do jogo)
	void Avisa(const Ajustes& a_aj, const char* a_t)
	{
		if (a_aj.avisos) {
			RE::SendHUDMessage::ShowHUDMessage(a_t, nullptr, true, false);
		}
	}

	bool Desligado(int a_i) { return a_i >= 0 && a_i < static_cast<int>(g_desligado.size()) && g_desligado[static_cast<std::size_t>(a_i)]; }

	RE::Actor* AtorMesmo(int a_i)
	{
		const auto f = a_i >= 0 && a_i < static_cast<int>(g_todos.size()) ? RE::TESForm::GetFormByID(g_todos[static_cast<std::size_t>(a_i)].forma) : nullptr;
		return f && f->GetFormType() == RE::ENUM_FORM_ID::kACHR ? static_cast<RE::Actor*>(f) : nullptr;
	}

	// Desligado no menu = para nos ele nao existe: nao ouve, nao comenta, nao aparece na lista nem na tela.
	bool Fala(int a_i) { return a_i < 0 || a_i >= static_cast<int>(g_todos.size()) || g_todos[static_cast<std::size_t>(a_i)].c.fala; }
	RE::Actor* Ator(int a_i) { return Desligado(a_i) ? nullptr : AtorMesmo(a_i); }

	// O companion.ini manda; sem nada ali, vale o que o jogo permite.
	tranca::Sabe Destranca(int a_i)
	{
		const auto a = Ator(a_i);
		if (!a || !Fala(a_i)) {
			return { 0, 0, g_trancas };
		}
		const auto& c = g_todos[static_cast<std::size_t>(a_i)].c;
		const auto ate = [&](int a_ini, bool a_terminal) { return a_ini >= 0 ? a_ini : mundo::JogoDeixa(a, a_terminal) ? 4 : 0; };
		return { ate(c.fechaduras, false), ate(c.terminais, true), g_trancas };
	}

	// O mesmo personagem muda de numero conforme a ordem dos mods: junta a posicao do plugin com o numero dele.
	std::uint32_t Forma(std::uint32_t a_ref, const std::string& a_arquivo)
	{
		const auto d = RE::TESDataHandler::GetSingleton();
		if (!d) {
			return 0;
		}
		const auto igual = [&](const RE::TESFile* f) { return f && _stricmp(f->filename, a_arquivo.c_str()) == 0; };
		for (const auto f : d->compiledFileCollection.files) {
			if (igual(f)) {
				return (static_cast<std::uint32_t>(f->GetCompileIndex()) << 24) | (a_ref & 0xFFFFFF);
			}
		}
		for (const auto f : d->compiledFileCollection.smallFiles) {
			if (igual(f)) {
				return 0xFE000000 | (static_cast<std::uint32_t>(f->GetSmallFileCompileIndex()) << 12) | (a_ref & 0xFFF);
			}
		}
		return 0;
	}

	void CarregaCompanions()
	{
		comentario::g_ocasioes = comentario::LePares(g_dados / "F4SE" / "Plugins" / MOD / "occasions.txt");
		Corpo::forma = Forma;
		Corpo::Carrega(g_dados / "F4SE" / "Plugins" / MOD / "gestures");
		for (const auto& p : Companion::Pastas(g_dados / "F4SE" / "Plugins" / MOD / "companions")) {
			NoJogo n;
			auto erro = Companion::Le(p, n.c);
			if (erro.empty() && !(n.forma = Forma(n.c.ref, n.c.arquivo))) {
				erro = n.c.arquivo + " is not in the load order";
			}
			if (erro.empty()) {
				logger::info("companion '{}': {} = {:08X}", n.c.id, n.c.nome, n.forma);
				for (const auto x : n.c.ficam) {
					comentario::g_ficam.insert(Forma(x, n.c.arquivo));
				}
				if (const auto f = n.c.presente ? Forma(n.c.presente, n.c.presenteArquivo) : 0u) {
					mundo::g_presentes[n.forma] = f;
				}
				g_todos.push_back(std::move(n));
			} else {
				logger::warn("companion '{}' ignored: {}", n.c.id, erro);
			}
		}
	}

	bool TelaAberta()
	{
		const auto ui = RE::UI::GetSingleton();
		if (!ui || ui->menuMode) {
			return true;
		}
		for (const auto m : { Caixa::NOME, "DialogueMenu", "Console", "LoadingMenu", "MainMenu", "PipboyMenu", "VATSMenu" }) {
			if (ui->GetMenuOpen(m)) {
				return true;
			}
		}
		return false;
	}

	void EscondeLegenda()
	{
		const auto a = AtorMesmo(g_quem);
		const auto g = *reinterpret_cast<void**>(RVA(0x58D0AE0));
		if (a && g) {
			reinterpret_cast<void (*)(void*, RE::TESObjectREFR*)>(RVA(0x12B3220))(g, a);
		}
	}

	// 0xDF do processo: 0 = perto do jogador, com IA completa (a mesma conferencia do comando SpeakSound)
	bool PorPerto(const RE::Actor* a_a)
	{
		const auto proc = a_a ? reinterpret_cast<const std::byte*>(a_a->currentProcess) : nullptr;
		return proc && proc[0xDF] == std::byte{ 0 } && a_a->Get3D() && !a_a->IsDead(true);
	}

	std::string Onde(const RE::PlayerCharacter* j);

	// Uma fala que este companion ouviu.
	void Guarda(int a_i, const std::string& a_nome, const char* a_t)
	{
		const auto onde = Onde(RE::PlayerCharacter::GetSingleton());
		std::scoped_lock l(g_memoriaTrava);
		if (g_ouvido[g_todos[static_cast<std::size_t>(a_i)].c.id].Poe(a_nome, a_t, onde)) {
			static std::atomic<int> n{ 0 };
			if (const int x = ++n; x <= 5 || x % 100 == 0) {
				logger::info("ouvido: {} falas ate agora", x);  // nunca o texto
			}
		}
	}
	void Guarda(int a_i, const std::string& a_nome, const std::string& a_t) { Guarda(a_i, a_nome, a_t.c_str()); }

	void Fala(const Ajustes& a_aj, std::uint32_t a_vez, const std::string& a_arquivo, const std::string& a_texto, float a_seg, const std::shared_ptr<corrente::Fala>& a_vem = {})
	{
		const int quem = g_quem;
		const auto a = Ator(quem);
		if (a_vez != g_vez || !PorPerto(a)) {
			g_resposta = 3;
			return;
		}
		if (TelaAberta()) {
			g_resposta = 2;
			return;
		}
		if (a_vez == g_comento && !g_legenda && GetTickCount64() - g_comentoDesde > 15000) {
			g_resposta = 3;  // o momento ja passou
			return;
		}
		if (!a_arquivo.empty()) {
			SomDoJogo sai;
			using speak_t = float(RE::Actor*, const char*, SomDoJogo&, void*, int, bool, void*, bool, bool, bool);
			const float r = reinterpret_cast<speak_t*>(RVA(0xD92090))(a, a_arquivo.c_str(), sai, nullptr, static_cast<int>(a_texto.size()), false, nullptr, false, false, false);
			logger::info("fala: '{}' {:.2f} s, retorno {:.2f}, som {:08X}", a_arquivo, a_seg, r, sai.id);
			if (r <= 0.0F) {  // 0 = o jogo segurou (outra fala no meio); -1 = longe demais
				if (r < 0.0F) {
					Avisa(a_aj, (g_todos[static_cast<std::size_t>(quem)].c.nome + " is too far away.").c_str());
				}
				g_resposta = r < 0.0F ? 3 : 2;
				return;
			}
			if (a_vem) {
				som::Comeca(a_vem, sai.id);
			}
			const auto proc = reinterpret_cast<std::byte*>(a->currentProcess);
			reinterpret_cast<void (*)(void*, bool)>(RVA(0xE3B320))(proc, true);
			reinterpret_cast<void (*)(void*, float)>(RVA(0xE3B360))(proc, a_seg);
		}
		const auto fim = GetTickCount64() + static_cast<std::uint64_t>(a_seg * 1000.0F);
		g_ocupado = fim;
		g_encontro.Falou(a_seg);
		if (a_vez == g_comento) {  // um comentario nao e uma troca: fica entre o que se ouviu, com o nome dele
			const auto j = RE::PlayerCharacter::GetSingleton();
			if (j && g_corpo && !mundo::EmCombate(a)) {
				g_encontro.Olha(a, j, static_cast<std::uint64_t>(std::clamp(a_seg, 1.5F, 3.0F) * 1000.0F));
			}
			if (g_ouve) {
				Guarda(quem, g_todos[static_cast<std::size_t>(quem)].c.nome, a_texto);
			}
		}
		// Sem som a legenda e a unica forma de saber o que ele disse: aparece mesmo desligada.
		if (a_aj.legenda || a_arquivo.empty()) {
			if (g_legenda.exchange(fim + 400)) {
				EscondeLegenda();
			}
			if (const auto g = *reinterpret_cast<void**>(RVA(0x58D0AE0))) {
				const RE::BSFixedStringCS t(a_texto.c_str());
				reinterpret_cast<void (*)(void*, RE::TESObjectREFR*, const RE::BSFixedStringCS&, void*, bool)>(RVA(0x12B2F70))(g, a, t, nullptr, true);
			}
		}
		g_resposta = 1;
	}

	// O que o companion enxerga agora, em poucas palavras, para o modelo.
	// ------------------------------------------------------------ por onde andaram
	std::vector<Rastro> g_rastro;  // um por companion; so no fio principal
	Rastro::Ponto Lugar3(const RE::TESObjectREFR* a_r) { return { a_r->data.location.x, a_r->data.location.y, a_r->data.location.z }; }
	std::uintptr_t Mapa(const RE::TESObjectREFR* a_r)
	{
		const auto c = a_r->parentCell;
		return !c ? 0 : c->IsInterior() ? reinterpret_cast<std::uintptr_t>(c) : reinterpret_cast<std::uintptr_t>(c->worldSpace);
	}
	bool TelaAberta();
	// Seis numeros por companion que esteja por perto, a cada g_rastroCada segundos. Com um menu ou a caixa aberta nao anda.
	void Anda()
	{
		static std::uint64_t ultima = 0;
		const auto t = GetTickCount64();
		if (!g_rastroLiga || !g_emJogo || t - ultima < static_cast<std::uint64_t>(g_rastroCada * 1000.0F) - 60) {
			return;
		}
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!j || (TelaAberta() && !(Caixa::aberta && Caixa::Livre()))) {  // falando com o simbolo, o mundo continua
			return;
		}
		ultima = t;
		g_rastro.resize(g_todos.size());
		for (std::size_t i = 0; i < g_todos.size(); ++i) {
			if (const auto a = Ator(static_cast<int>(i)); PorPerto(a) && mundo::MesmoLugar(a, j)) {
				mundo::Inimigos(a, j);  // so para a vista dele estar em dia quando o jogador falar
				g_rastro[i].Anota(Lugar3(j), Lugar3(a), Mapa(j), g_rastroCada);
			} else {
				g_rastro[i].Esquece();
			}
		}
	}

	std::string Situacao(int a_quem, const std::string& a_dito)
	{
		const auto j = RE::PlayerCharacter::GetSingleton();
		const auto c = Ator(a_quem);
		if (!j || !c) {
			return {};
		}
		if (!Fala(a_quem)) {
			return mundo::DeBicho(c, j, !a_dito.empty());
		}
		std::string s;
		if (const auto n = j->GetNPC()) {
			// O nome dele nao vai: o personagem so o sabe se alguem o disser em voz alta.
			const bool ela = (n->actorData.actorBaseFlags & 1) != 0;
			const auto& eu = g_todos[static_cast<std::size_t>(a_quem)].c;
			const auto& trato = ela ? eu.ela : eu.ele;
			s += fmt::format(FMT_STRING("The player is a {}{}{}."), ela ? "woman" : "man", mundo::Raca(j).empty() ? "" : " (" + mundo::Raca(j) + ")", trato.empty() ? "" : fmt::format(FMT_STRING(". Your usual word for them is \"{}\"; if they have asked to be called something else, only that"), trato));
		}
		s += mundo::Fixo(c, j, a_dito, g_carga);
		const auto cel = j->GetParentCell();
		auto lugar = mundo::Nome(j->currentLocation);
		if (lugar.empty() && cel) {
			lugar = mundo::Nome(cel);
		}
		s += fmt::format(FMT_STRING(" Place: {}{}."), lugar.empty() ? "the open Commonwealth"s : lugar, cel && cel->IsInterior() ? ", indoors" : ", outdoors");
		if (const auto k = RE::Calendar::GetSingleton(); k && k->gameHour) {
			if (k->gameDaysPassed) {
				s += fmt::format(FMT_STRING(" Day {} of the player's journey."), static_cast<int>(k->gameDaysPassed->value) + 1);
			}
			if (k->gameYear && k->gameMonth && k->gameDay) {
				s += " Date: " + util::Data(k->gameYear->value, k->gameMonth->value, k->gameDay->value) + ".";
			}
			s += " Time: " + util::Hora(k->gameHour->value) + ".";
		}
		if (const auto av = RE::ActorValue::GetSingleton(); av && av->health) {
			const auto vida = [&](const RE::Actor* a_a) {
				const auto m = a_a->GetPermanentActorValue(*av->health);
				return m > 0 ? std::clamp(static_cast<int>(a_a->GetActorValue(*av->health) * 100.0F / m), 0, 100) : 100;
			};
			s += fmt::format(FMT_STRING(" Player health: {}%. Your own condition: {}%."), vida(j), vida(c));
		}
		s += radio::Agora(c, j) + mundo::Estado(c, j, !a_dito.empty());
		if (g_rastroLiga && static_cast<std::size_t>(a_quem) < g_rastro.size() && mundo::MesmoLugar(c, j)) {
			s += g_rastro[static_cast<std::size_t>(a_quem)].Texto(Lugar3(j), Lugar3(c), Mapa(j), static_cast<std::size_t>(g_rastroQuantas.load()), g_rastroCada);
		}
		return s;
	}

	// Para a memoria: em que ponto ela esta, e o dia, a hora e o lugar em uma linha.
	std::string Onde(const RE::PlayerCharacter* j)
	{
		std::string s;
		if (const auto k = RE::Calendar::GetSingleton(); k && k->gameHour && k->gameYear && k->gameMonth && k->gameDay) {
			s = util::Data(k->gameYear->value, k->gameMonth->value, k->gameDay->value) + ", " + util::Hora(k->gameHour->value);
		}
		if (j) {
			auto lugar = j->currentLocation ? RE::TESFullName::GetFullName(*j->currentLocation) : ""sv;
			if (const auto c = j->GetParentCell(); lugar.empty() && c) {
				lugar = RE::TESFullName::GetFullName(*c);
			}
			s += (s.empty() ? "" : ", ") + (lugar.empty() ? "the open Commonwealth"s : std::string(lugar));
		}
		std::erase_if(s, [](unsigned char c) { return c < 0x20; });
		return s;
	}

	std::string Quando(const std::string& a_quem)
	{
		const auto j = RE::PlayerCharacter::GetSingleton();
		const auto n = j ? j->GetNPC() : nullptr;
		return Lembranca(a_quem, n ? RE::TESFullName::GetFullName(*n) : ""sv) + "\t" + Onde(j);
	}

	// ------------------------------------------------------------ ouvir o jogo
	// Toda fala com legenda passa por SubtitleManager::ShowSubtitle, ja com o texto final (mods de dialogo inclusos) e antes de o
	// jogo olhar se as legendas estao ligadas. Cada companion guarda so o que foi dito perto dele.
	// O jogador escolheu esta fala, ou a personagem disse sozinha? Escolha e a que esta em uma das quatro respostas da cena.
	bool Escolheu(const RE::PlayerCharacter* a_j, const RE::TESTopicInfo* a_i)
	{
		const auto cena = a_j->GetCurrentScene();
		const auto t = a_i ? a_i->parentTopic : nullptr;
		if (!cena || !t) {
			return false;
		}
		for (const auto x : cena->actions) {
			const auto b = reinterpret_cast<const std::byte*>(x);
			const auto v = b ? *reinterpret_cast<const std::uintptr_t* const*>(b) : nullptr;
			if (!v || std::find(v, v + 12, RVA(0x2C4660)) == v + 12) {
				continue;  // so BGSSceneActionPlayerDialogue: 98 = as quatro falas, B8 = as quatro palavras-chave
			}
			for (int k = 0; k < 4; ++k) {
				if (reinterpret_cast<RE::TESTopic* const*>(b + 0x98)[k] == t || (t->subtypeKeyword && reinterpret_cast<RE::BGSKeyword* const*>(b + 0xB8)[k] == t->subtypeKeyword)) {
					return true;
				}
			}
		}
		return false;
	}

	// Quem esta na conversa aberta com o jogador (MenuTopicManager: 14 = quem fala, 18 = o anterior, 4C = aberta).
	RE::TESObjectREFR* ComQuem()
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

	void Escutou(RE::TESObjectREFR* a_q, const RE::BSFixedStringCS& a_t, const RE::TESTopicInfo* a_i)
	{
		const char* t = a_t.c_str();
		if (!g_ouve || !g_emJogo || !a_q || !t || !*t || !a_q->data.objectReference) {
			return;
		}
		// Gritos de combate e de alerta (3 e 5) encheriam a memoria sem dizer nada.
		if (const auto a = a_i ? a_i->parentTopic : nullptr; a && (a->data.type == 3 || a->data.type == 5)) {
			return;
		}
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!j || std::string_view(t).find_first_not_of(" \t\r\n") == std::string_view::npos || (a_q == j && !g_doJogador && !Escolheu(j, a_i))) {
			return;
		}
		for (int i = 0; i < static_cast<int>(g_todos.size()); ++i) {
			const auto c = Fala(i) ? Ator(i) : nullptr;  // um animal nao guarda conversas
			if (!c || !c->Get3D() || c->IsDead(true) || (c != a_q && (mundo::Distancia(c, a_q) > 1800 || !mundo::MesmoLugar(c, a_q)))) {
				continue;
			}
			const auto& eu = g_todos[static_cast<std::size_t>(i)].c;
			auto nome = a_q == j ? "Player"s : a_q == c ? eu.nome : mundo::Nome(a_q->data.objectReference);
			nome = nome.empty() ? "Someone"s : nome;
			if (a_q == j) {  // com quem o jogador falava: sem isso, o modelo toma toda fala dele como sua
				const auto alvo = ComQuem();
				const auto n = !alvo ? ""s : alvo == c ? eu.nome : mundo::Nome(alvo->data.objectReference);
				nome += n.empty() ? "" : " (to " + n + ")";
			}
			Guarda(i, nome, t);
		}
	}

	using MostraFala = void(void*, RE::TESObjectREFR*, const RE::BSFixedStringCS&, RE::TESTopicInfo*, bool);
	constexpr std::array FALAS{ 0x3EE9A8, 0x3EF081, 0xD92C22, 0xD93AC5, 0xDA9C7C };
	std::array<MostraFala*, FALAS.size()> g_mostraFala{};

	template <std::size_t I>
	void Desvio(void* a_m, RE::TESObjectREFR* a_q, const RE::BSFixedStringCS& a_t, RE::TESTopicInfo* a_i, bool a_p)
	{
		Escutou(a_q, a_t, a_i);
		g_mostraFala[I](a_m, a_q, a_t, a_i, a_p);
	}

	// So onde o jogo ainda tem uma chamada comum; se outro mod ja desviou, a dele continua sendo chamada depois da nossa.
	template <std::size_t... I>
	int LigaOuvido(std::index_sequence<I...>)
	{
		auto& t = F4SE::GetTrampoline();
		int n = 0;
		((*reinterpret_cast<const std::uint8_t*>(RVA(FALAS[I])) == 0xE8 ? (g_mostraFala[I] = reinterpret_cast<MostraFala*>(t.write_call<5>(RVA(FALAS[I]), &Desvio<I>)), ++n) : 0), ...);
		return n;
	}

	// Vai junto com a linha do jogador, uma por linha, marcada com \x01.
	std::string Ouviu(const std::string& a_quem, bool a_envia = true)
	{
		std::string s;
		AnotaFatos(true);
		std::scoped_lock l(g_memoriaTrava);
		if (g_emJogo) {
			auto& meu = g_ouvido[a_quem];
			for (const auto& o : a_envia ? meu.Envia() : meu.Olha()) {
				s += "\x01" + o + "\n";
			}
		}
		return s;
	}

	// ------------------------------------------------------------ programa ao lado
	std::mutex g_canoTrava;
	HANDLE g_ida = INVALID_HANDLE_VALUE;
	std::atomic<int> g_abertas{ 0 };

	void HeardOpenly(std::string a_text);
	void AvisaDepois(std::string a_t)
	{
		OnGameThread([aj = g_aj, t = std::move(a_t)] { Avisa(aj, t.c_str()); });
	}

	// O modelo pediu algo. Uma acao e um sentimento por resposta, e nada se o jogador ja falou outra coisa ou carregou um save.
	void Acao(std::uint32_t a_id, const std::string& a_t)
	{
		static std::uint32_t fez = 0, sentiu = 0;
		const auto c = Ator(g_quem);
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (a_id != g_vez || !g_emJogo || !j || !PorPerto(c)) {
			return;
		}
		if (a_t.starts_with("do ") && g_acoes && fez != a_id) {
			fez = a_id;
			for (const auto* v : { "do attack", "do take", "do open", "do unlock", "do hack", "do search", "do use", "do wear", "do get out", "do catch up", "do leave" }) {
				if (a_t.starts_with(v)) {
					g_encontro.Solta("tem o que fazer");
				}
			}
			if (a_t == "do follow" && g_vem && g_corpo && !mundo::Viaja(c) && !mundo::EmCombate(c) && g_encontro.Vem()) {
				// "Vem aqui" a quem nao viaja com o jogador: seguir viagem ele nao pode, mas chegar perto sim.
				mundo::g_feito = "you came over to the player. You are not travelling together: that takes join.";
				logger::info("acao: follow -> vem ate o jogador, sem virar companheiro de viagem");
				return;
			}
			mundo::g_feito = Fala(g_quem) ? maos::Pede(c, j, a_t.substr(3)) : ""s;  // o cachorro nao tem maos
			if (mundo::g_feito.empty()) {
				mundo::g_feito = mundo::Faz(c, j, a_t.substr(3), Destranca(g_quem));
			}
			logger::info("acao: {} -> {}", a_t.substr(3), mundo::g_feito);
		} else if (a_t.starts_with("feel ") && g_afinidade && sentiu != a_id) {
			sentiu = a_id;
			g_sentiu = GetTickCount64();
			logger::info("afinidade: {} -> {}", a_t.substr(5), mundo::Sente(a_t.substr(5)) ? "enviado ao jogo" : "ignorado");
		}
	}

	// Um gesto na hora marcada, no fio principal. "glance" e nosso: em combate, uma olhada para o jogador quando ele comeca a falar.
	void Gesto(std::uint32_t a_id, const std::string& a_t)
	{
		const auto a = a_t.starts_with("step ") ? AtorMesmo(g_quem) : Ator(g_quem);
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!g_emJogo || !j || !g_corpo || !PorPerto(a) || (a_id != g_vez && !a_t.starts_with("step "))) {
			return;
		}
		const auto corte = a_t.find(' ');
		const auto tipo = a_t.substr(0, corte), nome = corte == a_t.npos ? ""s : a_t.substr(corte + 1);
		const bool luta = mundo::EmCombate(a);
		if (tipo == "glance") {
			if (luta) {
				g_encontro.Olha(a, j, 1600);
			}
		} else if (tipo == "look") {
			const auto n = static_cast<std::size_t>(std::strtoul(nome.c_str(), nullptr, 10));
			const auto alvo = n >= 1 && n <= mundo::g_lista.size() ? mundo::g_lista[n - 1].get() : nullptr;
			const auto o = nome == "player" ? static_cast<RE::TESObjectREFR*>(j) : alvo.get();
			if (o && o != a && o->Get3D()) {
				g_encontro.Olha(a, o, luta ? 1600 : 2400);
			}
			logger::info("olhar: {} -> {}", nome, o ? "ok" : "nao esta mais la");
		} else if (tipo == "come") {
			logger::info("vem: {}", g_vem && !luta && g_encontro.Vem() ? "ok" : "agora nao");
		} else if (tipo == "face") {
			const bool ok = Corpo::Rosto(a, nome);
			g_rosto = g_rosto || ok;
			logger::info("rosto: {} -> {}", nome, ok ? "ok" : "este corpo nao tem");
		} else if (tipo == "emote" || tipo == "step") {
			// "step 2 garden": a continuacao de um gesto de varias partes. Essa sempre vai, para nada ficar preso no meio.
			const std::size_t parte = tipo == "step" ? std::strtoul(nome.c_str(), nullptr, 10) : 0;
			const auto qual = tipo == "step" ? nome.substr(nome.find(' ') + 1) : nome;
			const auto g = Corpo::Acha(qual);
			if (!g || parte >= g->pecas.size() || (!parte && (luta || a->GetCurrentScene() || static_cast<int>(a->interactingState) != 0))) {
				logger::info("gesto: {} -> {}", qual, g ? "agora nao" : "este corpo nao tem");
				return;
			}
			const auto& p = g->pecas[parte];
			const bool ok = Corpo::Faz(a, p);
			logger::info("gesto: {} parte {} -> {}", qual, parte + 1, ok ? "tocou" : "o jogo recusou");
			g_encontro.Quieto(static_cast<std::uint64_t>(p.espera * 1000.0F) + 3500);
			if (ok && parte + 1 < g->pecas.size()) {
				std::scoped_lock l(g_agendaTrava);
				g_agenda.push_back({ GetTickCount64() + static_cast<std::uint64_t>(p.espera * 1000.0F), a_id, "step " + std::to_string(parte + 1) + " " + qual });
			}
		}
	}

	void Escuta(HANDLE a_volta)
	{
		std::vector<std::pair<std::string, float>> gestos;  // os da proxima fala
		std::uint32_t deQuem = 0;
		canal::Quadro q;
		// A frase que esta chegando em pedacos.
		std::shared_ptr<corrente::Fala> vem;
		std::unique_ptr<corrente::Pausas> pausas;
		std::size_t letras = 0;
		float primeiro = 0;
		const auto larga = [&] {  // o resto nao vem mais
			if (vem) {
				vem->fim = true;
				vem.reset();
			}
		};
		while (canal::Recebe(a_volta, q)) {
			if (q.tipo == canal::kOla) {
				logger::info("{}, ligacao {}", q.texto, q.id);
				if (!q.extra.empty()) {
					AvisaDepois(q.extra);
				}
				continue;
			}
			if (q.tipo == canal::kMemoria) {  // vale mesmo que o jogador ja tenha dito outra coisa
				std::scoped_lock l(g_memoriaTrava);
				if (q.id == g_carga && Companion::IdCerto(q.texto)) {
					g_lembra[q.texto] = static_cast<std::uint32_t>(std::strtoul(q.extra.c_str(), nullptr, 10));
					g_ouvido[q.texto].enviadas.clear();  // ja esta na memoria dele
				}
				continue;
			}
			if (g_openMic && q.id == g_openMic && (q.tipo == canal::kDitado || q.tipo == canal::kNivel)) {
				if (q.tipo == canal::kNivel) {
					OpenMicrophoneMenu::level = q.texto == "-" ? -1 : std::atoi(q.texto.c_str());
					continue;
				}
				OpenMicrophoneMenu::level = 0;
				if (!q.extra.empty()) {  // it closed by itself: no microphone or no model
					g_openMic = 0;
					g_openMicRetry = GetTickCount64() + 60000;
					AvisaDepois(q.extra);
				} else if (!q.texto.empty()) {
					OnGameThread([t = std::move(q.texto)]() mutable { HeardOpenly(std::move(t)); });
				}
				continue;
			}
			if (q.tipo == canal::kDitado || q.tipo == canal::kNivel) {
				if (q.id != g_escuta) {
					continue;  // de uma escuta que o jogador ja largou
				}
				if (q.tipo == canal::kNivel) {
					Caixa::Volume(q.texto == "-" ? -1 : std::atoi(q.texto.c_str()));
				} else {
					g_ordem = 'n';
					Caixa::Ouviu(std::move(q.texto), std::move(q.extra));
				}
				continue;
			}
			if (q.id != g_vez) {
				continue;
			}
			if (deQuem != q.id) {
				deQuem = q.id;
				gestos.clear();
				larga();
			}
			if (q.tipo == canal::kFalhou) {
				Falhou(q.id);
				continue;
			}
			if (q.tipo == canal::kFim) {
				g_espera = 0;
			}
			if (q.tipo == canal::kGesto) {
				gestos.emplace_back(std::move(q.texto), std::clamp(static_cast<float>(std::atof(q.extra.c_str())), 0.0F, 1.0F));
				continue;
			}
			if (q.tipo == canal::kFim && !gestos.empty()) {  // depois da ultima palavra
				std::scoped_lock l(g_filaTrava);
				g_fila.push_back({ q.id, {}, {}, 0, std::exchange(gestos, {}) });
				continue;
			}
			if (q.tipo == canal::kPedaco) {
				auto w = util::LeWav(q.extra).value_or(util::Wav{});
				if (!q.texto.empty()) {
					larga();
					vem = std::make_shared<corrente::Fala>();
					vem->taxa = w.taxa;
					vem->desde = GetTickCount64();
					pausas = std::make_unique<corrente::Pausas>(w.taxa, g_aj.pausas);
					letras = q.texto.size();
				}
				if (!vem || !vem->taxa || (!w.amostras.empty() && w.taxa != vem->taxa)) {
					continue;
				}
				const bool fim = q.extra.empty();
				util::Wav bom{ vem->taxa, pausas->Mais(w.amostras, fim) };
				util::Volume(bom, g_aj.volume);
				{
					std::scoped_lock l(vem->trava);
					vem->som.insert(vem->som.end(), bom.amostras.begin(), bom.amostras.end());
				}
				if (!q.texto.empty()) {
					primeiro = vem->Segundos();
					if (!g_guarda) {
						std::scoped_lock l(g_memoriaTrava);
						for (auto& [quem, o] : g_ouvido) {
							o.enviadas.clear();
						}
					}
					std::scoped_lock l(g_filaTrava);
					g_fila.push_back({ q.id, std::move(q.texto), {}, 0, std::exchange(gestos, {}), vem });
				}
				if (fim) {
					std::scoped_lock l(g_ritmoTrava);
					g_ritmo.Aprende(letras, vem->Segundos(), vem->Segundos() - primeiro, static_cast<float>(GetTickCount64() - vem->desde) / 1000.0F);
					larga();
				}
				continue;
			}
			if (q.tipo == canal::kFala) {
				if (!g_guarda) {  // sem memoria nao vem confirmacao: responder ja basta
					std::scoped_lock l(g_memoriaTrava);
					for (auto& [quem, o] : g_ouvido) {
						o.enviadas.clear();
					}
				}
				auto w = util::LeWav(q.extra).value_or(util::Wav{});
				std::scoped_lock l(g_filaTrava);
				g_fila.push_back({ q.id, std::move(q.texto), std::move(w), 0, std::exchange(gestos, {}) });
			} else if (q.tipo == canal::kAcao) {
				OnGameThread([id = q.id, t = std::move(q.texto)] { Acao(id, t); });
			} else if (q.tipo == canal::kOlha) {
				Foto::Pede(q.id, g_quem, Foto::Qual(q.texto));
			} else if (q.tipo == canal::kAviso) {
				AvisaDepois(q.texto);
			}
		}
		larga();
		CloseHandle(a_volta);
		std::scoped_lock l(g_canoTrava);
		if (g_ida != INVALID_HANDLE_VALUE) {
			CloseHandle(g_ida);
			g_ida = INVALID_HANDLE_VALUE;
		}
		logger::warn("o programa ao lado fechou");
	}

	// O AI Companion Framework vem pronto dentro do mod. O que e do jogador fica em Documentos\\My Games\\Fallout4\\FullAICompanions.
	fs::path Programa() { return g_dados / "F4SE" / "Plugins" / MOD / "framework" / "AICompanionFramework.exe"; }
	std::wstring VozJunto() { return L" /engine \"" + (Programa().parent_path() / "engine").wstring() + L"\""; }  // o arquivo extra com a voz, se foi instalado
	fs::path Pessoal()
	{
		wchar_t docs[MAX_PATH]{};
		return SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, docs)) ? fs::path(docs) / "My Games" / "Fallout4" / MOD : fs::path{};
	}

	// So nos fios do plugin: pode esperar alguns segundos. Chamar com g_canoTrava presa.
	bool Liga()
	{
		if (g_ida != INVALID_HANDLE_VALUE) {
			return true;
		}
		const auto pid = GetCurrentProcessId();
		const auto exe = Programa().wstring();
		if (g_abertas >= 4) {
			return false;  // cai sempre: nao insiste
		}
		++g_abertas;
		auto linha = L"\"" + exe + L"\" /run " + std::to_wstring(pid) + L" /data \"" + Pessoal().wstring() + L"\" /logs \"" + (Pessoal().parent_path() / "F4SE").wstring() + L"\" /characters \"" + (g_dados / "F4SE" / "Plugins" / MOD / "companions").wstring() + L"\"" + VozJunto();
		STARTUPINFOW si{};
		si.cb = sizeof(si);
		PROCESS_INFORMATION pi{};
		if (!CreateProcessW(exe.c_str(), linha.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
			logger::error("nao consegui abrir o programa ao lado (erro {})", GetLastError());
			return false;
		}
		CloseHandle(pi.hThread);
		const auto abre = [&](bool a_ida) {
			for (int i = 0; i < 300 && WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT; ++i) {
				const auto h = CreateFileW(canal::Nome(pid, a_ida).c_str(), a_ida ? GENERIC_WRITE : GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
				if (h != INVALID_HANDLE_VALUE) {
					return h;
				}
				Sleep(50);
			}
			return INVALID_HANDLE_VALUE;
		};
		const auto ida = abre(true);
		const auto volta = ida != INVALID_HANDLE_VALUE ? abre(false) : INVALID_HANDLE_VALUE;
		if (volta == INVALID_HANDLE_VALUE) {
			logger::error("o programa ao lado nao respondeu");
			TerminateProcess(pi.hProcess, 1);
			CloseHandle(pi.hProcess);
			if (ida != INVALID_HANDLE_VALUE) {
				CloseHandle(ida);
			}
			return false;
		}
		CloseHandle(pi.hProcess);
		g_ida = ida;
		g_openMic = 0;  // the new program knows nothing of the old one's microphone
		canal::Manda(g_ida, jogo::Ola());
		canal::Manda(g_ida, { canal::kAjustes, 0, AjustesDoPrograma(), {} });
		std::thread(Escuta, volta).detach();
		logger::info("programa ao lado ligado");
		return true;
	}

	// ------------------------------------------------------------ a voz de cada um, do jogo de quem joga
	// Uma vez por companion: as falas de voice.txt saem do jogo para a pasta de vozes do jogador. Fio proprio; do jogo so se pede uma fala
	// por vez, para nao segurar o quadro.
	void PreparaVozes()
	{
		static std::atomic<bool> andando{ false };
		if (DoMenu("bVozDoJogo", "1") == "0" || andando.exchange(true)) {
			return;
		}
		std::thread([aj = g_aj] {
			std::error_code ec;
			const auto pessoal = Pessoal();
			wchar_t motor[16]{};  // sem o motor de voz nao ha para que
			GetPrivateProfileStringW(L"Voice", L"engine", L"", motor, 16, (pessoal / "settings.ini").c_str());
			const bool ha = motor[0] || fs::exists(pessoal / "engine", ec) || fs::exists(Programa().parent_path() / "engine", ec);
			for (int i = 0; ha && !pessoal.empty() && i < static_cast<int>(g_todos.size()); ++i) {
				const auto& c = g_todos[static_cast<std::size_t>(i)].c;
				const auto t = util::Le(g_dados / "F4SE" / "Plugins" / MOD / "companions" / c.id / "voice.txt");
				Receita r;
				if (!t || !c.fala || Desligado(i)) {
					continue;
				}
				if (const auto erro = Receita::Le(*t, c.arquivo, r); !erro.empty()) {
					logger::warn("companion '{}': voice.txt ignored: {}", c.id, erro);
					continue;
				}
				const auto pasta = pessoal / "voices" / c.id;
				if (!r.Falta(pasta)) {
					continue;
				}
				const auto comeco = GetTickCount64();
				const auto quantas = std::max<std::size_t>(1, r.vozes.size());
				std::map<std::pair<std::uint32_t, int>, std::vector<Receita::Fala>> falas;
				std::atomic<std::uint64_t> pior{ 0 };  // a maior parada do jogo, em microssegundos
				bool veio = true;
				for (const auto& o : r.ocasioes) {
					for (const auto& l : o.linhas) {
						auto& f = falas[{ l.ref, l.numero }];
						if (!f.empty() || !veio) {
							continue;
						}
						struct Pedido
						{
							gravacoes::Crua crua;
							std::uint64_t levou{ 0 };
							std::atomic<bool> pronto{ false };
						};
						const auto p = std::make_shared<Pedido>();
						OnGameThread([p, r, l, i] {
							const auto a = std::chrono::steady_clock::now();
							p->crua = gravacoes::Pega(Forma(l.ref, r.arquivo), l, r, AtorMesmo(i));
							p->levou = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - a).count());
							p->pronto = true;
						});
						for (int k = 0; k < 6000 && !p->pronto; ++k) {
							Sleep(5);
						}
						veio = p->pronto;
						if (!veio) {
							break;
						}
						pior = std::max(pior.load(), p->levou);
						f.resize(quantas);
						for (std::size_t v = 0; v < p->crua.sons.size(); ++v) {
							f[v] = { p->crua.sons[v].empty() ? util::Wav{} : xwm::Le(p->crua.sons[v]), p->crua.dito };
							Receita::Ganho(f[v].som);
							if (!f[v].Serve()) {
								logger::warn("companion '{}': line {:06X}_{} is not usable for voice {}", c.id, l.ref, l.numero, v + 1);
							}
						}
					}
				}
				const auto nova = pessoal / "voices" / (c.id + ".part");
				fs::remove_all(nova, ec);
				int feitas = 0;
				for (std::size_t v = 0; veio && v < quantas; ++v) {
					const auto n = r.Grava(v ? nova / Receita::Minuscula(r.vozes[v]) : nova, [&](const Receita::Linha& l) { return &falas[{ l.ref, l.numero }][v]; });
					if (!v && !n) {
						break;
					}
					feitas += n;
				}
				const bool ok = feitas && Receita::Troca(nova, pasta, r.marca);
				fs::remove_all(nova, ec);
				logger::info("voz de {}: {} ocasioes tiradas do jogo em {} ms, maior parada {:.1f} ms{}", c.id, feitas, GetTickCount64() - comeco, static_cast<double>(pior) / 1000.0, ok ? "" : "; NAO deu");
				if (!ok) {
					OnGameThread([aj, nome = c.nome] { Avisa(aj, (nome + "'s voice could not be read from your game. See FullAICompanions.log.").c_str()); });
				}
			}
			andando = false;
		}).detach();
	}

	// a_gravacao: so de um comentario, como o jogo a guarda. O Framework recebe WAV; abrir a do jogo e trabalho nosso, fora do fio principal.
	void Envia(canal::Quadro a_q, std::string a_gravacao = {})
	{
		{
			std::scoped_lock l(g_filaTrava);
			g_fila.clear();
		}
		std::thread([q = std::move(a_q), g = std::move(a_gravacao)]() mutable {
			if (q.tipo == canal::kComentario) {
				const auto w = g.empty() ? util::Wav{} : xwm::Le(g);
				const auto som = w.amostras.empty() ? std::string{} : util::FazWav(w);
				q.extra = std::to_string(som.size()) + "\n" + som + q.extra;
			}
			std::scoped_lock l(g_canoTrava);
			if (q.tipo == canal::kEsquece && g_ida == INVALID_HANDLE_VALUE) {
				return;  // nem ligou ainda: nada a esquecer
			}
			if (q.id != g_vez) {
				return;
			}
			bool ok = Liga();
			if (ok && q.tipo == canal::kComentario) {  // o corpo dele e o menu podem ter mudado desde a ultima conversa
				ok = canal::Manda(g_ida, { canal::kAjustes, 0, AjustesDoPrograma(), {} });
			}
			ok = ok && canal::Manda(g_ida, q);
			if (!ok && q.tipo == canal::kLinha) {
				g_espera = 0;
				AvisaDepois("The companion program is not running. Check FullAICompanions.log.");
			} else if (!ok && q.tipo == canal::kComentario) {
				Falhou(q.id);
			}
		}).detach();
	}

	// ------------------------------------------------------------ comentarios
	// O jogo escolhe a hora de um comentario; a frase e nossa. Um de cada vez, e nunca por cima de uma conversa.
	struct Pendente
	{
		std::uint32_t id{ 0 };
		int quem{ -1 };
		std::uint64_t quando{ 0 };
		comentario::Pedido p;
	};
	std::mutex g_pendenteTrava;
	Pendente g_pendente;

	bool Ocupado()
	{
		const auto t = GetTickCount64();
		if (Caixa::aberta || (g_espera && t - g_espera < 40000) || t < g_ocupado + 4000) {
			return true;
		}
		std::scoped_lock l(g_filaTrava);
		return !g_fila.empty();
	}

	int Qual(const RE::TESObjectREFR* a_r)
	{
		for (int i = 0; a_r && i < static_cast<int>(g_todos.size()); ++i) {
			if (g_todos[static_cast<std::size_t>(i)].forma == a_r->GetFormID()) {
				return Desligado(i) ? -1 : i;
			}
		}
		return -1;
	}

	// Chamada pelo jogo, em qualquer fio, com a fala original pronta para sair.
	comentario::Destino Decide(RE::Actor* a_a, bool a_afinidade)
	{
		static std::atomic<std::uint64_t> ultimo{ 0 };
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!g_comenta || !g_emJogo || !j || Qual(a_a) < 0 || !Fala(Qual(a_a)) || !(g_parados || mundo::Viaja(a_a))) {
			return comentario::Destino::Original;
		}
		const auto ui = RE::UI::GetSingleton();
		if (!PorPerto(a_a) || mundo::EmCombate(a_a) || mundo::Hostil(a_a, j) || mundo::Distancia(a_a, j) > 1800 || !ui || ui->GetMenuOpen("DialogueMenu")) {
			return comentario::Destino::Original;
		}
		const auto t = GetTickCount64();
		thread_local std::minstd_rand sorte{ std::random_device{}() };
		if (a_afinidade && !Ocupado()) {
			ultimo = t;
			return comentario::Destino::Troca;
		}
		if (Ocupado() || t - ultimo < g_comentaPausa || std::uniform_int_distribution<int>(1, 100)(sorte) <= g_comentaGuarda) {
			return comentario::Destino::Anota;
		}
		ultimo = t;
		return comentario::Destino::Troca;
	}

	// Fio principal. a_p.som vazio = o motivo e nosso, e nao ha fala do jogo para o lugar.
	void Comenta(int a_quem, comentario::Pedido a_p)
	{
		const auto a = Ator(a_quem);
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!j || !g_emJogo || !PorPerto(a) || Ocupado() || TelaAberta()) {
			return;
		}
		const auto id = g_todos[static_cast<std::size_t>(a_quem)].c.id;
		auto som = a_p.som.empty() || !g_entonacao ? std::string{} : comentario::Gravacao(a_p.som);
		if (g_quem != a_quem && g_legenda.exchange(0)) {
			EscondeLegenda();
		}
		g_quem = a_quem;
		Corpo::Veste(a);
		g_vestido = a_quem;
		const auto vez = ++g_vez;
		g_comento = vez;
		g_comentoDesde = GetTickCount64();
		g_espera = GetTickCount64();
		logger::info("comentario {}: a {}, gravacao do jogo com {} bytes", vez, id, som.size());  // nunca o texto
		auto extra = id + "\n" + Quando(id) + "\n" + Ouviu(id, false) + Situacao(a_quem, {});
		canal::Quadro q{ canal::kComentario, vez, a_p.momento + "\x1F" + a_p.frase, std::move(extra) };
		{
			std::scoped_lock l(g_pendenteTrava);
			g_pendente = { vez, a_quem, GetTickCount64(), std::move(a_p) };
		}
		Envia(std::move(q), std::move(som));
	}

	// O comentario nao vai sair: diz o do jogo, se ainda faz sentido.
	void Falhou(std::uint32_t a_id)
	{
		OnGameThread([a_id] {
			Pendente p;
			{
				std::scoped_lock l(g_pendenteTrava);
				if (g_pendente.id != a_id) {
					return;
				}
				p = std::exchange(g_pendente, {});
			}
			if (a_id != g_vez) {
				return;
			}
			g_espera = 0;
			const auto a = Ator(p.quem);
			const bool serve = p.p.info && GetTickCount64() - p.quando < 6000 && PorPerto(a) && !TelaAberta();
			logger::info("comentario {}: nao saiu, {}", a_id, serve ? "vai o do jogo" : "fica calado");
			if (serve) {
				comentario::Diz(a, p.p);
			}
		});
	}

	// ---- gostou ou nao gostou
	struct Achou
	{
		std::string frase;
		std::uint64_t quando{ 0 };
	};
	std::mutex g_achouTrava;
	std::map<std::uint32_t, Achou> g_achou;  // por companion, so o ultimo

	// Do fio que for: a fala do jogo sobre isso esta saindo agora. Tira, para nao comentar duas vezes.
	std::string TiraOpiniao(RE::Actor* a_a)
	{
		std::scoped_lock l(g_achouTrava);
		const auto i = g_achou.find(a_a->GetFormID());
		if (i == g_achou.end()) {
			return {};
		}
		auto f = std::move(i->second.frase);
		g_achou.erase(i);
		return f;
	}
	void Gostou()
	{
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!j || !g_emJogo || !g_comenta || !g_gostos) {
			return;
		}
		const auto t = GetTickCount64();
		for (const auto& ato : gosto::Novos(g_carga)) {
			const auto nome = comentario::Minuscula(ato.qual->formEditorID.c_str());
			for (int i = 0; i < static_cast<int>(g_todos.size()); ++i) {
				const auto a = Ator(i);
				// O mesmo que o script do jogo exige: ja ter viajado com o jogador e estar perto.
				if (!PorPerto(a) || !Fala(i) || a->IsDead(true) || !(g_parados || mundo::Viaja(a)) || !mundo::NaFaccao(a, 0xA1B85) || mundo::Distancia(a, j) > 2500 || !mundo::MesmoLugar(a, j)) {
					continue;
				}
				const int grau = gosto::Acha(a, ato);
				const bool nosso = t - g_sentiu < 6000 && nome.starts_with("ca__customevent_");
				logger::info("afinidade: {} -> {} {}{}", ato.qual->formEditorID.c_str(), g_todos[static_cast<std::size_t>(i)].c.id, grau, nosso ? ", veio da nossa conversa" : "");
				auto f = grau && !nosso ? gosto::Frase(nome, [](const std::string& k) { return comentario::Ocasiao(k); }) : std::string{};
				if (!f.empty()) {
					std::scoped_lock l(g_achouTrava);
					g_achou[a->GetFormID()] = { f + gosto::Opiniao(grau), t };
				}
			}
		}
		// O jogo espera um segundo antes da fala dele. Passou disso e ela nao veio: o comentario e so nosso, sem gravacao para guiar.
		static std::uint64_t ultimo = 0;
		for (int i = 0; i < static_cast<int>(g_todos.size()); ++i) {
			const auto a = Ator(i);
			if (!a) {
				continue;
			}
			std::string f;
			{
				std::scoped_lock l(g_achouTrava);
				const auto k = g_achou.find(a->GetFormID());
				if (k == g_achou.end() || t - k->second.quando < 3500) {
					continue;
				}
				const auto ui = RE::UI::GetSingleton();
				const bool velho = t - k->second.quando > 45000;
				const bool agora = PorPerto(a) && !TelaAberta() && !Ocupado() && t - ultimo > g_comentaPausa && !mundo::EmCombate(a) && !mundo::EmCombate(j) && !mundo::Hostil(a, j) && !a->GetCurrentScene() && ui && !ui->GetMenuOpen("DialogueMenu");
				if (!velho && !agora) {
					continue;
				}
				f = std::move(k->second.frase);
				g_achou.erase(k);
				if (velho) {  // nao houve hora boa: fica entre o que ele notou
					std::scoped_lock m(g_memoriaTrava);
					g_ouvido[g_todos[static_cast<std::size_t>(i)].c.id].Anota(f, Onde(j));
					continue;
				}
			}
			ultimo = t;
			logger::info("afinidade: o jogo nao disse nada, comenta por conta propria");
			comentario::Pedido p;
			p.momento = std::move(f);
			Comenta(i, std::move(p));
			break;
		}
	}

	// Algumas vezes por segundo, no fio principal: o jogador esta parado, encarando um companion?
	void Encarou()
	{
		static comentario::Encara conta;
		static std::uint64_t ultima = 0;
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!j || !g_encara || !g_emJogo) {
			return;
		}
		const auto t = GetTickCount64();
		const auto r = Opcao::Alvo();
		const int i = Qual(r.get());
		const auto a = i >= 0 ? Ator(i) : nullptr;
		const bool vale = a && (g_parados || mundo::Viaja(a)) && PorPerto(a) && !TelaAberta() && !Ocupado() && t > g_ocupado + 15000 && !mundo::EmCombate(j) && !mundo::EmCombate(a) && !mundo::Hostil(a, j) && !a->GetCurrentScene() && !a->IsDead(true);
		if (!conta.Olha(j->data.location.x, j->data.location.y, vale ? r->GetFormID() : 0, t, g_encaraMs)) {
			return;
		}
		auto m = comentario::Ocasiao("stare");
		if (m.empty() || (ultima && t - ultima < g_encaraPausa)) {
			return;
		}
		ultima = t;
		logger::info("encarou: {:.1f} s", static_cast<double>(g_encaraMs) / 1000.0);
		comentario::Pedido p;
		p.momento = std::move(m);
		Comenta(i, std::move(p));
	}

	// ------------------------------------------------------------ o que aconteceu
	// Junta em uma anotacao o que cada um percebeu. a_tudo: agora mesmo, porque a conversa ou o save nao espera.
	void AnotaFatos(bool a_tudo)
	{
		const auto agora = GetTickCount64();
		for (std::size_t i = 0; i < g_fatos.size() && i < g_todos.size(); ++i) {
			auto& f = g_fatos[i];
			if (f.Vazia() || !(a_tudo || f.Pronta(agora, 45000))) {
				continue;
			}
			std::scoped_lock l(g_memoriaTrava);
			g_ouvido[g_todos[i].c.id].Anota(f.Texto(), f.Quando());
			f.Esquece();
		}
	}
	void Acontece()
	{
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!j || !g_emJogo) {
			return;
		}
		g_fatos.resize(g_todos.size());
		const auto crus = acontece::Colhe(j);
		const auto agora = GetTickCount64();
		for (std::size_t i = 0; !crus.empty() && i < g_todos.size(); ++i) {
			const auto a = Ator(static_cast<int>(i));
			if (!PorPerto(a) || !Fala(static_cast<int>(i))) {
				continue;
			}
			for (const auto& c : crus) {
				const auto d = acontece::Diz(c, a, j);
				if (!d || (!d->desfaz.empty() && g_fatos[i].Tira(d->desfaz, d->coisa))) {
					continue;
				}
				if (d->troca) {
					g_fatos[i].Troca(d->faz, d->coisa, Onde(j), agora);
				} else {
					g_fatos[i].Poe(d->faz, d->coisa, Onde(j), agora, d->soma);
				}
				if (static int n = 0; n < 40) {
					++n;
					logger::info("fato: {} {}", d->faz, d->coisa);
				}
			}
		}
		AnotaFatos(false);
	}

	// ------------------------------------------------------------ Idiot Savant
	// O perk multiplica a experiencia na hora de receber (entrada 0x16). Nada mais no jogo a multiplica tanto.
	using Experiencia = void(int, RE::Actor*, void*, void*, float*);
	Experiencia* g_experiencia = nullptr;
	void Ganhou(int a_e, RE::Actor* a_a, void* a_arma, void* a_alvo, float* a_n)
	{
		const float antes = a_n ? *a_n : 0;
		g_experiencia(a_e, a_a, a_arma, a_alvo, a_n);
		if (!a_n || antes <= 0 || *a_n < antes * 2.5F || a_a != RE::PlayerCharacter::GetSingleton()) {
			return;
		}
		logger::info("idiot savant: x{:.1f}", *a_n / antes);
		OnGameThread([] {
			const auto m = comentario::Ocasiao("idiot savant");
			const auto j = RE::PlayerCharacter::GetSingleton();
			for (int i = 0; !m.empty() && g_idiota && g_emJogo && j && i < static_cast<int>(g_todos.size()); ++i) {
				if (const auto c = Ator(i); PorPerto(c) && Fala(i) && mundo::Distancia(c, j) < 1800 && mundo::MesmoLugar(c, j)) {
					std::scoped_lock l(g_memoriaTrava);
					g_ouvido[g_todos[static_cast<std::size_t>(i)].c.id].Anota(m, Onde(j));
				}
			}
		});
	}

	// Tudo o que desvia codigo do jogo, uma vez, ao carregar.
	void LigaDesvios()
	{
		F4SE::AllocTrampoline(14 * FALAS.size() + 192);
		Foto::ator = [](std::uint32_t a_q) { return Ator(a_q); };
		Foto::aoSair = [](std::uint32_t a_id, std::string a_b) {
			std::scoped_lock l(g_canoTrava);
			if (a_id == g_vez && g_ida != INVALID_HANDLE_VALUE) {
				canal::Manda(g_ida, { canal::kVista, a_id, std::to_string(Foto::L) + " " + std::to_string(Foto::A), std::move(a_b) });
			}
		};
		logger::info("vista: {}", Foto::Liga() ? "ligada" : "outro mod ja mexeu ali; ele nao vai poder olhar");
		logger::info("ouvido: {} de {} pontos ligados", LigaOuvido(std::make_index_sequence<FALAS.size()>{}), FALAS.size());
		logger::info("comentarios: {}", comentario::Liga() ? "ligado" : "outro mod ja mexeu ali; ficam os do jogo");
		if (*reinterpret_cast<const std::uint8_t*>(RVA(0xDB917B)) == 0xE8) {
			g_experiencia = reinterpret_cast<Experiencia*>(F4SE::GetTrampoline().write_call<5>(RVA(0xDB917B), &Ganhou));
		}
		logger::info("historia: {}", acontece::LigaHistoria() ? "ligada" : "outro mod ja mexeu ali; crimes ficam so pelas contagens");
		logger::info("idiot savant: {}", g_experiencia ? "ligado" : "nao achei o ponto");
	}

	// Lugares, gente e coisas deste mundo: speech-names.txt, lido uma vez. As linhas vao como estao; as de ; sao notas.
	const std::string& NomesDoMundo()
	{
		static const std::string s = [] {
			std::string r;
			std::ifstream f(g_dados / "F4SE" / "Plugins" / MOD / "speech-names.txt");
			for (std::string l; std::getline(f, l);) {
				if (!l.empty() && l[0] != ';' && l[0] != '\r' && r.size() < 16000) {
					r += l + "\n";
				}
			}
			return r;
		}();
		return s;
	}

	// O microfone grava no programa ao lado, e so desde que o jogador pediu ate ele terminar, se calar ou desistir.
	void Microfone(char a_ordem, const std::string& a_nomes)
	{
		if (a_ordem != '1') {
			g_ordem = a_ordem;  // o fio abaixo avisa
			return;
		}
		g_ordem = 0;
		std::thread([a_nomes, id = ++g_escuta] {
			const auto manda = [&](const char* a_t) {
				std::scoped_lock l(g_canoTrava);
				return Liga() && canal::Manda(g_ida, { canal::kMicrofone, id, a_t, a_nomes });
			};
			bool ok = false;
			{
				std::scoped_lock l(g_canoTrava);
				ok = Liga() && canal::Manda(g_ida, { canal::kAjustes, 0, AjustesDoPrograma(), {} });
			}
			ok = ok && manda("1");
			while (ok && g_escuta == id && !g_ordem) {
				Sleep(10);
			}
			if (ok && g_ordem != 'n') {
				ok = manda(g_escuta == id && g_ordem == '0' ? "0" : "x");
			}
			if (!ok && g_escuta == id) {
				Caixa::Ouviu({}, "The companion program is not running.");
			}
		}).detach();
	}

	// Com quem se pode falar agora pela opcao na tela.
	bool ServeOpcao(const RE::TESObjectREFR* a_r)
	{
		const auto j = RE::PlayerCharacter::GetSingleton();
		for (int i = 0; g_opcao && g_emJogo && j && i < static_cast<int>(g_todos.size()); ++i) {
			if (g_todos[static_cast<std::size_t>(i)].forma == a_r->GetFormID()) {
				const auto a = Ator(i);
				return PorPerto(a) && !mundo::EmCombate(a) && !mundo::Hostil(a, j);
			}
		}
		return false;
	}

	// ------------------------------------------------------------ caixa de texto (fio principal)
	// A lista de quem esta por perto, na caixa de mensagem do proprio jogo: anda com o controle e com o teclado.
	std::atomic<std::uint32_t> g_escolhido{ 0 };
	struct Escolha
	{
		virtual ~Escolha() = default;
		virtual void Apertou(char a_n)
		{
			if (a_n >= 0 && static_cast<std::size_t>(a_n) < formas.size()) {
				g_escolhido = formas[static_cast<std::size_t>(a_n)];  // a caixa ainda esta na tela: o fio da tecla abre a conversa quando ela sair
			}
		}
		volatile long usos{ 1 };  // vive ate o jogo fechar; o contador nunca chega a zero
		std::vector<std::uint32_t> formas;
	};
	static_assert(offsetof(Escolha, usos) == 8);
	void MostraLista(const std::vector<int>& a_quem)
	{
		static Escolha volta;
		const auto caixas = *reinterpret_cast<void**>(RVA(0x58D0AE8));
		if (!caixas) {
			return;
		}
		using Nome = RE::BSStringT<char>;
		RE::BSTArray<Nome> botoes;
		const auto poe = [&](const char* a_t) {
			Nome n;
			reinterpret_cast<bool (*)(Nome&, const char*, std::uint64_t)>(RVA(0x44040))(n, a_t, 0);
			botoes.push_back(std::move(n));
		};
		volta.formas.clear();
		for (const int i : a_quem) {
			const auto& t = g_todos[static_cast<std::size_t>(i)];
			volta.formas.push_back(t.forma);
			poe(t.c.nome.c_str());
		}
		poe("Cancel");
		using mostra_t = void(void*, const char*, const char*, void*, int, const RE::BSTArray<Nome>&, bool, bool);
		reinterpret_cast<mostra_t*>(RVA(0x12AD4E0))(caixas, "", "Talk to whom?", &volta, 0x1A, botoes, true, false);
	}

	// Names worth writing correctly: the companions, this place, whoever and whatever is nearby, and the world's own list.
	std::string NamesAround(int a_who)
	{
		std::string r;
		for (const auto& t : g_todos) {
			r += t.c.nome + "\n";
		}
		const auto player = RE::PlayerCharacter::GetSingleton();
		r += mundo::Nome(player->currentLocation) + "\n";
		mundo::Lista(Ator(a_who), player);
		for (const auto& h : mundo::g_lista) {
			if (const auto ref = h.get(); ref && ref->data.objectReference) {
				r += mundo::Nome(ref->data.objectReference) + "\n";
			}
		}
		return r + NomesDoMundo();
	}

	// Only now the voice takes graphics memory: who never talks never pays for it. The other recordings are prepared only while the game is paused.
	void WakeVoice(const std::string& a_id, bool a_paused)
	{
		std::thread([a_id, a_paused] {
			std::scoped_lock l(g_canoTrava);
			if (Liga()) {
				canal::Manda(g_ida, { canal::kAjustes, 0, AjustesDoPrograma(), {} });
				canal::Manda(g_ida, { canal::kPrepara, 0, a_id, a_paused ? "1" : "0" });
			}
		}).detach();
	}

	void SayTo(int a_who, std::string a_text, bool a_spoken)
	{
		const auto id = g_todos[static_cast<std::size_t>(a_who)].c.id;
		logger::info("linha enviada a {} ({} letras)", id, a_text.size());
		if (g_quem != a_who && g_legenda.exchange(0)) {
			EscondeLegenda();  // the previous companion's
		}
		g_quem = a_who;
		g_espera = GetTickCount64();
		auto scene = Situacao(a_who, a_text);
		if (a_spoken) {
			scene += " The player's line was written down from speech: a word or a name may be wrong. Take the meaning that fits, and never mention it.";
		}
		Envia({ canal::kLinha, ++g_vez, std::move(a_text), id + "\n" + Quando(id) + "\n" + Ouviu(id) + scene });
		if (const auto a = Ator(a_who)) {
			g_encontro.Comeca(a);
		}
	}

	// a_forma: a referencia escolhida na tela; 0 = o atalho: so quem viaja com o jogador, ou a lista de quem esta por perto.
	std::atomic<bool> g_lista{ false };
	void AbreCaixa(const Ajustes& a_aj, std::uint32_t a_forma = 0)
	{
		if (TelaAberta()) {
			return;
		}
		const auto j = RE::PlayerCharacter::GetSingleton();
		if (!j) {
			return;
		}
		if (g_todos.empty()) {
			Avisa(a_aj, "No companion was loaded. Check FullAICompanions.log.");
			return;
		}
		int ligados = 0;
		for (int i = 0; i < static_cast<int>(g_todos.size()); ++i) {
			ligados += !Desligado(i);
		}
		if (!ligados) {
			Avisa(a_aj, "Every companion is turned off in the menu.");
			return;
		}
		std::vector<int> perto;
		int parados = 0;
		int quem = -1;
		float menor = 2500.0F;  // uns 35 metros
		bool longe = false;
		for (int i = 0; i < static_cast<int>(g_todos.size()); ++i) {
			const auto a = Ator(i);
			if (!PorPerto(a)) {
				continue;
			}
			const auto &p = a->data.location, &o = j->data.location;
			const float d = std::hypot(p.x - o.x, p.y - o.y, p.z - o.z);
			if (a_forma ? g_todos[static_cast<std::size_t>(i)].forma == a_forma : d < menor && mundo::Viaja(a)) {
				menor = d;
				quem = i;
			}
			if (!a_forma && d < 2500.0F) {
				parados += !mundo::Viaja(a);
				if (perto.size() < 9 && (mundo::Viaja(a) || !(mundo::EmCombate(a) || mundo::Hostil(a, j)))) {
					perto.push_back(i);
				}
			}
			longe = true;
		}
		if (!a_forma && g_lista && perto.size() > 1) {
			std::stable_sort(perto.begin(), perto.end(), [&](int a, int b) { return mundo::Distancia(Ator(a), j) < mundo::Distancia(Ator(b), j); });
			MostraLista(perto);
			return;
		}
		if (!a_forma && g_lista && quem < 0 && !perto.empty()) {
			quem = perto.front();
		}
		if (quem < 0 && parados) {
			Avisa(a_aj, "No companion is travelling with you. Look at one and choose Talk (AI).");
			return;
		}
		const auto nome = g_todos[static_cast<std::size_t>(std::max(quem, 0))].c.nome;
		if (quem < 0) {
			bool viaja = false;  // quem esta em outro lugar do mapa tambem conta
			for (int i = 0; i < static_cast<int>(g_todos.size()); ++i) {
				const auto a = Ator(i);
				viaja |= a && mundo::Viaja(a);
			}
			logger::info("nenhum companion por perto (carregado mas longe: {}, algum viaja: {})", longe, viaja);
			if (!viaja) {
				Avisa(a_aj, "No companion is travelling with you. Find one, look at them and choose Talk (AI).");
				return;
			}
			Avisa(a_aj, ((g_todos.size() == 1 ? nome : "Your companion"s) + (longe ? " is too far away." : " is not nearby.")).c_str());
			return;
		}
		const auto id = g_todos[static_cast<std::size_t>(quem)].c.id;
		Caixa::titulo = "Talk to " + nome;
		Corpo::Veste(Ator(quem));
		g_vestido = quem;
		const auto liga = [](const char* k, const char* d) { return DoMenu(k, d) != "0"; };
		const auto numero = [](const char* k, const char* d, float a_de, float a_ate) { return std::clamp(static_cast<float>(std::atof(DoMenu(k, d).c_str())), a_de, a_ate); };
		Caixa::microfone = liga("bMicrofone", "0");
		Caixa::simbolo = Caixa::microfone && liga("bSimbolo", "0");
		Caixa::pausa = Caixa::simbolo ? liga("bPausaFala", "0") : liga("bPausa", "1");
		Caixa::sozinho = liga("bSilencio", "1");
		Caixa::envia = liga("bEnvia", "1");
		Caixa::confere = numero("fConfere", "1", 0, 10);
		Caixa::jaOuve = liga("bJaOuve", "1");
		Caixa::simTam = numero("fSimTam", "100", 40, 300) / 100;
		Caixa::simX = numero("fSimX", "50", 0, 100) / 100;
		Caixa::simY = numero("fSimY", "72", 0, 100) / 100;
		const auto nomes = Caixa::microfone ? NamesAround(quem) : std::string{};
		Caixa::aoFalar = [nomes](const char* a_ordem) { Microfone(a_ordem[0], nomes); };
		Caixa::aoErro = [a_aj](std::string t) { Avisa(a_aj, t.c_str()); };
		Caixa::aoEnviar = [quem](std::string t) { SayTo(quem, std::move(t), Caixa::ditou); };
		mundo::GuardaOlhar(Ator(quem), j);
		Caixa::Mostra(true);
		WakeVoice(id, Caixa::pausa);
	}

	// ------------------------------------------------------------ listening without the button
	// Off by default. The microphone stays open while the game runs, a companion is near and no screen is open, and closes when the player
	// leaves the game's window. Their voice coming out of the speakers must not answer itself: while it plays, the ears are covered.
	bool JanelaDoJogo();

	void CloseMicrophone()
	{
		OpenMicrophoneMenu::Show(false);
		if (const auto id = g_openMic.exchange(0)) {
			std::thread([id] {
				std::scoped_lock l(g_canoTrava);
				if (g_ida != INVALID_HANDLE_VALUE) {
					canal::Manda(g_ida, { canal::kMicrofone, id, "x", {} });
				}
			}).detach();
		}
	}

	// Who may be spoken to without a button: the same ones the talk key reaches.
	std::vector<int> Reachable()
	{
		std::vector<int> r;
		const auto player = RE::PlayerCharacter::GetSingleton();
		for (int i = 0; player && i < static_cast<int>(g_todos.size()); ++i) {
			const auto a = Desligado(i) ? nullptr : Ator(i);
			if (PorPerto(a) && mundo::Distancia(a, player) < 2500.0F && (mundo::Viaja(a) || (g_lista && !mundo::EmCombate(a) && !mundo::Hostil(a, player)))) {
				r.push_back(i);
			}
		}
		std::stable_sort(r.begin(), r.end(), [&](int a, int b) { return mundo::Distancia(Ator(a), player) < mundo::Distancia(Ator(b), player); });
		return r;
	}

	// Twice a second, on the game's main thread.
	void KeepMicrophone()
	{
		static std::string opened;  // who could be called when it was opened
		const bool wanted = (g_answerToName || g_hearEverything) && g_aj.ativo && g_emJogo && !TelaAberta() && JanelaDoJogo() && GetTickCount64() >= g_openMicRetry;
		const auto who = wanted ? Reachable() : std::vector<int>{};
		if (who.empty()) {
			return CloseMicrophone();
		}
		std::string names;
		for (auto sorted = who; std::sort(sorted.begin(), sorted.end()), !sorted.empty(); sorted.pop_back()) {
			const auto& c = g_todos[static_cast<std::size_t>(sorted.back())].c;
			names += (names.empty() ? "" : ", ") + c.nome + c.heardAs;
		}
		const auto now = (g_hearEverything ? "*" : "") + names;
		if (g_openMic && now == opened) {
			return;
		}
		CloseMicrophone();
		opened = now;
		Caixa::simTam = std::clamp(static_cast<float>(std::atof(DoMenu("fSimTam", "100").c_str())), 40.0F, 300.0F) / 100;
		Caixa::simX = std::clamp(static_cast<float>(std::atof(DoMenu("fSimX", "50").c_str())), 0.0F, 100.0F) / 100;
		Caixa::simY = std::clamp(static_cast<float>(std::atof(DoMenu("fSimY", "72").c_str())), 0.0F, 100.0F) / 100;
		OpenMicrophoneMenu::level = 0;
		OpenMicrophoneMenu::Show(true);
		const auto id = ++g_escuta;
		g_openMic = id;
		std::thread([id, extra = (g_hearEverything ? "" : names) + "\n" + NamesAround(who.front())] {
			std::scoped_lock l(g_canoTrava);
			if (!(Liga() && canal::Manda(g_ida, { canal::kAjustes, 0, AjustesDoPrograma(), {} }) && canal::Manda(g_ida, { canal::kMicrofone, id, "2", extra }))) {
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
		if (const bool speaking = GetTickCount64() < g_ocupado + 400; id && speaking != covered) {
			covered = speaking;
			std::scoped_lock l(g_canoTrava);
			if (g_ida != INVALID_HANDLE_VALUE) {
				canal::Manda(g_ida, { canal::kMicrofone, id, speaking ? "-" : "+", {} });
			}
		}
	}

	// A sentence heard by the open microphone, on the main thread.
	void HeardOpenly(std::string a_text)
	{
		const auto who = g_openMic && !TelaAberta() ? Reachable() : std::vector<int>{};
		if (who.empty()) {
			return;
		}
		std::vector<std::string> names;
		for (const int i : who) {
			names.push_back(g_todos[static_cast<std::size_t>(i)].c.nome);
		}
		const int named = called::Who(a_text, names);
		if (named < 0 && !g_hearEverything) {
			return;
		}
		const int i = who[static_cast<std::size_t>(std::max(named, 0))];
		const auto& t = g_todos[static_cast<std::size_t>(i)];
		if (named >= 0 && called::OnlyTheName(a_text, t.c.nome)) {  // "Hey, Curie": now say the rest
			AbreCaixa(g_aj, t.forma);
			Caixa::jaOuve = true;
			return;
		}
		// Two sentences with a pause between them are one line, when the first has no answer yet.
		static std::string last;
		static std::uint32_t lastTurn = 0;
		if (g_espera && lastTurn && lastTurn == g_vez && g_quem == i) {
			a_text = last + " " + a_text;
		}
		last = a_text;
		Avisa(g_aj, ("You: " + (a_text.size() > 90 ? a_text.substr(0, 90) + "..." : a_text)).c_str());
		Corpo::Veste(Ator(i));
		g_vestido = i;
		mundo::GuardaOlhar(Ator(i), RE::PlayerCharacter::GetSingleton());
		SayTo(i, std::move(a_text), true);
		lastTurn = g_vez;
		WakeVoice(t.c.id, false);
	}

	// ------------------------------------------------------------ fila das falas (fio proprio, nunca segura o jogo)
	void Fila()
	{
		static std::uint32_t vaga = 0;
		std::uint32_t olhou = 0;  // a ultima resposta que ja comecou com uma olhada
		// A fala que comecou antes de estar inteira.
		struct
		{
			std::shared_ptr<corrente::Fala> f;
			std::uint32_t id{ 0 };
			std::uint64_t comecou{ 0 };
			std::string texto;
			bool acertou{ false };
		} toca;
		const auto termina = [&](std::uint16_t a_ms, std::uint64_t a_legenda) {
			const auto agora = GetTickCount64();
			g_ocupado = agora + a_ms;
			g_legenda = g_legenda ? agora + a_legenda : 0;
			OnGameThread([f = std::exchange(toca.f, nullptr), a_ms] {
				som::Termina(f, a_ms);
				g_encontro.Falou(0);
				if (const auto a = AtorMesmo(g_quem); a && a->currentProcess) {
					reinterpret_cast<void (*)(void*, float)>(RVA(0xE3B360))(a->currentProcess, 0.0F);
				}
			});
		};
		for (;;) {
			Sleep(20);
			const auto ui = RE::UI::GetSingleton();
			if (!g_emJogo || !ui) {
				continue;
			}
			if (ui->menuMode) {  // partida pausada: o som tambem para, entao o relogio espera junto
				g_ocupado = g_ocupado ? g_ocupado + 20 : 0;
				g_legenda = g_legenda ? g_legenda + 20 : 0;
				g_encontro.Pausa(20);
				toca.comecou += 20;
				std::scoped_lock l(g_agendaTrava);
				for (auto& m : g_agenda) {
					m.quando += 20;
				}
				continue;
			}
			const auto agora = GetTickCount64();
			{
				std::scoped_lock l(g_agendaTrava);
				std::erase_if(g_agenda, [&](const Marcado& m) {
					if (m.id != g_vez && !m.oque.starts_with("step ")) {
						return true;  // o jogador ja falou outra coisa
					}
					if (agora < m.quando) {
						return false;
					}
					OnGameThread([id = m.id, t = m.oque] { Gesto(id, t); });
					return true;
				});
			}
			if (toca.f) {
				auto& f = *toca.f;
				const bool parou = !f.viva && agora - toca.comecou > 2500;
				if (toca.id != g_vez && !f.fim) {  // o jogador ja disse outra coisa, e o resto nao vem
					termina(150, 200);
				} else if (f.naoDa || parou) {
					// O jogo abriu o som de outro jeito: toca so o comeco. O que faltou sai como uma fala comum, e as proximas vem inteiras.
					g_semPedacos = true;
					if (f.fim) {
						logger::warn("fala aos poucos: o som nao aceitou o resto ({}); volto para a frase inteira", f.naoDa ? "aberto de outro jeito" : "parado");
						Pronta r{ toca.id, toca.texto, {}, 0 };
						{
							std::scoped_lock l(f.trava);
							r.som = { f.taxa, { f.som.begin() + static_cast<std::ptrdiff_t>(f.lido), f.som.end() } };
							f.lido = f.som.size();
						}
						r.pronto = true;
						if (r.som.Segundos() > 0.2F && r.id == g_vez) {
							std::scoped_lock l(g_filaTrava);
							g_fila.push_front(std::move(r));
						}
						termina(60, 400);
					} else {
						g_ocupado = agora + 200;
					}
				} else if (f.Acabou() || agora - toca.comecou > 60000) {
					logger::info("fala aos poucos: {:.1f} s, faltou som {} vezes ({:.2f} s)", f.Segundos(), f.vezes, static_cast<float>(f.faltou) / static_cast<float>(f.taxa));
					termina(40, 400);
				} else {
					g_ocupado = agora + 200;
					g_legenda = g_legenda ? agora + 1000 : 0;
					if (f.fim && f.viva && !toca.acertou) {  // agora se sabe quanto ela dura: os gestos que faltam vao para a hora certa
						toca.acertou = true;
						float total = 0, foi = 0;
						{
							std::scoped_lock l(f.trava);
							total = static_cast<float>(f.som.size() + f.faltou) / static_cast<float>(f.taxa);
							foi = static_cast<float>(f.cursor) / static_cast<float>(f.taxa);
						}
						std::scoped_lock l(g_agendaTrava);
						for (auto& m : g_agenda) {
							if (m.id == toca.id && m.onde >= 0) {
								m.quando = agora + static_cast<std::uint64_t>(std::max(0.0F, m.onde * total - foi) * 1000.0F);
							}
						}
						OnGameThread([falta = std::max(0.1F, total - foi)] {
							if (const auto a = AtorMesmo(g_quem); a && a->currentProcess) {
								reinterpret_cast<void (*)(void*, float)>(RVA(0xE3B360))(a->currentProcess, falta);
							}
						});
					}
				}
			}
			if (g_rosto && agora > g_ocupado + 2500) {
				g_rosto = false;
				OnGameThread([] {
					if (const auto a = AtorMesmo(g_quem); PorPerto(a)) {
						Corpo::Rosto(a, {});
					}
				});
			}
			if (static std::uint64_t passo = 0; g_encontro.Ativo() && agora - passo >= 200) {
				passo = agora;
				OnGameThread([] { g_encontro.Passo(RE::PlayerCharacter::GetSingleton()); });
			}
			if (static std::uint64_t olhei = 0; agora - olhei >= 250) {
				olhei = agora;
				OnGameThread([] {
					Encarou();
					Gostou();
					maos::Passo(RE::PlayerCharacter::GetSingleton());
					Anda();
					Acontece();
				});
			}
			if (const auto l = g_legenda.load(); l && agora >= l) {
				g_legenda = 0;
				OnGameThread(EscondeLegenda);
			}
			if (agora < g_ocupado + 120) {
				continue;
			}
			Pronta p;
			{
				std::scoped_lock l(g_filaTrava);
				if (g_fila.empty()) {
					continue;
				}
				if (auto& u = g_fila.front(); !u.desde || (u.vem && !u.vem->fim)) {  // o prazo so conta depois que a voz chegou toda
					g_fila.front().desde = agora;
				}
				p = g_fila.front();
				if (p.texto.empty()) {  // so gestos, depois da ultima palavra
					g_fila.pop_front();
				}
			}
			const auto marca = [&](float a_seg) {
				const auto ja = GetTickCount64();
				std::scoped_lock l(g_agendaTrava);
				const bool olhar = std::any_of(p.gestos.begin(), p.gestos.end(), [](const auto& g) { return g.first.starts_with("look ") && g.second < 0.3F; });
				if (std::exchange(olhou, p.id) != p.id && !olhar) {
					g_agenda.push_back({ ja + 150, p.id, "glance" });
				}
				for (const auto& [t, onde] : p.gestos) {
					g_agenda.push_back({ ja + static_cast<std::uint64_t>(onde * a_seg * 1000.0F), p.id, t, onde });
				}
			};
			if (p.texto.empty()) {
				marca(0.0F);
				continue;
			}
			std::string arquivo;
			float seg = std::clamp(static_cast<float>(p.texto.size()) / 14.0F, 1.5F, 12.0F);
			bool aosPoucos = false;
			float total = 0;
			if (p.vem) {
				const bool inteira = p.vem->fim;
				{
					std::scoped_lock l(g_ritmoTrava, p.vem->trava);
					const float tem = p.vem->Segundos();
					if (!inteira && (g_semPedacos || !g_pedacos || !g_ritmo.Pode(p.texto.size(), tem))) {
						continue;  // junta mais um pouco
					}
					p.som = { p.vem->taxa, p.vem->som };
					aosPoucos = !inteira;
					total = std::max(tem + 0.5F, g_ritmo.Total(p.texto.size()));
					if (aosPoucos) {
						p.vem->lido = p.vem->escrito = p.som.amostras.size();
						p.vem->cabe = std::max(corrente::Cabe(p.texto.size(), p.som.taxa), p.som.amostras.size() + p.som.taxa * 5);
						p.som.amostras.resize(p.vem->cabe);
					}
				}
				p.pronto = true;
			}
			if (!p.som.amostras.empty()) {
				if (!p.pronto) {
					util::Pausas(p.som, g_aj.pausas);
					util::Volume(p.som, g_aj.volume);
				}
				const auto nome = fmt::format(FMT_STRING("vaga{}.wav"), vaga++ % VAGAS);
				if (util::GravaWav(g_dados / "Sound" / "Voice" / MOD / nome, p.som)) {
					arquivo = fmt::format(FMT_STRING("Voice\\{}\\{}"), MOD, nome);
					seg = aosPoucos ? total : p.som.Segundos();
				} else {
					logger::warn("nao consegui gravar {}", nome);
				}
			}
			g_resposta = 0;
			OnGameThread([aj = g_aj, id = p.id, arquivo, texto = p.texto, seg, vem = aosPoucos && !arquivo.empty() ? p.vem : nullptr] { Fala(aj, id, arquivo, texto, seg, vem); });
			for (int i = 0; i < 250 && !g_resposta; ++i) {
				Sleep(10);
			}
			if (g_resposta == 1) {
				if (aosPoucos && !arquivo.empty()) {
					toca = { p.vem, p.id, GetTickCount64(), p.texto, false };
					logger::info("fala aos poucos: comecou {} ms depois do primeiro pedaco", GetTickCount64() - p.vem->desde);
				}
				marca(seg);
			}
			const bool tira = g_resposta == 1 || g_resposta == 3 || agora - p.desde > 15000;
			if (tira) {
				std::scoped_lock l(g_filaTrava);
				if (!g_fila.empty() && g_fila.front().id == p.id && g_fila.front().texto == p.texto) {
					g_fila.pop_front();
				}
			} else {
				Sleep(250);
			}
		}
	}

	// ------------------------------------------------------------ controle
	using getstate_t = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
	getstate_t g_getState = nullptr;

	// Com a caixa aberta o controle e so dela: A envia, B sai, X fala enquanto apertado. Vale ao soltar, como no teclado,
	// e so o que foi apertado com ela ja aberta.
	bool NaCaixa(DWORD a_n, XINPUT_STATE& a_s)
	{
		struct Estado
		{
			bool aberta{ false };
			std::uint16_t antes{ 0 }, dentro{ 0 };
		};
		static Estado todos[XUSER_MAX_COUNT];
		auto& e = todos[a_n];
		const std::uint16_t b = a_s.Gamepad.wButtons;
		if (!Caixa::aberta || Caixa::Livre()) {
			// O que ficou apertado ao fechar nao sobra para o jogo.
			e.dentro &= b;
			if (e.dentro) {
				a_s.Gamepad.wButtons &= ~e.dentro;
				a_s.dwPacketNumber += 0x20000000;
			}
			e.aberta = false;
			return false;
		}
		if (!e.aberta) {
			e = { true, b, 0 };
		}
		const std::uint16_t desceu = b & ~e.antes, subiu = static_cast<std::uint16_t>(~b & e.antes) & e.dentro;
		e.dentro = (e.dentro | desceu) & (b | subiu);
		std::uint32_t p = 0;
		p |= desceu & XINPUT_GAMEPAD_X ? Caixa::kFalando : 0;
		p |= subiu & XINPUT_GAMEPAD_X ? Caixa::kCalou : 0;
		p |= subiu & XINPUT_GAMEPAD_A ? Caixa::kManda : 0;
		p |= subiu & XINPUT_GAMEPAD_B ? Caixa::kSai : 0;
		e.dentro &= b;
		e.antes = b;
		if (p) {
			Caixa::botoes |= p;
		}
		a_s.Gamepad = {};
		a_s.dwPacketNumber += 0x20000000;
		return true;
	}

	// Nada que o A va ativar: nem na mira, nem escolhido por um mod de selecao, nem numa tela que usa o A.
	bool NadaMarcado()
	{
		const auto ui = RE::UI::GetSingleton();
		return ui && !Opcao::Alvo() && !ui->GetMenuOpen("DialogueMenu") && !ui->GetMenuOpen("WorkshopMenu") && !ui->GetMenuOpen("VATSMenu") && !ui->GetMenuOpen("MultiActivateMenu") && !ui->GetMenuOpen("PipboyMenu");
	}

	DWORD WINAPI GetState(DWORD a_n, XINPUT_STATE* a_s)
	{
		static Atalho atalhos[XUSER_MAX_COUNT];
		const auto r = g_getState(a_n, a_s);
		if (r == ERROR_SUCCESS && a_s && a_n < XUSER_MAX_COUNT) {
			Caixa::controle = GetTickCount64();
			if (NaCaixa(a_n, *a_s)) {
				return r;
			}
			// Com um menu aberto o jogo recebe tudo como sempre.
			const auto ui = RE::UI::GetSingleton();
			const std::uint16_t par = ui && ui->menuMode == 0 ? g_par.load() : std::uint16_t{ 0 };
			bool disparo = false;
			const auto& g = a_s->Gamepad;
			const bool livre = par == Atalho::DUPLO ? !(g.wButtons & Atalho::A) || NadaMarcado() : std::abs(int(g.sThumbLX)) < 10000 && std::abs(int(g.sThumbLY)) < 10000 && g.bLeftTrigger < XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
			const auto antes = a_s->Gamepad.wButtons;
			a_s->Gamepad.wButtons = atalhos[a_n].Passa(antes, par, GetTickCount64(), disparo, livre);
			if (a_s->Gamepad.wButtons != antes) {
				a_s->dwPacketNumber += 0x40000000;  // o que o jogo ve mudou
			}
			if (disparo) {
				g_doControle = true;
			}
		}
		return r;
	}

	// XINPUT1_3.dll, ordinal 2 (XInputGetState), na tabela de importacao do jogo.
	bool LigaControle()
	{
		const auto vaga = reinterpret_cast<getstate_t*>(RVA(0x2C183E8));
		const auto atual = *vaga;
		MEMORY_BASIC_INFORMATION m{};
		if (!atual || !VirtualQuery(reinterpret_cast<const void*>(atual), &m, sizeof(m)) || !(m.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) {
			return false;
		}
		g_getState = atual;
		const auto novo = reinterpret_cast<std::uintptr_t>(&GetState);
		REL::safe_write(reinterpret_cast<std::uintptr_t>(vaga), &novo, sizeof(novo));
		return true;
	}

	bool JanelaDoJogo()
	{
		DWORD p = 0;
		GetWindowThreadProcessId(GetForegroundWindow(), &p);
		return p == GetCurrentProcessId();
	}

	void Vigia()
	{
		bool antes = false;
		for (std::uint32_t n = 0;; ++n) {
			Sleep(20);
			CoverEars();
			if (n % 25 == 0 && (g_openMic || ((g_answerToName || g_hearEverything) && g_emJogo))) {
				OnGameThread(KeepMicrophone);
			}
			if (n % 50 == 0) {
				LeAjustes();
				if (static std::atomic<bool> posta{ false }; g_emJogo && !posta) {
					OnGameThread([] {
						if (!posta && Opcao::Liga()) {
							posta = true;
							logger::info("opcao de falar: ligada");
						}
					});
				}
			}
			if (const auto ui = RE::UI::GetSingleton(); g_escolhido && ui && !ui->menuMode) {
				OnGameThread([aj = g_aj, f = g_escolhido.exchange(0)] { AbreCaixa(aj, f); });
			}
			const bool agora = (GetAsyncKeyState(g_aj.tecla) & 0x8000) != 0;
			// Ao soltar a tecla, para a letra dela nao cair dentro da caixa.
			const bool apertou = (!agora && antes) || g_doControle.exchange(false);
			antes = agora;
			if (apertou && g_aj.ativo && g_emJogo && JanelaDoJogo()) {
				OnGameThread([aj = g_aj] {
					if (Caixa::aberta && Caixa::simbolo) {
						Caixa::Termina();  // o mesmo atalho diz que acabou de falar
					} else {
						AbreCaixa(aj);
					}
				});
			}
		}
	}

	// ------------------------------------------------------------ botao "AI Key" do menu
	// A chave e colada na janela do programa e vai direto ao cofre do Windows: nunca entra no jogo nem no menu.
	// Uma janela do programa ao lado, por cima do jogo.
	void AbreJanela(const std::wstring& a_pedido)
	{
		const auto exe = Programa().wstring();
		auto linha = L"\"" + exe + L"\" " + a_pedido + L" /data \"" + Pessoal().wstring() + L"\"" + VozJunto();
		STARTUPINFOW si{};
		si.cb = sizeof(si);
		PROCESS_INFORMATION pi{};
		if (!CreateProcessW(exe.c_str(), linha.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
			logger::error("nao consegui abrir a janela (erro {})", GetLastError());
			return;
		}
		AllowSetForegroundWindow(pi.dwProcessId);
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
	}
	std::wstring Larga(const std::string& a_s) { return { a_s.begin(), a_s.end() }; }  // so enderecos, nomes e numeros

	// A janela do programa e uma so: chave, plano, conta e microfone sao secoes dela. Leva os ajustes de agora, e a cara de um terminal do jogo.
	void AbreSecao(const wchar_t* a_secao)
	{
		std::string so = "Window.title=Full AI Companions\nWindow.look=terminal\nWindow.color=18,255,21\nAccount.url="s + ENDERECO_DA_CONTA + "\nAccount.device=Fallout 4 Full AI Companions";
		std::istringstream f(AjustesDoPrograma());
		for (std::string l; std::getline(f, l);) {
			if ((l.starts_with("Microphone.") || l.starts_with("Model.") || l.starts_with("Voice.backend=")) && l.find('"') == std::string::npos) {
				so += "\n" + l;
			}
		}
		AbreJanela(L"/window "s + a_secao + L" /settings \"" + Larga(so) + L"\"");
	}
	class AbreChave : public RE::Scaleform::GFx::FunctionHandler
	{
	public:
		void Call(const Params&) override { AbreSecao(L"service"); }
	};
	class AbreMicrofone : public RE::Scaleform::GFx::FunctionHandler
	{
	public:
		void Call(const Params&) override { AbreSecao(L"microphone"); }
	};

	// Botao "Open Folder": Documentos\My Games\Fallout4\FullAICompanions, onde ficam as vozes e o motor.
	class AbrePasta : public RE::Scaleform::GFx::FunctionHandler
	{
	public:
		void Call(const Params&) override
		{
			std::thread([] {
				if (const auto p = Pessoal(); !p.empty()) {
					std::error_code ec;
					fs::create_directories(p / "voices", ec);
					ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
				}
			}).detach();
		}
	};

	int Inteiro(const RE::Scaleform::GFx::Value& a_v)  // a biblioteca so sabe ler o numero com virgula
	{
		static_assert(sizeof(a_v) == 0x20);
		return *reinterpret_cast<const int*>(reinterpret_cast<const char*>(&a_v) + 0x10);
	}

	// O MCM so esconde por um interruptor: este guarda se o servico de agora aceita temperatura. Le e escreve no proprio MCM, que ainda nao gravou o arquivo.
	class MudouServico : public RE::Scaleform::GFx::FunctionHandler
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
			q[1] = "iServico:Geral";
			if (!m->Invoke("root.mcm.GetModSettingInt", &n, q, 2)) {
				logger::warn("menu: nao li o servico");
				return;
			}
			q[1] = "sEndereco:Geral";
			m->Invoke("root.mcm.GetModSettingString", &e, q, 2);
			const int servico = n.IsNumber() ? static_cast<int>(n.GetNumber()) : n.IsInt() || n.IsUInt() ? Inteiro(n) : 0;
			const bool vale = util::AceitaTemperatura(servico, e.IsString() ? std::string(e.GetString()) : std::string());
			q[1] = "bTempVale:Geral";
			q[2] = vale;
			const bool ok = m->Invoke("root.mcm.SetModSettingBool", nullptr, q, 3);
			logger::info("menu: servico {}, temperatura {}{}", servico, vale ? "aparece" : "some", ok ? "" : " (nao consegui guardar)");
		}
	};

	bool F4SEAPI NoMenu(RE::Scaleform::GFx::Movie* a_filme, RE::Scaleform::GFx::Value* a_v)
	{
		const auto m = a_filme ? a_filme->asMovieRoot.get() : nullptr;
		if (m && a_v) {
			// vivem ate o jogo fechar
			static AbreChave* chave = new AbreChave;
			static AbrePasta* pasta = new AbrePasta;
			static AbreMicrofone* microfone = new AbreMicrofone;
			static MudouServico* mudou = new MudouServico;
			RE::Scaleform::GFx::Value a, b, c, d;
			m->CreateFunction(&a, chave);
			m->CreateFunction(&b, pasta);
			m->CreateFunction(&c, microfone);
			a_v->SetMember("OpenKeyWindow", a);
			a_v->SetMember("OpenFolder", b);
			a_v->SetMember("OpenMicrophone", c);
			m->CreateFunction(&d, mudou);
			a_v->SetMember("ServiceChanged", d);
		}
		return true;
	}

	// A caixa usa a cor que o jogador escolheu para a tela.
	void CorDaTela()
	{
		wchar_t docs[MAX_PATH]{};
		if (FAILED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, docs))) {
			return;
		}
		const auto ini = (fs::path(docs) / "My Games" / "Fallout4" / "Fallout4Prefs.ini").wstring();
		const auto le = [&](const wchar_t* k, UINT d) { return std::min<UINT>(GetPrivateProfileIntW(L"Interface", k, static_cast<int>(d), ini.c_str()), 255); };
		wchar_t forte[16]{};
		GetPrivateProfileStringW(L"MAIN", L"fHUDOpacity", L"1", forte, 16, ini.c_str());
		Caixa::forte = std::clamp(static_cast<float>(_wtof(forte)), 0.2F, 1.0F);
		Caixa::cor = (le(L"iHUDColorR", 26) << 16) | (le(L"iHUDColorG", 255) << 8) | le(L"iHUDColorB", 128);
	}

	void OnMessage(F4SE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) {
			return;
		}
		switch (a_msg->type) {
		case F4SE::MessagingInterface::kGameDataReady:
			{
				static std::once_flag uma;
				std::call_once(uma, [] {
					CorDaTela();
					CarregaCompanions();
					mundo::g_roboFechadura = Forma(0x8BF6, "DLCRobot.esm");  // DLC01_Ability_Lockpicking e _Hacking; 0 sem o DLC
					mundo::g_roboTerminal = Forma(0x8BF5, "DLCRobot.esm");
					{
						std::vector<std::string> nossos;
						for (int i = 0; i < VAGAS; ++i) {
							nossos.push_back(fmt::format(FMT_STRING("Sound\\Voice\\{}\\vaga{}.wav"), MOD, i));
						}
						g_semPedacos = !som::Instala(nossos);
						logger::info("fala aos poucos: {}", g_semPedacos ? "outro mod ja mexeu ali; a voz espera a frase inteira" : "pronta");
					}
					radio::Prepara(g_dados);
					Caixa::Registra();
					OpenMicrophoneMenu::Register();
					acontece::Liga();
					Opcao::serve = ServeOpcao;
					comentario::decide = Decide;
					comentario::pede = [](RE::Actor* a_a, comentario::Pedido a_p) {
						OnGameThread([i = Qual(a_a), p = std::move(a_p)] { Comenta(i, p); });
					};
					comentario::opiniao = TiraOpiniao;
					mundo::g_maos = maos::Diz;
					maos::solta = [] { g_encontro.Solta("vai cozinhar"); };
					maos::chama = [](RE::Actor* a_a) {
						g_encontro.Comeca(a_a);
						g_encontro.Vem();
					};
					comentario::repetido = [](const std::string& a_k) { if (fatos::Pegou(a_k)) { return true; } const auto g = fatos::JaConta(a_k); return g < fatos::GRUPOS && acontece::Quer(static_cast<fatos::Grupo>(g)); };
					comentario::anota = [](RE::Actor* a_a, comentario::Pedido a_p) {
						OnGameThread([i = Qual(a_a), t = std::move(a_p.nota)] {
							if (i < 0 || !g_emJogo) {
								return;
							}
							const auto onde = Onde(RE::PlayerCharacter::GetSingleton());
							std::scoped_lock l(g_memoriaTrava);
							const bool novo = g_ouvido[g_todos[static_cast<std::size_t>(i)].c.id].Anota(t, onde);
							logger::info("guardou para si: {}", novo ? "anotado" : "ja estava anotado");
						});
					};
					Opcao::aoEscolher = [](std::uint32_t a_f) { OnGameThread([aj = g_aj, a_f] { AbreCaixa(aj, a_f); }); };
					std::thread(Vigia).detach();
					std::thread(Fila).detach();
				});
				break;
			}
		case F4SE::MessagingInterface::kPreLoadGame:
			g_emJogo = false;
			CloseMicrophone();
			if (Caixa::aberta) {
				Caixa::Mostra(false);
			}
			g_ocupado = 0;
			g_escolhido = 0;
			g_legenda = 0;
			g_espera = 0;
			g_encontro.Esquece();
			maos::Esquece();
			g_rosto = false;
			{
				std::scoped_lock l(g_agendaTrava);
				g_agenda.clear();
			}
			mundo::g_lista.clear();
			mundo::g_feito.clear();
			g_rastro.clear();
			acontece::Esquece();
			g_fatos.clear();
			EsqueceTudo();
			Envia({ canal::kEsquece, ++g_vez, {}, {} });
			break;
		case F4SE::MessagingInterface::kNewGame:
			EsqueceTudo();
			acontece::Comeca();
			g_emJogo = true;
			PreparaVozes();
			break;
		case F4SE::MessagingInterface::kPostLoadGame:
			acontece::Comeca();
			g_emJogo = true;
			PreparaVozes();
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
	a_info->version = Version::MAJOR;
	return !a_f4se->IsEditor() && a_f4se->RuntimeVersion() == F4SE::RUNTIME_1_10_163;
}

extern "C" DLLEXPORT bool F4SEAPI F4SEPlugin_Load(const F4SE::LoadInterface* a_f4se)
{
	F4SE::Init(a_f4se);
	wchar_t exe[MAX_PATH]{};
	GetModuleFileNameW(nullptr, exe, MAX_PATH);
	g_dados = fs::path(exe).parent_path() / "Data";
	LigaDesvios();
	logger::info("controle: {}", LigaControle() ? "ligado" : "nao achei a leitura do controle");
	F4SE::GetMessagingInterface()->RegisterListener(OnMessage);
	if (const auto s = F4SE::GetSerializationInterface()) {
		const_cast<F4SE::SerializationInterface*>(s)->SetUniqueID('FAIC');  // a biblioteca esqueceu o const
		s->SetRevertCallback(AoLimpar);
		s->SetSaveCallback(AoSalvar);
		s->SetLoadCallback(AoCarregar);
	}
	if (const auto e = F4SE::GetScaleformInterface()) {
		e->Register(MOD, NoMenu);
	}
	logger::info("ligado");
	return true;
}
