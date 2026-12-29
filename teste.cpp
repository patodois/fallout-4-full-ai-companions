#define NOMINMAX
#include "src/corrente.h"
#include "src/receita.h"
#include "src/companion.h"
#include "src/edita.h"
#include "src/controle.h"
#include "src/fatos.h"
#include "src/util.h"
#include "src/gestos.h"
#include "src/jogo.h"
#include "src/xwm.h"
#include "src/musica.h"
#include "src/rastro.h"
#include "src/opiniao.h"
#include "src/arco.h"
#include "src/aponta.h"
#include "src/called.h"
#include <cassert>
#include <cstdio>
#undef NDEBUG
#include <cassert>
namespace fs = std::filesystem;

int main(int c, char** v)
{
	{
		const std::vector<std::string> n{ "Codsworth", "Curie" };
		assert(called::Who("Come here, Curie!", n) == 1 && called::Who("Curie, ask Codsworth.", n) == 1 && called::Who("Codsworth's hat", n) == 0 && called::Who("Curiel, wait", n) == -1 && called::Who("", n) == -1);
		assert(called::OnlyTheName("Hey, Curie.", "Curie") && called::OnlyTheName("Curie?", "Curie") && !called::OnlyTheName("Curie, wait.", "Curie") && !called::OnlyTheName("Hey.", "Curie"));
	}
	if (c == 5 && std::string_view(v[1]) == "/ola") {  // para a prova: escreve a apresentacao e a lista de acoes como o plugin as manda
		const auto o = jogo::Ola();
		std::ofstream(v[2], std::ios::binary) << o.texto << '\n' << o.extra;
		std::ofstream(v[3], std::ios::binary) << jogo::Acoes(v[4][0] == '1', v[4][1] == '1', v[4][2] == '1') << '\n' << jogo::NOTAS_DAS_ACOES;
		return 0;
	}
	if (c == 4 && std::string_view(v[1]) == "/wav") {  // idem: a gravacao do jogo como o programa a recebe
		const auto w = xwm::Le(*util::Le(v[2]));
		std::ofstream(v[3], std::ios::binary) << (w.amostras.empty() ? std::string{} : util::FazWav(w));
		return 0;
	}
	if (c == 7 && std::string_view(v[1]) == "/voz") {  // idem: receita, pastas com o som de cada voz, pasta com os textos, destino
		Receita r; const auto erro = Receita::Le(*util::Le(v[2]), "Fallout4.esm", r); std::map<std::string, Receita::Fala> f; int n = 0;
		if (!erro.empty() || !r.Falta(v[6])) { std::printf("%s\n", erro.empty() ? "nada a fazer" : erro.c_str()); return 1; }
		const fs::path nova = std::string(v[6]) + ".part"; const std::string pastas[]{ v[3], v[4] };
		for (std::size_t i = 0; i < r.vozes.size(); ++i) {
			f.clear();
			n += r.Grava(i ? nova / Receita::Minuscula(r.vozes[i]) : nova, [&](const Receita::Linha& l) {
				char x[24]; std::snprintf(x, sizeof(x), "%08x_%d", l.ref, l.numero); auto& y = f[x];
				if (y.dito.empty()) { y = { xwm::Le(util::Le(fs::path(pastas[i]) / (std::string(x) + ".xwm")).value_or("")), Receita::Texto(util::Le(fs::path(v[5]) / (std::string(x) + ".txt")).value_or("")) }; Receita::Ganho(y.som); }
				return &y; });
		}
		std::printf("%d ocasioes, %s\n", n, Receita::Troca(nova, v[6], r.marca) && !r.Falta(v[6]) ? "ok" : "NAO");
		return 0;
	}
	{	// a voz tirada do jogo: a receita, os caminhos e quem fica com a pasta
		Receita r; const auto ler = [&](const char* t) { return Receita::Le(t, "A.esp", r); };
		assert(ler("; x\n\nvoices = NPCFCurie , RobotCurie\nCalm = 1A9707_1, 10F0F4_2,1A96F8\nsad=1_3\r\n").empty());
		assert(r.arquivo == "A.esp" && r.vozes.size() == 2 && r.ocasioes.size() == 2 && r.ocasioes[0].nome == "calm" && r.ocasioes[0].linhas.size() == 3);
		assert((r.ocasioes[0].linhas[1] == Receita::Linha{ 0x10F0F4, 2 }) && r.ocasioes[0].linhas[2].numero == 1 && r.ocasioes[1].linhas[0].numero == 3);
		const auto antes = r.marca; assert(ler("calm=1A9707_1").empty() && r.marca != antes && r.marca.size() == 16);
		assert(ler("plugin=B.esl\ncalm=1").empty() && r.arquivo == "B.esl");
		for (const char* t : { "", "sad=1_1", "calm=", "calm=zz_1", "calm=1_0", "calm=1,2,3,4", "calm=1_1x", "calm=1\n../x=1", "calm=1\nvoices=..\\x", "calm=1\nplugin=..\\x.esp", "calm=1\ntone=1 2 3", "calm=1\nx" }) assert(!ler(t).empty());
		const std::string p = "Data\\Sound\\Voice\\Fallout4.esm\\NPCFCurie\\001A9707_2.xwm";
		assert(Receita::Numero(p) == 2 && Receita::NaVoz(p, "RobotCurie") == "Data\\Sound\\Voice\\Fallout4.esm\\RobotCurie\\001A9707_2.xwm" && Receita::NaVoz(p, "") == p && Receita::NaVoz("x.xwm", "Y") == "x.xwm");
		assert(Receita::Caminho("Fallout4.esm", "NPCFCurie", { 0x1A9707, 2 }) == p && Receita::Caminho("A", "", { 1, 1 }).empty() && Receita::Texto(" a \n b  ") == "a b");
		const auto d = fs::temp_directory_path() / "fac-teste-voz"; fs::remove_all(d);
		assert(ler("tone=" "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1\ncalm=1_1,2_1,3_1\nsad=2_1,1_1").empty() && r.Falta(d / "a"));
		Receita::Fala boa{ { 1000, std::vector<std::int16_t>(2000, 100) }, "oi" }, curta{ { 1000, std::vector<std::int16_t>(10, 100) }, "oi" }; Receita::Ganho(boa.som); assert(boa.som.amostras[0] > 26000 && boa.som.amostras[0] < 26300);
		const auto faz = [&](std::uint32_t ruim) { return r.Grava(d / "n", [&](const Receita::Linha& l) { return l.ref == ruim ? &curta : &boa; }); };
		assert(faz(2) == 2 && fs::exists(d / "n/calm.2.wav") && !fs::exists(d / "n/calm.3.wav") && fs::exists(d / "n/sad.wav") && !fs::exists(d / "n/sad.2.wav") && *util::Le(d / "n/calm.txt") == "oi" && fs::exists(d / "n/tone.txt"));
		assert(Receita::Troca(d / "n", d / "a", r.marca) && !fs::exists(d / "n") && !r.Falta(d / "a") && util::Le(d / "a/from-your-game.txt")->find(r.marca) != std::string::npos);
		auto outra = r; outra.marca = "outra"; assert(outra.Falta(d / "a"));  // a receita mudou: refaz por cima, sem apagar o que nao e nosso
		std::ofstream(d / "a/meu.txt") << "x"; assert(faz(9) == 2 && Receita::Troca(d / "n", d / "a", "outra") && !outra.Falta(d / "a") && fs::exists(d / "a/meu.txt") && fs::exists(d / "a/calm.3.wav") && !fs::exists(d / "n"));
		fs::remove(d / "a/from-your-game.txt"); assert(!r.Falta(d / "a"));  // sem o bilhete a pasta e do jogador
		assert(ler("calm=5_1").empty() && r.Grava(d / "z", [&](const Receita::Linha&) { return &curta; }) == 0); fs::remove_all(d);
		for (const char* q : { "codsworth", "curie" }) { const auto t = util::Le(fs::path("../pacote/F4SE/Plugins/FullAICompanions/companions") / q / "voice.txt"); assert(t && ler(t->c_str()).empty() && r.ocasioes.size() == 10); for (const auto& o : r.ocasioes) assert(o.linhas.size() == 3); }
	}
	{
		using namespace aponta;
		// Tres copos na mesa a 3 m, um sofa grande atras, e uma parede onde a vista bate a 4 m.
		Raio r{ { 0, 0, 120 }, { 0, 1, 0 }, 280, true };
		const std::vector<Coisa> c{ { { -30, 210, 118 }, 6 }, { { 1, 210, 118 }, 6 }, { { 35, 210, 118 }, 6 }, { { 20, 260, 90 }, 90 }, { { 0, 900, 120 }, 40 }, { { 0, -200, 120 }, 40 } };
		assert(Qual(r, c) == 1);
		r.rumo = { 0.1625F, 0.9867F, 0 };
		assert(Qual(r, c) == 2);
		r.rumo = { 0, 0, 1 };
		assert(Qual(r, c) == -1);  // para o ceu
		r.rumo = { 0, 1, 0 };
		assert(Qual(r, { c[4] }) == -1 && Qual(r, { c[5] }) == -1);  // atras da parede; as costas
		r.ate = 10000;
		assert(Qual(r, { c[4] }) == 0);
		const auto v = Vizinhas(c[1].meio, c, 1, 2, 350);
		assert(v.size() == 2 && v[0].first == 0 && v[1].first == 2 && std::abs(v[0].second - 31) < 0.1F);
		Dito d;
		d.n = 2, d.em = "Glass", d.ponto = " (0,3,2)", d.vizinhas = { { 1, 0.44F }, { 3, 0.5F } };
		assert(Texto(d).starts_with(" The player is looking at 2 (Glass), at (0,3,2); closest to that spot: 1 (0.4 m), 3 (0.5 m)."));
		d.antes = 2;
		assert(Texto(d).find("began") == std::string::npos);
		d.antes = 3;
		assert(Texto(d).find("When they began to speak they were looking at 3.") != std::string::npos);
		assert(Texto({ .nele = true, .ponto = " (1,1,1)" }).starts_with(" The player is looking at you. "));
		assert(Texto({ .perto = false, .ponto = " (1,1,1)", .rumo = "north, upwards" }).starts_with(" The player is looking far away, to the north, upwards. "));
		assert(Texto({ .escondido = true, .em = "Raider", .ponto = " (1,1,1)" }).find("Raider") == std::string::npos);
		assert(Texto({ .em = "Sofa", .ponto = " (1,1,1)" }).starts_with(" The player is looking at something that is not on the list: Sofa, at (1,1,1). "));
	}
	{
		using namespace gosto;
		assert(Grau(35) == 2 && Grau(15) == 1 && Grau(0) == 0 && Grau(-15) == -1 && Grau(-35) == -2);
		const std::map<std::string, std::string> o{ { "cat_event_picklock_topic", "a" }, { "cat_eatcorpse", "b" }, { "cat__event_donateitem_topic", "c" }, { "cat__customevent_mean_topic", "d" }, { "ca__customevent_minsettlementhelp", "e" }, { "something said or done", "f" } };
		const auto f = [&](const char* k) { return Frase(k, [&](const std::string& x) { const auto i = o.find(x); return i == o.end() ? std::string{} : i->second; }); };
		assert(f("ca_event_picklock") == "a" && f("ca_event_eatcorpse") == "b" && f("ca_event_donateitem") == "c" && f("ca__customevent_mean") == "d" && f("ca__customevent_minsettlementhelp") == "e" && f("ca_customevent_codsworthlikes") == "f" && f("ca_event_xxx").empty() && f("outra").empty());
	}
	{
		for (const float d : { 300.0F, 900.0F, 1500.0F }) for (const float z : { -300.0F, 0.0F, 200.0F }) for (const bool alto : { false, true }) {
			const auto x = arco::Angulo(d, z, 1200, 686, alto);
			assert(!x || std::abs(arco::Altura(d, *x, 1200, 686) - z) < 1.5F);  // o arco passa pelo alvo
			assert(d > 1000 || x);
		}
		assert(*arco::Angulo(900, 0, 1200, 686, true) > *arco::Angulo(900, 0, 1200, 686, false) && !arco::Angulo(3000, 0, 1200, 686, false) && !arco::Angulo(900, 0, 1200, 0, false) && !arco::Angulo(0, 0, 1200, 686, false));
		const std::vector<std::string> n{ "Stimpak", "Diluted Stimpak", "Rad-X", "RadAway", "Fragmentation Grenade", "Nuka-Cola" };
		assert(arco::Qual(n, "Stimpak") == 0 && arco::Qual(n, "a stimpak") == 0 && arco::Qual(n, "stimpaks") == 0 && arco::Qual(n, "diluted stimpak") == 1 && arco::Qual(n, "rad x") == 2 && arco::Qual(n, "radaway") == 3 && arco::Qual(n, "grenade") == 4 && arco::Qual(n, "nuka cola") == 5);
		assert(arco::Qual(n, "") == -1 && arco::Qual(n, "Jet") == -1 && arco::Qual({}, "Jet") == -1);
	}
	util::Wav w{ 24000, std::vector<std::int16_t>(24000, 20000) };
	util::Volume(w, 2.0F);
	assert(w.amostras[5] == 32767);
	util::Volume(w, 0.5F);
	assert(w.amostras[5] == 16383);
	assert(util::GravaWav("t.wav", w));
	auto b = *util::Le("t.wav"); assert(b == util::FazWav(w)); { const util::Wav k{ 44100, { 1, -2, 3 } }; const auto z = util::LeWav(util::FazWav(k)); assert(z && z->taxa == 44100 && z->amostras == k.amostras); assert(!util::LeWav("")); }
	{
		// voz 0,5 s, silencio 1 s, voz 0,5 s, silencio 0,1 s, estalo de 46 ms
		constexpr std::uint32_t T = 44100;
		const auto faz = [&](bool estalo) { util::Wav p{ T, {} }; for (std::uint32_t i = 0; i < T * 21 / 10 + T * 46 / 1000; ++i) { const bool v = i < T / 2 || (i >= T * 3 / 2 && i < T * 2) || (estalo && i >= T * 21 / 10); p.amostras.push_back(static_cast<std::int16_t>(v ? (i % 100 < 50 ? 8000 : -8000) : i % 3)); } return p; };
		auto p = faz(true); util::Pausas(p, 1.0F); assert(std::abs(p.Segundos() - 2.1F) < 0.001F);   // so o estalo sai
		auto s = faz(false); const auto igual = s.amostras; util::Pausas(s, 1.0F); assert(s.amostras == igual);
		auto m = faz(true); util::Pausas(m, 0.35F); assert(std::abs(m.Segundos() - (2.1F - 0.85F * 0.65F)) < 0.03F);
		std::size_t alto = 0; for (const auto a : m.amostras) alto += std::abs(a) > 4000; assert(alto + 400 > T && alto <= T);  // a voz fica inteira
		auto z = faz(true); util::Pausas(z, 0.0F); assert(z.Segundos() < m.Segundos() && z.Segundos() > 1.1F);
		util::Wav vazio{ T, {} }, curto{ T, std::vector<std::int16_t>(2000, 9) }, mudo{ T, std::vector<std::int16_t>(T, 0) }; util::Pausas(vazio, 0.3F); util::Pausas(curto, 0.3F); util::Pausas(mudo, 0.3F); assert(curto.amostras.size() == 2000);
	}
	{	// aos pedacos: as mesmas pausas que a fala inteira, venha o som como vier
		constexpr std::uint32_t T = 44100;
		std::vector<std::int16_t> x;
		for (std::uint32_t i = 0; i < T * 4 + T * 46 / 1000; ++i) { const double s = double(i) / T; const bool v = (s > 0.2 && s < 1) || (s > 1.1 && s < 1.6) || (s > 2.6 && s < 3.5) || s >= 4; x.push_back(static_cast<std::int16_t>(v ? (i % 100 < 50 ? 8000 : -8000) : i % 3)); }
		for (const float f : { 0.0F, 0.35F, 1.0F }) {
			util::Wav certo{ T, x }; util::Pausas(certo, f);
			for (const std::size_t n : { std::size_t(500), std::size_t(22050), x.size() }) {
				corrente::Pausas c(T, f); std::vector<std::int16_t> y;
				for (std::size_t i = 0; i < x.size(); i += n) { const auto ate = std::min(x.size(), i + n); const auto z = c.Mais({ x.begin() + std::ptrdiff_t(i), x.begin() + std::ptrdiff_t(ate) }, false); y.insert(y.end(), z.begin(), z.end()); }
				const auto z = c.Mais({}, true); y.insert(y.end(), z.begin(), z.end());
				assert(std::abs(double(y.size()) - double(certo.amostras.size())) < T * 0.03);
				std::size_t a = 0, b = 0; for (const auto v : y) a += std::abs(v) > 4000; for (const auto v : certo.amostras) b += std::abs(v) > 4000; assert(a + 900 > b && a < b + 900);
			}
		}
		corrente::Pausas nada(T, 0.3F); assert(nada.Mais({}, false).empty() && nada.Mais({}, true).empty());
		// o jogo tocando: chega em dia, ou atrasado; nunca escreve atras do que ja tocou, e nada da voz se perde
		for (const double demora : { 0.7, 0.98, 1.5 }) {
			std::vector<std::int16_t> voz(T * 5); for (std::size_t i = 0; i < voz.size(); ++i) voz[i] = static_cast<std::int16_t>(1000 + i / 100);
			corrente::Ritmo r; r.demora = static_cast<float>(demora); r.porLetra = 0.05F;
			corrente::Fala f; f.taxa = T; std::size_t chegou = 0; double agora = 0;
			while (chegou < voz.size() && !r.Pode(100, f.Segundos())) { agora += 0.5 * demora; chegou = std::min(voz.size(), chegou + T / 2); f.som.assign(voz.begin(), voz.begin() + std::ptrdiff_t(chegou)); }
			const double comeco = agora; std::vector<std::int16_t> mem(corrente::Cabe(100, T)), saiu;
			std::copy(f.som.begin(), f.som.end(), mem.begin()); f.lido = f.escrito = f.som.size();
			double proximo = agora + 0.5 * demora;
			for (; !f.Acabou(); agora += 0.01) {
				if (chegou < voz.size() && agora >= proximo) { proximo += 0.5 * demora; chegou = std::min(voz.size(), chegou + T / 2); f.som.assign(voz.begin(), voz.begin() + std::ptrdiff_t(chegou)); f.fim = chegou == voz.size(); }
				const auto t = static_cast<std::size_t>((agora - comeco) * T); assert(t < mem.size());
				while (saiu.size() < t) saiu.push_back(mem[saiu.size()]);
				const auto antes = mem; f.Enche(mem.data(), mem.size(), t);
				assert(std::equal(mem.begin(), mem.begin() + std::ptrdiff_t(t), antes.begin()));
			}
			assert(f.lido == voz.size() && f.vezes == 0 && f.faltou == 0 && comeco < 5 * demora);
			assert(std::equal(voz.begin(), voz.begin() + std::ptrdiff_t(T * 9 / 2), saiu.begin()));
		}
		{	// o motor para no meio: some de leve, espera juntar e volta de onde parou
			corrente::Fala f; f.taxa = T; f.som.assign(T, 5000); std::vector<std::int16_t> mem(T * 6); std::copy(f.som.begin(), f.som.end(), mem.begin()); f.lido = f.escrito = T;
			for (std::size_t t = 0; t < T * 2; t += T / 100) f.Enche(mem.data(), mem.size(), t);
			assert(mem[T - 1] < 100 && mem[T - 400] == 5000 && f.vezes == 0);
			f.som.resize(T + T / 10, 5000); f.Enche(mem.data(), mem.size(), T * 2); assert(f.lido == T);
			f.som.resize(T * 2, 5000); f.Enche(mem.data(), mem.size(), T * 2); assert(f.lido == T * 2 && f.vezes == 1 && f.escrito == T * 3 + T * 6 / 100 && mem[T * 2 + T * 6 / 100] == 0 && mem[f.escrito - 1] == 5000);
			assert(!f.Acabou()); f.fim = true; f.cursor = static_cast<std::uint32_t>(f.escrito); assert(f.Acabou());
			f.som.resize(T * 9, 5000); f.Enche(mem.data(), mem.size(), T * 3); assert(f.escrito == mem.size() && f.lido == T * 9 - (T * 7 - (T * 6 - (T * 3 + T * 6 / 100))));
			f.Enche(mem.data(), mem.size(), T * 4); assert(f.lido == f.som.size());
		}
		corrente::Ritmo r; assert(r.Pode(20, 0.8F) && !r.Pode(20, 0.5F)); r.demora = 2; assert(!r.Pode(200, 3)); r.Aprende(100, 5, 4, 2); assert(r.demora < 2 && r.porLetra < 0.06F); r.Aprende(3, 0, 0, 0);
	}
	{
		std::string p; std::map<std::string, std::uint32_t> m;
		assert(util::LeSave("nora-0a1b2c3d\ncodsworth=12\nold-one=7\n", p, m) && p == "nora-0a1b2c3d" && m.size() == 2 && m["codsworth"] == 12);
		for (const char* x : { "", "../fora\n", "a b\n", "nora\nsem-igual\n", "nora\n..=3\n" }) assert(!util::LeSave(x, p, m));
		assert(util::NomeDaPartida("Nora O'Neil", 0xAB) == "noraoneil-000000ab" && util::NomeDaPartida("\xC3\x89", 1) == "player-00000001" && util::NomeCerto(util::NomeDaPartida(std::string(200, 'a'), 1)));
	}
	auto r = util::LeWav(b);
	assert(r && r->taxa == 24000 && r->amostras == w.amostras && r->Segundos() == 1.0F);
	for (std::size_t i = 0; i < 60; ++i) util::LeWav(b.substr(0, i));  // cortado: nao pode cair
	auto e = b; e[22] = 2; assert(!util::LeWav(e));                     // estereo
	assert(!util::LeWav("lixo"));
	const std::string j = R"({"keybinds":[{"id":"falar","keycode":65,"modName":"Outro","modifiers":0},{"id":"falar","keycode":72,"modName":"FullAICompanions","modifiers":0}],"version":1})";
	assert(util::Tecla(j, "FullAICompanions", "falar") == 72);
	assert(util::Tecla(j, "Outro", "falar") == 65);
	assert(!util::Tecla(j, "FullAICompanions", "x") && !util::Tecla("", "a", "b"));
	assert(util::Tecla(R"({"id":"falar","keycode":259,"modName":"M"})", "M", "falar") == 5);
	{
		constexpr std::uint16_t V = 0x20, A = 0x1000, B = 0x2000;
		bool d = false;
		Atalho x;  // toque curto: chega depois, por 80 ms
		assert(x.Passa(V, A, 0, d) == 0 && x.Passa(V, A, 100, d) == 0 && x.Passa(0, A, 120, d) == V && x.Passa(0, A, 190, d) == V && x.Passa(0, A, 201, d) == 0 && !d);
		Atalho s;  // segurar sozinho: passa depois de 250 ms, e o A no meio nao dispara
		assert(s.Passa(V, A, 0, d) == 0 && s.Passa(V, A, 250, d) == V && s.Passa(V | A, A, 300, d) == (V | A) && !d && s.Passa(0, A, 400, d) == 0);
		Atalho p;  // o par: dispara uma vez e o jogo nao ve nada ate soltar os dois
		assert(p.Passa(V, A, 0, d) == 0 && p.Passa(V | A | B, A, 50, d) == B && d);
		assert(p.Passa(V | A, A, 60, d) == 0 && !d && p.Passa(A, A, 500, d) == 0 && p.Passa(V | A, A, 510, d) == 0 && !d && p.Passa(0, A, 520, d) == 0 && p.Passa(A, A, 600, d) == A);
		Atalho q;  // A ja apertado antes do View, e atalho desligado: tudo passa
		assert(q.Passa(A, A, 0, d) == A && q.Passa(V | A, A, 10, d) == (V | A) && !d);
		Atalho z;
		assert(z.Passa(V | A, 0, 0, d) == (V | A) && !d);
		constexpr std::uint16_t R = 0x80, L = 0x40;
		Atalho r;  // R3: toque curto chega ao jogo ao soltar, sem abrir nada
		assert(r.Passa(0, R, 0, d) == 0 && r.Passa(R, R, 10, d) == 0 && r.Passa(R | A, R, 200, d) == A && r.Passa(0, R, 210, d) == R && r.Passa(0, R, 280, d) == R && r.Passa(0, R, 291, d) == 0 && !d);
		// segurar: abre uma vez e o jogo nao ve o R3, nem ao soltar
		assert(r.Passa(R, R, 1000, d) == 0 && r.Passa(R, R, 1349, d) == 0 && !d && r.Passa(R | B, R, 1350, d) == B && d);
		assert(r.Passa(R, R, 1400, d) == 0 && !d && r.Passa(R, R, 9000, d) == 0 && !d && r.Passa(0, R, 9010, d) == 0 && r.Passa(0, R, 9020, d) == 0);
		assert(r.Passa(L, R, 9100, d) == L && r.Passa(V | A, R, 9200, d) == (V | A) && !d);  // o resto passa
		Atalho m;  // ligado (ou de volta de um menu) com o R3 ja apertado: segue do jogo ate soltar
		assert(m.Passa(R, 0, 0, d) == R && m.Passa(R, R, 10, d) == R && m.Passa(R, R, 900, d) == R && !d && m.Passa(0, R, 910, d) == 0 && m.Passa(R, R, 920, d) == 0);
		Atalho k;  // L3 parado: abre na hora, uma vez; andando ou mirando, e do jogo ate soltar
		assert(k.Passa(0, L, 0, d, true) == 0 && !d && k.Passa(L | A, L, 10, d, true) == A && d && k.Passa(L, L, 20, d, false) == 0 && !d && k.Passa(0, L, 30, d, false) == 0);
		assert(k.Passa(L, L, 40, d, false) == L && !d && k.Passa(L, L, 50, d, true) == L && !d && k.Passa(0, L, 60, d, true) == 0 && k.Passa(R, L, 70, d, true) == R && !d);
		Atalho k2;  // voltou de um menu com o L3 apertado
		assert(k2.Passa(L, 0, 0, d, true) == L && k2.Passa(L, L, 10, d, true) == L && !d && k2.Passa(0, L, 20, d, true) == 0 && k2.Passa(L, L, 30, d, true) == 0 && d);
	}
	{
		constexpr std::uint16_t A = 0x1000, B = 0x2000, D = Atalho::DUPLO;
		bool d = false;
		Atalho x;  // dois toques: o primeiro e do jogo, o segundo abre e o jogo nao ve ate soltar
		assert(x.Passa(0, D, 0, d) == 0 && x.Passa(A, D, 10, d) == A && !d && x.Passa(0, D, 90, d) == 0 && x.Passa(A, D, 200, d) == 0 && d);
		assert(x.Passa(A, D, 220, d) == 0 && !d && x.Passa(0, D, 300, d) == 0 && x.Passa(A, D, 320, d) == A && !d);  // o terceiro ja e outro comeco
		assert(x.Passa(0, D, 340, d) == 0 && x.Passa(A, D, 800, d) == A && !d);  // devagar demais
		Atalho y;  // com algo marcado para ativar, em qualquer dos toques: tudo do jogo
		assert(y.Passa(0, D, 0, d) == 0 && y.Passa(A, D, 10, d, false) == A && y.Passa(0, D, 50, d, true) == 0 && y.Passa(A, D, 100, d, true) == A && !d);
		assert(y.Passa(0, D, 150, d) == 0 && y.Passa(A, D, 200, d, false) == A && !d);
		Atalho z;  // outro botao no meio, e A ja apertado ao voltar de um menu
		assert(z.Passa(0, D, 0, d) == 0 && z.Passa(A, D, 10, d) == A && z.Passa(B, D, 50, d) == B && z.Passa(A, D, 100, d) == A && !d);
		Atalho w;
		assert(w.Passa(A, 0, 0, d) == A && w.Passa(A, D, 10, d) == A && !d && w.Passa(0, D, 20, d) == 0 && w.Passa(A, D, 30, d) == A && !d);
	}
	{
		Edicao e;
		e.Cola(L"  Ol\u00E1,\tCodsworth\n");
		assert(e.Texto() == "Ol\xC3\xA1, Codsworth");
		e.Final(); e.Volta(); e.Volta(); assert(e.Texto() == "Ol\xC3\xA1, Codswort");
		e.Inicio(); e.Volta(); e.Apaga(); e.Apaga(); e.Anda(-1); e.Anda(1); e.Anda(1); e.Anda(1); e.Volta();
		assert(e.ComCursor(true) == "Ol|, Codswort" && e.ComCursor(false) == "Ol , Codswort");
		assert(!e.Letra(13) && !e.Letra(27) && !e.Letra(0xD83D));
		for (int i = 0; i < 500; ++i) e.Letra(U'a');
		assert(e.Texto().size() == Edicao::MAXIMO);
		Edicao v; v.Volta(); v.Apaga(); v.Anda(1); v.Letra(U' '); assert(v.Texto().empty());
	}
	{
		namespace fs = std::filesystem;
		const fs::path r = "companions-prova";
		fs::remove_all(r);
		const auto faz = [&](const char* id, const char* ini, bool perfil) {
			fs::create_directories(r / id);
			if (ini) std::ofstream(r / id / "companion.ini") << ini;
			if (perfil) std::ofstream(r / id / "profile.txt") << "x";
			Companion k;
			return std::pair{ Companion::Le(fs::absolute(r / id), k), k };
		};
		const auto [et, ct] = faz("tranca", "[Companion]\nname=A\nplugin=A.esp\nreference=1\nlocks=Expert\nterminals=no\n", true);
		assert(et.empty() && ct.fechaduras == 3 && ct.terminais == 0);
		assert(!faz("tranca", "[Companion]\nname=A\nplugin=A.esp\nreference=1\nlocks=5\n", true).first.empty());
		fs::remove_all(r / "tranca");
		const auto [e1, c1] = faz("boa", "[Companion]\nname=Curie\nplugin=A.esp\nreference=0x00102249\naddressMale=monsieur\n", true);
		assert(e1.empty() && c1.id == "boa" && c1.nome == "Curie" && c1.ref == 0x102249 && c1.ele == "monsieur" && c1.ela.empty() && c1.fechaduras == -1 && c1.terminais == -1);
		assert(!faz("sem-perfil", "[Companion]\nname=A\nplugin=A.esp\nreference=1\n", false).first.empty());
		assert(!faz("sem-ini", nullptr, true).first.empty());
		assert(!faz("ref-ruim", "[Companion]\nname=A\nplugin=A.esp\nreference=12zz\n", true).first.empty());
		assert(!faz("sem-ref", "[Companion]\nname=A\nplugin=A.esp\n", true).first.empty());
		assert(!faz("Maiuscula", "[Companion]\nname=A\nplugin=A.esp\nreference=1\n", true).first.empty());
		assert(Companion::Pastas(r).size() == 6 && Companion::Pastas("nao-existe").empty());
		assert(!Companion::IdCerto("..") && !Companion::IdCerto("a/b") && !Companion::IdCerto("a\\b") && !Companion::IdCerto(""));
		fs::remove_all(r);
		Companion k;
		const auto erro = Companion::Le(fs::path("../pacote/F4SE/Plugins/FullAICompanions/companions/codsworth"), k);
		assert((erro.empty() && k.nome == "Codsworth" && k.ref == 0x1CA7D && k.ela == "mum" && k.ficam.size() == 8 && k.ficam[0] == 0x65FC0 && k.ficam[7] == 0x65FC8));
	}
	{
		namespace fs = std::filesystem;
		Companion k;
		const auto erro = Companion::Le(fs::path("../pacote/F4SE/Plugins/FullAICompanions/companions/curie"), k);
		assert((erro.empty() && k.nome == "Curie" && k.ref == 0x102249 && k.ela == "madame" && k.presente == 0x16FBCB && k.ficam.size() == 5));
	}
	{	// o que o companion ouviu do jogo
		util::Ouvido o;
		assert(o.Poe("Preston Garvey", "We need\nhelp.", "October 23, 2287, 10 AM, Concord"));
		assert(o.novas.size() == 2 && o.novas[0] == "(October 23, 2287, 10 AM, Concord)" && o.novas[1] == "Preston Garvey: We need help.");
		assert(!o.Poe("Preston Garvey", "We need help.", "x"));
		assert(o.Poe("Player", "Of course.", "October 23, 2287, 10 AM, Concord") && o.novas.size() == 3);
		assert(o.Poe("Player", "Later.", "October 23, 2287, 12 PM, Concord") && o.novas.size() == 5);
		assert(o.Poe("Hancock", "Hey.", "October 23, 2287, 12 PM, Goodneighbor") && o.novas.size() == 7);
		assert(o.Envia().size() == 7 && o.novas.empty());
		assert(o.Poe("Hancock", "Bye.", "October 23, 2287, 3 PM, Goodneighbor"));
		assert(util::Data(287, 10, 23) == "October 23, 2287" && util::Data(287, 12, 1) == "December 1, 2287" && util::Data(288, 1, 31) == "January 31, 2288");
		assert(util::Hora(0) == "12 AM" && util::Hora(9.99F) == "9 AM" && util::Hora(12) == "12 PM" && util::Hora(14.8F) == "2 PM" && util::Hora(24) == "12 AM");
		assert(fatos::JaConta("cat_event_picklock_topic") == fatos::Feitos && fatos::JaConta("cat_event_steal_topic") == fatos::Crime && fatos::JaConta("cat_event_swim_topic") == fatos::GRUPOS);
		assert(fatos::Pegou("cat_event_lootjunk_topic") && fatos::Pegou("cat_event_lootcorpse_topic") && !fatos::Pegou("cat_event_steal_topic") && !fatos::Qual("Bobbleheads Collected") && !fatos::Qual("Plants Harvested"));
		std::map<std::string, util::Ouvido> t{ { "codsworth", o } };
		const auto v = util::LeOuvido(util::EscreveOuvido(t));      // o save leva as que ainda nao foram confirmadas
		assert(v.size() == 1 && v.at("codsworth").novas.size() == 9 && v.at("codsworth").novas.back() == "Hancock: Bye.");
		assert(o.Envia().size() == 9);
		assert(o.Anota("The player laughed.", "Day 1, 13:00, Goodneighbor") && !o.Anota("The player laughed.", "x") && o.novas.size() == 1 && o.novas[0] == "(Day 1, 13:00, Goodneighbor. The player laughed.)");
		assert(o.Olha().size() == 10 && o.novas.size() == 1 && o.enviadas.size() == 9);
		for (int i = 0; i < 300; ++i) o.Poe("A", "fala " + std::to_string(i), "x");
		assert(o.novas.size() == 60 && o.novas.back() == "A: fala 299" && util::LeOuvido("lixo\n\x02../x\nA: b\n").empty());
	}
	{	// nomes das musicas do radio
		using musica::Titulo;
		assert(Titulo("Data\\Sound\\FX\\MUS\\Radio\\DiamondCity\\MUS_Radio_Diamond_SkeeterDavis_TheEndOfTheWorld.wav") == "Skeeter Davis, The End Of The World");
		assert(Titulo("a\\MUS_Institute_Bach_SuiteInEMinorBWV996.wav") == "Bach, Suite In E Minor BWV996");
		assert(Titulo("MUS_Magnolia_TrainTrain_RADIO.wav") == "Magnolia, Train Train" && Titulo("MUS_Radio_RedEye_01_GimmieWhatYouGot.wav") == "Red Eye, Gimmie What You Got");
		assert(Titulo("MUS_Radio_Diamond_TexBenekeAWonderfulGuy.wav") == "Tex Beneke A Wonderful Guy" && Titulo("MUS_EasyCityDowns_Rabbit_A_Reveille.wav") == "Reveille");
		assert(Titulo("MUS_Radio_Minutemen_01.wav").empty() && Titulo("MUS_Minutemen_Test05_TEST.wav").empty() && Titulo("UI_PipBoy_Radio_Beacon_Header_01.wav") == "-" && Titulo("xxx_placeholder_silence.wav") == "-");
		assert(Titulo("Music\\Frank Sinatra - Summer Wind.xwm") == "Frank Sinatra - Summer Wind" && Titulo("") == "-");
		musica::Nomes n;
		const auto jogo = std::getenv("Fallout4Path");  // sem o jogo instalado, esta parte nao roda
		const std::filesystem::path d = std::filesystem::path(jogo ? jogo : "") / "Data";
		musica::Le(d / "Fallout4.esm", n);
		musica::Le(d / "DLCNukaWorld.esm", n);
		musica::Le(d / "nao existe.esm", n);
		assert(!jogo || n.size() > 5000 && n.at({ "fallout4.esm", 0x1A7FF1 }) == "Skeeter Davis, The End Of The World" && n.at({ "fallout4.esm", 0x12DA4F }) == "Nat King Cole, Orange Colored Sky");
		assert(!jogo || std::any_of(n.begin(), n.end(), [](const auto& x) { return x.first.first == "dlcnukaworld.esm" && x.second == "Red Eye, One Last Score"; }));
	}
	{
		Rastro r;
		const auto p = [](float x, float y, float z) { return Rastro::Ponto{ x * 70, y * 70, z * 70 }; };
		assert(r.Texto(p(0, 0, 0), p(0, 0, 0), 1, 5, 2).empty());
		for (int i = 0; i < 12; ++i) {
			r.Anota(p(100, 5.0F * static_cast<float>(i), 0), p(98, 5.0F * static_cast<float>(i) - 3, 1), 1, 2);
		}
		assert(r.Texto(p(100, 60, 0), p(98, 57, 1), 1, 5, 2) == " Recent movement: positions every 2 seconds, oldest first, as (east, north, up) in meters from where the player is now. Player: (0,-25,0) (0,-20,0) (0,-15,0) (0,-10,0) (0,-5,0), now (0,0,0). You: (-2,-28,1) (-2,-23,1) (-2,-18,1) (-2,-13,1) (-2,-8,1), now (-2,-3,1). So the player is running north, and you are running north.");
		assert(Rastro::Andar(p(0, 0, 0), p(-6, 0, 3), 4) == "walking west, going up" && Rastro::Andar(p(0, 0, 0), p(0, 0, -9), 2) == "going straight down" && Rastro::Andar(p(0, 0, 0), p(0.2F, 0, 0), 2) == "standing still" && Rastro::Andar(p(0, 0, 0), p(-20, -20, 0), 4) == "sprinting southwest");
		assert(r.Texto(p(100, 60, 0), p(98, 57, 1), 2, 5, 2).empty() && r.Texto(p(9000, 60, 0), p(98, 57, 1), 1, 5, 2).empty());  // outro lugar; longe demais para ter andado
		r.Anota(p(9000, 0, 0), p(9000, 1, 0), 1, 2);
		assert(r.Texto(p(9000, 0, 0), p(9000, 1, 0), 1, 5, 2).empty());
		for (int i = 0; i < 4; ++i) { r.Anota(p(9000, 0, 0), p(9000, 1, 0), 1, 2); }
		assert(r.Texto(p(9000, 0, 0), p(9000, 1, 0), 1, 5, 2) == " For the last 10 seconds neither of you has moved.");
	}
	{
		fatos::Conta f;
		assert(f.Vazia() && !f.Pronta(1000000) && f.Texto().empty());
		f.Poe("the player killed", "Raider", "Day 3, 14:10, Concord", 1000);
		f.Poe("the player picked a lock", {}, "Day 3, 14:11, Concord", 2000);
		f.Poe("the player killed", "Raider", "Day 3, 14:12, Concord", 3000);
		f.Poe("the player killed", "Raider Scum", "Day 3, 14:12, Concord", 3000);
		f.Poe("the player killed", "Mongrel", "Day 3, 14:12, Concord", 4000);
		f.Poe("the player picked a lock", {}, "Day 3, 14:13, Concord", 5000);
		f.Poe("a blow crippled", "your left arm", "Day 3, 14:13, Concord", 5000, false);
		f.Poe("a blow crippled", "your left arm", "Day 3, 14:13, Concord", 6000, false);  // avisado duas vezes, aconteceu uma
		assert(f.Texto() == "What happened: the player killed Raider (x2), Raider Scum and Mongrel; the player picked a lock (x2); a blow crippled your left arm");
		assert(f.Quando() == "Day 3, 14:10, Concord" && !f.Pronta(25999) && f.Pronta(26000) && !f.Pronta(26000, 45000));
		f.Troca("the player switched to", "Pipe Pistol", "x", 6000);
		f.Troca("the player switched to", "Laser Rifle", "x", 6000);
		assert(f.Texto().ends_with("; the player switched to Laser Rifle"));
		f.Esquece();
		f.Poe("the player took off", "Vault Suit", "x", 1, false);
		assert(!f.Tira("the player took off", "Hat") && f.Tira("the player took off", "Vault Suit") && f.Vazia());
		for (int i = 0; i < 100; ++i) { f.Poe("the player killed", "Enemy Number " + std::to_string(i), "x", 1); }
		for (int i = 0; i < 100; ++i) { f.Poe("deed " + std::to_string(i), {}, "x", 1); }
		assert(f.Texto().size() <= fatos::Conta::MAX + 20 && f.Texto().find("Enemy Number 7") != std::string::npos && f.Texto().find(" and others") != std::string::npos && f.Pronta(2));  // cheia: sai logo
		assert(fatos::Qual("Mines Disarmed")->grupo == fatos::Feitos && fatos::Qual("Critical Strikes")->grupo == fatos::Criticos && !fatos::Qual("Hours Slept") && !fatos::Qual(nullptr));
		for (const auto& k : fatos::CONTAGENS) { assert(fatos::Qual(k.nome) == &k && std::string(k.frase).find_first_of("<>[]()\n") == std::string::npos); }
		for (std::size_t i = 0; i < fatos::GRUPOS; ++i) { assert(std::string(fatos::OPCOES[i]).starts_with(fatos::Irreal(i) ? "bIr" : "bFato")); }
		util::Ouvido o;
		assert(o.Anota("What happened: the player killed Raider", "Day 3, 14:10, Concord") && o.novas.back() == "(Day 3, 14:10, Concord. What happened: the player killed Raider)");
	}
	{
		std::ifstream f("../pacote/F4SE/Plugins/FullAICompanions/gestures/game.txt"); std::vector<gestos::Conjunto> c; gestos::Le(f, c);
		assert(c.size() == 8 && c[0].nome == "handy" && c[0].racas.size() == 1 && c[0].racas[0].numero == 0x359F4 && c[0].gestos.size() == 19 && c[2].corpo == "actors\\character\\" && c[2].gestos.size() == 41 && c[7].gestos.size() == 35);
		const auto& d = c[0].gestos[14]; assert(d.nome == "dust" && d.pecas.size() == 3 && d.pecas[1].numero == 0x17B3B0 && d.pecas[1].espera == 5 && d.pecas[1].arquivo == "fallout4.esm" && d.pecas[2].espera == 0);
		const auto x = gestos::Pecas("1A@My Mod.esp:2 2B@Other One.esl"); assert(x.size() == 2 && x[0].arquivo == "my mod.esp" && x[0].espera == 2 && x[1].arquivo == "other one.esl" && gestos::Pecas("lixo").empty() && gestos::Pecas("@").empty());
		std::istringstream m("[handy]\nwave = 1@a.esp\nBAD<x> = 1@a.esp\n[new]\nbody = actors\\x\\\n"); gestos::Le(m, c); assert(c.size() == 9 && c[0].gestos.size() == 20 && c[0].gestos.back().nome == "wave");
	}
	{	// o que o programa ao lado precisa saber do jogo
		const auto o = jogo::Ola();
		assert(o.tipo == canal::kOla && o.id == canal::VERSAO && o.extra.starts_with("World.name=Fallout 4\n") && o.extra.find("\nWords.en= ") != std::string::npos && o.extra.size() < 60000 && o.extra.find('\r') == std::string::npos);
		{	// fechaduras e terminais: so quem sabe recebe a ordem, e a recusa diz por que
			const tranca::Sabe cait{ 4, 0 }, ate{ 2, 1 }, nada{}, desligado{ 4, 4, false };
			assert(tranca::Recusa(cait, 3, false, "Safe").empty() && tranca::Recusa(cait, 0, true, "Terminal").ends_with("hack terminals.") && tranca::Recusa(nada, 0, false, "Safe").ends_with("pick locks."));
			assert(tranca::Recusa(ate, 1, false, "Safe").empty() && tranca::Recusa(ate, 2, false, "Safe") == "nothing: Safe is beyond you, locked: Expert." && tranca::Recusa(ate, 1, true, "T") != "");
			assert(tranca::Recusa(cait, 4, false, "Safe").find("needs its key") != std::string::npos && !tranca::Recusa(desligado, 0, false, "Safe").empty() && tranca::Estado(-1).empty());
			assert(tranca::Nota(cait).starts_with("You can pick locks. You do not know how to hack") && tranca::Nota(ate).starts_with("You can pick locks up to Advanced. You can hack terminals up to Novice.") && tranca::Nota(nada).find("locks or hack") != std::string::npos);
			assert(jogo::Acoes(true, true, true).find("unlock") == std::string::npos && jogo::Acoes(true, true, true, false, false, false, false, true, false).find("unlock {N}") != std::string::npos);
			assert(jogo::Acoes(true, true, true, true, true, true, true, true, true).size() < 2000 && std::string(jogo::NOTAS_DAS_ACOES).size() + 1 + tranca::Nota(ate).size() < 600);
		}
		assert(jogo::Acoes(false, false, false).ends_with("go home)") && jogo::Acoes(true, false, true).find("catch up") < jogo::Acoes(true, false, true).find("leave settlement") && jogo::Acoes(true, true, true).find('\n') == std::string::npos);
	}
	for (int i = 1; i < c; ++i) { auto a = util::LeWav(*util::Le(v[i])); assert(a); std::printf("%s: %.2f s, %u Hz\n", v[i], a->Segundos(), a->taxa); }
	assert(util::AceitaTemperatura(0, "") && util::AceitaTemperatura(3, "") && util::AceitaTemperatura(5, "") && !util::AceitaTemperatura(6, "") && !util::AceitaTemperatura(7, "") && !util::AceitaTemperatura(8, "") && util::AceitaTemperatura(4, "") && util::AceitaTemperatura(4, "http://127.0.0.1:8080/v1/chat/completions") && !util::AceitaTemperatura(4, "https://x.y/v1/messages/?a=1") && !util::AceitaTemperatura(4, "https://x.y/v1/responses") && !util::AceitaTemperatura(4, "https://api.openai.com/v1/chat/completions"));
	std::puts("TUDO CERTO");
}
