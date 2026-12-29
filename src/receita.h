#pragma once
// companions\<id>\voice.txt: de quais falas do jogo sai a voz de um companion. So os numeros delas; o som e o texto estao no jogo de
// quem joga, e nunca vem no mod. Sem o jogo aqui dentro: testado em teste.cpp.
#include "util.h"

#include <cctype>
#include <cstdint>
#include <filesystem>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct Receita
{
	struct Linha
	{
		std::uint32_t ref{ 0 };  // a fala dentro do plugin
		int numero{ 1 };         // qual das frases dela
		bool operator==(const Linha&) const = default;
	};
	struct Ocasiao
	{
		std::string nome;
		std::vector<Linha> linhas;  // a primeira guia o tom
	};
	std::string arquivo;             // plugin das falas
	std::vector<std::string> vozes;  // pastas de voz do jogo. A primeira e a dele; cada outra e a de um corpo, com o nome dela
	std::string tom;                 // o que vai para tone.txt
	std::vector<Ocasiao> ocasioes;
	std::string marca;               // muda com o texto: e hora de refazer

	static std::string Limpa(std::string_view a_s)
	{
		const auto a = a_s.find_first_not_of(" \t\r\n"), b = a_s.find_last_not_of(" \t\r\n");
		return a == a_s.npos ? std::string{} : std::string(a_s.substr(a, b - a + 1));
	}
	static std::string Minuscula(std::string a_s)
	{
		for (auto& c : a_s) {
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		return a_s;
	}
	static std::vector<std::string> Lista(const std::string& a_s)
	{
		std::vector<std::string> r;
		std::istringstream f(a_s);
		for (std::string x; std::getline(f, x, ',');) {
			if (auto l = Limpa(x); !l.empty()) {
				r.push_back(std::move(l));
			}
		}
		return r;
	}

	// Vazio = certo; senao o motivo em ingles, para o registro de quem esta fazendo um companion.
	static std::string Le(const std::string& a_t, const std::string& a_plugin, Receita& a_r)
	{
		a_r = { a_plugin, {}, {}, {}, {} };
		std::uint64_t h = 1469598103934665603ULL;
		std::istringstream f(a_t);
		for (std::string l; std::getline(f, l);) {
			l = Limpa(l);
			const auto i = l.find('=');
			if (l.empty() || l[0] == ';' || l[0] == '#') {
				continue;
			}
			if (i == l.npos) {
				return "'" + l + "' has no =";
			}
			for (const char c : l) {
				h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
			}
			const auto k = Minuscula(Limpa(l.substr(0, i))), v = Limpa(l.substr(i + 1));
			if (k == "plugin") {
				if (v.empty() || v.find_first_of("\\/:") != v.npos) {
					return "plugin must be a file name";
				}
				a_r.arquivo = v;
			} else if (k == "voices") {
				a_r.vozes = Lista(v);
				for (const auto& x : a_r.vozes) {
					if (!util::IdCerto(Minuscula(x))) {
						return "'" + x + "' is not a voice type";
					}
				}
			} else if (k == "tone") {
				std::istringstream n(v);
				int quantos = 0;
				for (double d; n >> d;) {
					++quantos;
				}
				if (quantos != 31 || !n.eof()) {
					return "tone takes 31 numbers";
				}
				a_r.tom = v;
			} else {
				Ocasiao o{ k, {} };
				for (const auto& x : Lista(v)) {
					char* fim = nullptr;
					Linha n{ static_cast<std::uint32_t>(std::strtoul(x.c_str(), &fim, 16)), 1 };
					if (*fim == '_') {
						n.numero = static_cast<int>(std::strtol(fim + 1, &fim, 10));
					}
					if (*fim || !n.ref || n.ref > 0xFFFFFF || n.numero < 1 || n.numero > 255) {
						return "'" + x + "' is not a line, for example 16FC02_1";
					}
					o.linhas.push_back(n);
				}
				if (!util::IdCerto(k) || o.linhas.empty() || o.linhas.size() > 3) {
					return "'" + k + "' needs one to three lines";
				}
				a_r.ocasioes.push_back(std::move(o));
			}
		}
		if (a_r.arquivo.empty() || std::none_of(a_r.ocasioes.begin(), a_r.ocasioes.end(), [](const Ocasiao& o) { return o.nome == "calm"; })) {
			return "calm is missing";
		}
		char m[24]{};
		std::snprintf(m, sizeof(m), "%016llx", static_cast<unsigned long long>(h));
		a_r.marca = m;
		return {};
	}

	// ------------------------------------------------------------ o arquivo do jogo
	// O jogo escreve "Data\Sound\Voice\Fallout4.esm\NPCFCurie\001A9707_1.xwm".
	static int Numero(std::string_view a_p)
	{
		const auto s = a_p.rfind('_');
		return s == a_p.npos ? 0 : std::atoi(std::string(a_p.substr(s + 1)).c_str());
	}
	// A mesma fala na voz de outro corpo.
	static std::string NaVoz(const std::string& a_p, const std::string& a_voz)
	{
		const auto b = a_p.rfind('\\'), a = b == a_p.npos || !b ? a_p.npos : a_p.rfind('\\', b - 1);
		return a == a_p.npos || a_voz.empty() ? a_p : a_p.substr(0, a + 1) + a_voz + a_p.substr(b);
	}
	static std::string Caminho(const std::string& a_arquivo, const std::string& a_voz, const Linha& a_l)
	{
		char n[24]{};
		std::snprintf(n, sizeof(n), "%08X_%d.xwm", a_l.ref, a_l.numero);
		return a_voz.empty() ? std::string{} : "Data\\Sound\\Voice\\" + a_arquivo + "\\" + a_voz + "\\" + n;
	}

	// ------------------------------------------------------------ a pasta do jogador
	static constexpr auto MARCA = "from-your-game.txt";
	static std::string Bilhete(const std::string& a_marca)
	{
		return "These recordings were taken from your own copy of the game, and never leave this PC.\r\n"
		       "To use your own instead: change what you want, then delete this file. The mod will not touch the folder again.\r\n"
		       "To have them made again: delete the whole folder.\r\n" + a_marca + "\r\n";
	}
	// Quem pos as proprias gravacoes fica com elas; as nossas sao refeitas quando a receita muda ou faltou terminar.
	bool Falta(const std::filesystem::path& a_pasta) const
	{
		std::error_code ec;
		if (const auto b = util::Le(a_pasta / MARCA)) {
			return b->find(marca) == b->npos || !std::filesystem::exists(a_pasta / "calm.wav", ec);
		}
		for (const auto& d : std::filesystem::directory_iterator(a_pasta, ec)) {
			if (Minuscula(d.path().extension().string()) == ".wav") {
				return false;
			}
		}
		return true;
	}

	struct Fala
	{
		util::Wav som;
		std::string dito;
		// Curta demais nao ensina nada; longa demais pesa no motor.
		bool Serve() const { return !dito.empty() && som.Segundos() >= 0.8F && som.Segundos() <= 15.0F; }
	};
	// So ganho: a voz sai do jogo mais baixa do que o modelo gosta.
	static void Ganho(util::Wav& a_w)
	{
		int maior = 1;
		for (const int v : a_w.amostras) {
			maior = std::max(maior, std::abs(v));
		}
		const double g = 0.8 * 32767 / maior;
		for (auto& v : a_w.amostras) {
			v = static_cast<std::int16_t>(v * g);
		}
	}
	static std::string Texto(std::string_view a_t)  // um espaco so entre as palavras
	{
		std::istringstream f{ std::string(a_t) };
		std::string r;
		for (std::string x; f >> x;) {
			r += (r.empty() ? "" : " ") + x;
		}
		return r;
	}

	// Uma voz inteira em a_onde. a_pega devolve a fala ja aberta. Quantas ocasioes sairam; sem a calma, nenhuma.
	template <class F>
	int Grava(const std::filesystem::path& a_onde, F&& a_pega) const
	{
		std::error_code ec;
		std::filesystem::create_directories(a_onde, ec);
		int quantas = 0;
		bool calma = false;
		for (const auto& o : ocasioes) {
			int n = 0;
			for (const auto& l : o.linhas) {
				const Fala* x = a_pega(l);
				if (!x || !x->Serve()) {
					continue;
				}
				const auto nome = o.nome + (n ? "." + std::to_string(n + 1) : std::string{});
				std::ofstream t(a_onde / (nome + ".txt"), std::ios::binary | std::ios::trunc);
				t << x->dito;
				t.close();
				if (t.fail() || !util::GravaWav(a_onde / (nome + ".wav"), x->som)) {
					return 0;
				}
				++n;
			}
			quantas += n > 0;
			calma = calma || (n && o.nome == "calm");
		}
		if (calma && !tom.empty()) {
			std::ofstream(a_onde / "tone.txt", std::ios::binary | std::ios::trunc) << tom;
		}
		return calma ? quantas : 0;
	}

	// a_nova vai para o lugar de vez. A marca sai antes e volta por ultimo: se cair a luz no meio, a proxima vez refaz.
	static bool Troca(const std::filesystem::path& a_nova, const std::filesystem::path& a_pasta, const std::string& a_marca)
	{
		namespace fs = std::filesystem;
		std::error_code ec;
		const auto bilhete = [&](const fs::path& p, const std::string& m) {
			std::ofstream f(p / MARCA, std::ios::binary | std::ios::trunc);
			f << Bilhete(m);
			f.close();
			return !f.fail();
		};
		if (!fs::exists(a_pasta, ec)) {
			fs::create_directories(a_pasta.parent_path(), ec);
			if (!bilhete(a_nova, a_marca)) {
				return false;
			}
			fs::rename(a_nova, a_pasta, ec);
			return !ec;
		}
		if (!bilhete(a_pasta, "unfinished")) {
			return false;
		}
		for (const auto& d : fs::recursive_directory_iterator(a_nova, ec)) {
			const auto para = a_pasta / fs::relative(d.path(), a_nova, ec);
			if (d.is_directory(ec)) {
				fs::create_directories(para, ec);
			} else if (!fs::copy_file(d.path(), para, fs::copy_options::overwrite_existing, ec)) {
				return false;
			}
		}
		fs::remove_all(a_nova, ec);
		return bilhete(a_pasta, a_marca);
	}
};
