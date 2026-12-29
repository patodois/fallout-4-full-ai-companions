#pragma once
// A vista do companion: uma camera nos olhos dele, que so existe enquanto a imagem e tirada.
// E a do mapa local do jogo (LocalMapRenderer, 1DCDE0), feita como no comando de console que salva o mapa: nasce, desenha, some.
// Ela desenha so as cores, sem luz, sombra nem efeitos, e aqui num canto de 640x480 do alvo. Corre no mesmo ponto do quadro em que o
// jogo desenha o mapa do Pip-Boy, depois do mundo e antes dos menus. Fora disso, o custo e uma leitura por quadro.
#include "mundo.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <functional>
#include <mutex>
#include <optional>
#include <string_view>
#include <thread>
#include <vector>

class Foto
{
public:
	static constexpr UINT L = 640, A = 480;
	// Fio qualquer. Vazio = nao deu.
	static inline std::function<void(std::uint32_t a_id, std::string a_bgr)> aoSair;
	static inline std::function<RE::Actor*(std::uint32_t)> ator;

	enum class Alvo
	{
		kAdiante,  // o que o jogador esta olhando
		kJogador,
		kEu,  // ele mesmo, de frente, como num espelho
		// A partir de onde o jogador olha, mas dos olhos dele.
		kCima,
		kBaixo,
		kEsquerda,
		kDireita,
		kAtras
	};
	static Alvo Qual(std::string_view a_t)
	{
		constexpr std::pair<std::string_view, Alvo> T[]{ { "player", Alvo::kJogador }, { "self", Alvo::kEu }, { "up", Alvo::kCima }, { "down", Alvo::kBaixo }, { "left", Alvo::kEsquerda }, { "right", Alvo::kDireita }, { "behind", Alvo::kAtras } };
		for (const auto& [n, a] : T) {
			if (n == a_t) {
				return a;
			}
		}
		return Alvo::kAdiante;
	}
	static inline std::atomic<bool> comCeu{ true };
	static void Pede(std::uint32_t a_id, std::uint32_t a_quem, Alvo a_alvo)
	{
		if (!ligada) {
			return aoSair(a_id, {});
		}
		{
			std::scoped_lock l(trava);
			pedido = { a_id, a_quem, a_alvo, GetTickCount64() + 2500 };
		}
		fase = 1;
	}

	static bool Liga()
	{
		struct Ponto
		{
			std::uintptr_t onde, antes;
			void* novo;
		};
		const Ponto p[]{ { 0x1DD6B8, 0x281ADE0, &Junta }, { 0x1DE7E1, 0x1D31B20, &Recorta }, { 0x1DD754, 0x1DE700, &Cena }, { 0xD3CD76, 0x2857710, &Quadro } };
		for (const auto& x : p) {  // tudo ou nada: outro mod pode ter mexido ali
			const auto i = reinterpret_cast<const std::uint8_t*>(mundo::Rva(x.onde));
			std::int32_t d = 0;
			std::memcpy(&d, i + 1, 4);
			if (*i != 0xE8 || reinterpret_cast<std::uintptr_t>(i) + 5 + d != mundo::Rva(x.antes)) {
				return false;
			}
		}
		for (const auto& x : p) {
			F4SE::GetTrampoline().write_call<5>(mundo::Rva(x.onde), x.novo);
		}
		return ligada = true;
	}

private:
	using V3 = RE::NiPoint3;
	struct Pedido
	{
		std::uint32_t id{ 0 }, quem{ 0 };
		Alvo alvo{ Alvo::kAdiante };
		std::uint64_t ate{ 0 };
	};
	struct Lente  // NiFrustum
	{
		float esq, dir, cima, baixo, perto, longe;
		bool plana;
	};
	struct Atualiza  // NiUpdateData
	{
		float t{ 0 };
		void* camera{ nullptr };
		std::uint32_t sinais{ 0 }, desenha{ 0 }, fundo{ 0 };
	};
	template <class F>
	static F* Fn(std::uintptr_t a_r)
	{
		return reinterpret_cast<F*>(mundo::Rva(a_r));
	}
	static float Mede(const V3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
	static V3 Unidade(const V3& a)
	{
		const auto m = std::max(Mede(a), 0.0001F);
		return { a.x / m, a.y / m, a.z / m };
	}
	static V3 Cruz(const V3& a, const V3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }

	static RE::NiAVObject* Filho(RE::NiAVObject* a_n, std::uint16_t a_i)
	{
		const auto n = a_n ? a_n->IsNode() : nullptr;
		const auto b = reinterpret_cast<const std::byte*>(n);
		return n && a_i < *reinterpret_cast<const std::uint16_t*>(b + 0x132) ? (*reinterpret_cast<RE::NiAVObject* const* const*>(b + 0x128))[a_i] : nullptr;
	}
	// Enquanto dura: mostra ou esconde um ramo da cena, e depois volta ao que era.
	struct Mostra
	{
		Mostra(RE::NiAVObject* a_o, bool a_some) :
			o(a_o), antes(a_o && a_o->GetAppCulled())
		{
			if (o) {
				o->SetAppCulled(a_some);
			}
		}
		~Mostra()
		{
			if (o) {
				o->SetAppCulled(antes);
			}
		}
		Mostra(const Mostra&) = delete;
		Mostra& operator=(const Mostra&) = delete;
		RE::NiAVObject* o;
		bool antes;
	};

	// O mapa so desenha terreno e construcoes. Aqui entram tambem as pessoas (ramo 0) e os objetos soltos (ramo 4) de cada celula carregada.
	static void Junta(void* a_camera, RE::NiAVObject* a_cena, void* a_filtro, bool a_b)
	{
		const auto jogo = Fn<void(void*, RE::NiAVObject*, void*, bool)>(0x281ADE0);
		jogo(a_camera, a_cena, a_filtro, a_b);
		if (!tirando) {
			return;
		}
		const Mostra ele(eu, true);
		std::optional<Mostra> jogador;
		jogador.emplace(outro, true);  // o corpo dele vai a parte, no fim: nem sempre esta pendurado na celula
		for (std::uint16_t i = 0; i < 400; ++i) {
			const auto cel = Filho(raiz, i);
			for (const std::uint16_t r : { std::uint16_t{ 0 }, std::uint16_t{ 4 } }) {
				if (const auto n = Filho(cel, r)) {
					const Mostra m(n, false);
					jogo(a_camera, n, a_filtro, false);
				}
			}
		}
		jogador.emplace(outro, false);
		if (outro) {
			jogo(a_camera, outro, a_filtro, false);
		}
	}

	// Em primeira pessoa, ou com a camera colada nele, o jogo deixa o corpo do jogador transparente, e o que e transparente nao entra na foto.
	// Aqui ele fica inteiro enquanto dura. Os bracos e a cabeca que um mod de primeira pessoa esconde tambem voltam.
	struct Inteiro
	{
		Inteiro(RE::NiAVObject* a_raiz, bool a_primeira)
		{
			Desce(a_raiz, a_primeira, 0);
		}
		~Inteiro()
		{
			for (const auto& [p, v] : fades) {
				*p = v;
			}
			for (const auto o : escondidos) {
				o->SetAppCulled(true);
			}
		}
		Inteiro(const Inteiro&) = delete;
		Inteiro& operator=(const Inteiro&) = delete;

		void Desce(RE::NiAVObject* a_o, bool a_primeira, int a_nivel)
		{
			if (!a_o || a_nivel > 60) {
				return;
			}
			if (a_o->IsFadeNode()) {
				const auto f = reinterpret_cast<float*>(reinterpret_cast<std::byte*>(a_o) + 0x1A0);  // fCurrentFade, fCurrentDecalFade
				menor = std::min(menor, *f);
				for (const auto p : { f, f + 1 }) {
					fades.emplace_back(p, *p);
					*p = 1.0F;
				}
			}
			if (a_nivel && a_o->GetAppCulled()) {
				if (!a_primeira || std::string_view(a_o->name.c_str()).find("Weapon") != std::string_view::npos) {
					return;
				}
				a_o->SetAppCulled(false);
				escondidos.push_back(a_o);
			}
			pecas += a_o->IsGeometry() ? 1 : 0;
			for (std::uint16_t i = 0; i < 400; ++i) {
				const auto n = a_o->IsNode();
				if (!n || i >= *reinterpret_cast<const std::uint16_t*>(reinterpret_cast<const std::byte*>(n) + 0x132)) {
					break;
				}
				Desce(Filho(a_o, i), a_primeira, a_nivel + 1);
			}
		}
		std::vector<std::pair<float*, float>> fades;
		std::vector<RE::NiAVObject*> escondidos;
		float menor{ 1.0F };
		int pecas{ 0 };
	};
	static void Recorta(void* a_alvos)
	{
		tirando ? Fn<void(void*, std::uint32_t, std::uint32_t)>(0x1D31A60)(a_alvos, L, A) : Fn<void(void*)>(0x1D31B20)(a_alvos);
	}
	static void Cena(void* a_camera, void* a_acumula, int a_cor, int a_normal, int a_fundo)
	{
		Fn<void(void*, void*, int, int, int)>(0x1DE700)(a_camera, a_acumula, a_cor, a_normal, a_fundo);
		const auto ctx = tirando ? *reinterpret_cast<ID3D11DeviceContext**>(mundo::Rva(0x61DDC60)) : nullptr;
		if (!ctx || ctx->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE) {
			return;
		}
		Copia(ctx, copia);
		// O ceu vai por cima do mesmo alvo, e so aparece na foto onde a primeira copia ficou vazia.
		if (copia && fora && comCeu && !ceuQuebrou) {
			pintou = 0;
			if (!PintaCeu(a_camera)) {
				ceuQuebrou = true;
				logger::warn("vista: o ceu nao pode ser desenhado; fica so a cor dele");
			} else if (pintou) {
				Copia(ctx, copiaCeu);
			}
		}
	}

	static std::byte* Ceu() { return *reinterpret_cast<std::byte**>(mundo::Rva(0x59DB980)); }

	static bool PintaCeu(void* a_camera)
	{
		__try {
			CeuInteiro(a_camera);
			return true;
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			return false;
		}
	}
	// As pecas do ceu, uma a uma, como o jogo faz com o sol para saber se ele esta tapado (282EBB0). So valores simples aqui: ver PintaCeu.
	static void CeuInteiro(void* a_camera)
	{
		const auto c = Ceu();
		const auto r = c ? *reinterpret_cast<RE::NiAVObject**>(c + 0x08) : nullptr;
		const auto tela = *reinterpret_cast<const RE::NiAVObject* const*>(mundo::Rva(0x6723238));
		if (!r || !tela || *reinterpret_cast<const std::uint32_t*>(c + 0x36C) != 3) {  // 3 = ceu inteiro
			return;
		}
		const auto cam = static_cast<RE::NiAVObject*>(a_camera);
		const auto &o = cam->world.translate, &m = tela->world.translate, &z = r->world.translate;
		// Ele anda com a camera do jogador: aqui passa para a dele.
		const bool junto = std::abs(z.x - m.x) + std::abs(z.y - m.y) + std::abs(z.z - m.z) < 6000.0F;
		const auto& b = junto ? m : z;
		const float d[3]{ o.x - b.x, o.y - b.y, o.z - b.z };
		ceuEm[0] = z.x - m.x, ceuEm[1] = z.y - m.y, ceuEm[2] = z.z - m.z;
		auto longe = lente;
		longe.longe = 2000000.0F;
		Fn<void(void*, const Lente*)>(0x1BAC520)(a_camera, &longe);
		Fn<void(void*, const void*, bool, float, float)>(0x1D215C0)(reinterpret_cast<void*>(mundo::Rva(0x6541EF0)), a_camera, false, 0.0F, 1.0F);
		const auto hdr = *reinterpret_cast<std::byte**>(mundo::Rva(0x67220E8));
		auto* const brilho = hdr ? reinterpret_cast<float*>(hdr + 0x9C) : nullptr;
		const auto antes = brilho ? *brilho : 0.0F;
		ceuBrilho = antes;
		if (brilho) {
			*brilho = 1.0F;
		}
		CeuDesce(r, d, 0);
		if (brilho) {
			*brilho = antes;
		}
		Fn<void()>(0x287FBB0)();
	}
	static void CeuDesce(RE::NiAVObject* a_o, const float (&a_d)[3], int a_nivel)
	{
		if (!a_o || a_nivel > 12 || a_o->GetAppCulled()) {
			return;
		}
		if (const auto g = reinterpret_cast<std::byte*>(a_o->IsGeometry())) {
			const auto p = *reinterpret_cast<std::byte**>(g + 0x138);
			if (!p || !*reinterpret_cast<void**>(g + 0x148) || *reinterpret_cast<std::uintptr_t*>(p) != RE::VTABLE::BSSkyShaderProperty[0].address()) {
				return;
			}
			const auto tipo = *reinterpret_cast<const std::int32_t*>(p + 0xA8);
			if (tipo == 1 || tipo == 7) {  // clarao por cima de tudo, e a mascara da lua
				return;
			}
			std::uint32_t jeito = tipo == 2 || tipo == 4 ? 1 : tipo == 5 ? 3 : 4;
			if (tipo == 3) {  // nuvens: uma textura, duas a trocar, ou uma a sumir
				const auto vazia = *reinterpret_cast<void**>(mundo::Rva(0x6541FE0));
				const auto t0 = *reinterpret_cast<void**>(p + 0x80), t1 = *reinterpret_cast<void**>(p + 0x88);
				jeito = *reinterpret_cast<const float*>(p + 0xA0) <= 0 ? 5 : t0 != vazia && t1 != vazia ? 6 : 7;
			}
			auto& w = a_o->world.translate;
			const auto x = w.x, y = w.y, z = w.z;
			w.x += a_d[0], w.y += a_d[1], w.z += a_d[2];
			alignas(16) std::byte passo[0x60]{};
			Fn<void*(void*, void*, void*, void*, std::uint32_t, std::uint8_t, void**)>(0x287D2E0)(passo, *reinterpret_cast<void**>(mundo::Rva(0x67329C0)), p, g, jeito, 0, nullptr);
			Fn<bool(void*, std::uint32_t, bool)>(0x287F770)(passo, jeito, false);
			Fn<void(void*)>(0x287D350)(passo);
			w.x = x, w.y = y, w.z = z;
			++pintou;
			return;
		}
		for (std::uint16_t i = 0; i < 64; ++i) {
			CeuDesce(Filho(a_o, i), a_d, a_nivel + 1);
		}
	}

	static void Copia(ID3D11DeviceContext* ctx, Microsoft::WRL::ComPtr<ID3D11Texture2D>& a_para)
	{
		Microsoft::WRL::ComPtr<ID3D11RenderTargetView> v;
		Microsoft::WRL::ComPtr<ID3D11Resource> r;
		Microsoft::WRL::ComPtr<ID3D11Texture2D> t;
		Microsoft::WRL::ComPtr<ID3D11Device> d;
		ctx->OMGetRenderTargets(1, &v, nullptr);
		if (!v) {
			return;
		}
		v->GetResource(&r);
		D3D11_TEXTURE2D_DESC e{};
		if (FAILED(r.As(&t))) {
			return;
		}
		t->GetDesc(&e);
		formato = e.Format;
		D3D11_RENDER_TARGET_VIEW_DESC ve{};
		v->GetDesc(&ve);
		reto = ve.Format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB && ve.Format != DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
		if (e.Width < L || e.Height < A || e.SampleDesc.Count != 1) {
			return;
		}
		e.Width = L;
		e.Height = A;
		e.MipLevels = e.ArraySize = 1;
		e.Usage = D3D11_USAGE_STAGING;
		e.BindFlags = e.MiscFlags = 0;
		e.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		ctx->GetDevice(&d);
		if (SUCCEEDED(d->CreateTexture2D(&e, nullptr, &a_para))) {
			const D3D11_BOX b{ 0, 0, 0, L, A, 1 };
			ctx->CopySubresourceRegion(a_para.Get(), 0, 0, 0, 0, t.Get(), 0, &b);
		}
	}

	static void Parada(void*) {}  // a camera ja esta no lugar: a do mapa subiria para o ceu

	static bool Tira(const Pedido& a_p)
	{
		const auto c = ator(a_p.quem);
		const auto j = RE::PlayerCharacter::GetSingleton();
		const auto cel = c ? Fn<RE::NiAVObject*(void*)>(0x3B30F0)(c->parentCell) : nullptr;
		const auto tela = *reinterpret_cast<const RE::NiAVObject* const*>(mundo::Rva(0x6723238));
		if (!c || !j || !c->parentCell || !c->Get3D() || !cel || !cel->parent || !tela) {
			return false;
		}
		const auto olho = [](const RE::Actor* a_a) {
			V3 o{}, d{};
			a_a->GetEyeVector(o, d, false);
			const auto& p = a_a->data.location;
			return Mede({ o.x - p.x, o.y - p.y, o.z - p.z }) < 400 ? o : V3{ p.x, p.y, p.z + 100 };
		};
		auto de = olho(c);
		V3 para;
		float abre = 1.2F;  // radianos, de lado a lado
		float perto = 4.0F;
		const bool espelho = a_p.alvo == Alvo::kEu;
		if (espelho) {
			// A camera fica na frente dele, virada para ele. O plano de perto corta o que houver no meio: parede, porta, outra pessoa.
			const auto& b = c->Get3D()->worldBound;
			const auto r = std::clamp(b.fRadius, 40.0F, 250.0F);
			const auto& p = c->data.location;
			const bool longe = Mede({ b.center.x - p.x, b.center.y - p.y, b.center.z - p.z }) > 300;
			para = longe ? V3{ p.x, p.y, p.z + 66 } : b.center;
			abre = 0.9F;
			const auto d = r * 1.05F / std::sin(abre * 0.5F * 0.78F);  // cabe tambem na altura, que e menor
			const auto z = c->data.angle.z;
			de = { para.x + std::sin(z) * d, para.y + std::cos(z) * d, para.z + d * 0.12F };
			perto = std::max(4.0F, d - r * 1.2F);
		} else if (a_p.alvo == Alvo::kJogador) {
			// Pelos pes, nunca pelos olhos: para o jogador, o jogo pode responder com a camera, que fica atras dele. Uns 130 de altura.
			const auto pe = j->data.location;
			para = { pe.x, pe.y, pe.z + 66 };
			// O corpo inteiro com folga, mesmo de longe.
			const auto longe = std::max(Mede({ para.x - de.x, para.y - de.y, para.z - de.z }), 1.0F);
			abre = std::clamp(2 * std::atan(120.0F / longe), 0.25F, 1.5F);
		} else {
			const auto& m = tela->world;
			const auto& f = m.rotate.entry[0].v;
			if (a_p.alvo == Alvo::kAdiante) {
				// O ponto que o jogador olha, visto dali. Se for o proprio companion, ou longe demais, vale so a direcao.
				const auto o = mundo::OndeOlha(const_cast<RE::PlayerCharacter*>(j));
				const auto p = o ? o->raio.Ponto() : aponta::P{};
				const bool ve = o && o->raio.bateu && o->em.get() != c && Mede({ p.x - de.x, p.y - de.y, p.z - de.z }) > 120;
				para = ve ? V3{ p.x, p.y, p.z } : V3{ m.translate.x + f.x * 1500, m.translate.y + f.y * 1500, m.translate.z + f.z * 1500 };
			} else {
				const auto a = a_p.alvo;
				const auto g = std::atan2(f.x, f.y) + (a == Alvo::kDireita ? 1.5708F : a == Alvo::kEsquerda ? -1.5708F : a == Alvo::kAtras ? 3.14159F : 0.0F);
				const auto h = a == Alvo::kCima ? 0.87F : a == Alvo::kBaixo ? -0.96F : 0.0F;  // 50 graus acima, 55 abaixo
				para = { de.x + std::sin(g) * std::cos(h) * 1500, de.y + std::cos(g) * std::cos(h) * 1500, de.z + std::sin(h) * 1500 };
				abre = a == Alvo::kCima ? 1.7F : 1.5F;
			}
		}
		// Cada linha da camera e um eixo dela no mundo: frente, cima, direita.
		const auto frente = Unidade({ para.x - de.x, para.y - de.y, para.z - de.z });
		const auto direita = Unidade(std::abs(frente.z) > 0.99F ? V3{ 1, 0, 0 } : Cruz(frente, { 0, 0, 1 }));
		const auto cima = Cruz(direita, frente);

		alignas(16) static std::byte mapa[0x400];
		std::memset(mapa, 0, sizeof(mapa));
		Fn<void*(void*, bool)>(0x1DCDE0)(mapa, false);
		auto* const cam = mapa + 0x1A0;
		static std::uintptr_t tabela[8];
		std::memcpy(tabela, *reinterpret_cast<const std::uintptr_t* const*>(cam), sizeof(tabela));
		tabela[3] = reinterpret_cast<std::uintptr_t>(&Parada);  // so nesta camera, que some ja a seguir
		*reinterpret_cast<const std::uintptr_t**>(cam) = tabela;
		const V3 maior{ de.x + 10000, de.y + 10000, de.z + 10000 }, menor{ de.x - 10000, de.y - 10000, de.z - 10000 };
		std::memcpy(cam + 0x38, &maior, 12);
		std::memcpy(cam + 0x44, &menor, 12);
		const auto no = *reinterpret_cast<RE::NiAVObject**>(cam + 0x20);
		const auto meio = std::tan(abre / 2);
		const Lente f{ -meio, meio, meio * A / L, -meio * A / L, perto, 20000.0F, false };
		lente = f;
		MedeCeu(frente, cima, direita, meio);
		Fn<void(void*, const Lente*)>(0x1BAC520)(*reinterpret_cast<void**>(cam + 0x58), &f);
		no->local.rotate.entry[0].v = { frente.x, frente.y, frente.z, 0 };
		no->local.rotate.entry[1].v = { cima.x, cima.y, cima.z, 0 };
		no->local.rotate.entry[2].v = { direita.x, direita.y, direita.z, 0 };
		no->local.translate = de;
		Atualiza u;
		Fn<void(void*, Atualiza*)>(0x1BA3BE0)(no, &u);

		raiz = cel->parent;
		// No espelho os papeis trocam: some o jogador, que pode estar no meio, e aparece ele.
		eu = espelho ? j->Get3D(false) : c->Get3D();
		outro = espelho ? c->Get3D() : j->Get3D(false);
		fora = c->parentCell->IsExterior();
		copia.Reset();
		copiaCeu.Reset();
		formato = pintou = 0;
		auto& nevoa = *reinterpret_cast<bool*>(mundo::Rva(0x36DA580));  // o que falta explorar no mapa: nao e coisa que se veja
		const auto antes = std::exchange(nevoa, false);
		{
			const auto pc = RE::PlayerCamera::GetSingleton();
			const bool primeira = !espelho && pc && pc->currentState && pc->currentState->id == RE::CameraState::kFirstPerson;
			bool pendurado = false;
			for (const RE::NiAVObject* p = outro; p; p = p->parent) {
				pendurado = pendurado || p == raiz;
			}
			const bool sumido = outro && outro->GetAppCulled();
			const Inteiro corpo(outro, primeira);
			logger::info("vista: {} a {:.0f}, {} pessoa, {} pecas, {} na cena, {}, opacidade {:.2f}, {} partes escondidas", espelho ? "ele mesmo" : "jogador", espelho ? Mede({ para.x - de.x, para.y - de.y, para.z - de.z }) : Mede({ j->data.location.x - de.x, j->data.location.y - de.y, j->data.location.z - de.z }),
				primeira ? "primeira" : "terceira", corpo.pecas, pendurado ? "esta" : "nao esta", sumido ? "escondido" : "visivel", corpo.menor, corpo.escondidos.size());
			tirando = true;
			Fn<void*(void*, bool)>(0x1DD040)(mapa, false);
			tirando = false;
		}
		nevoa = antes;
		if (fora) {
			logger::info("vista: ceu com {} pecas, a {:.0f} {:.0f} {:.0f} da camera, brilho {:.2f}", pintou, ceuEm[0], ceuEm[1], ceuEm[2], ceuBrilho);
		}
		raiz = nullptr;
		eu = outro = nullptr;
		Fn<void(void*)>(0x1DCF80)(mapa);
		return copia != nullptr;
	}

	// As cores do ceu neste clima e nesta hora, para onde nada foi desenhado.
	static void MedeCeu(const V3& a_f, const V3& a_c, const V3& a_d, float a_meio)
	{
		meio2 = a_meio * a_meio;
		fz = a_f.z, cz = a_c.z * a_meio * A / L, dz = a_d.z * a_meio;
		if (const auto c = Ceu()) {
			const auto cor = reinterpret_cast<const float*>(c + 0xA8);
			for (int i = 0; i < 3; ++i) {
				alto[i] = cor[i], medio[i] = cor[7 * 3 + i], raso[i] = cor[8 * 3 + i];
			}
		}
	}
	static void CorDoCeu(UINT a_x, UINT a_y, char* a_s)
	{
		const auto u = 2.0F * static_cast<float>(a_x) / L - 1, v = 1 - 2.0F * static_cast<float>(a_y) / A;
		const auto r = u * dz, t = v * cz;
		const auto h = std::clamp((fz + r + t) / std::sqrt(1 + (u * u + v * v * 0.5625F) * meio2), 0.0F, 1.0F);
		const auto &p = h < 0.2F ? raso : medio, &q = h < 0.2F ? medio : alto;
		const auto k = h < 0.2F ? h / 0.2F : std::min((h - 0.2F) / 0.5F, 1.0F);
		for (int i = 0; i < 3; ++i) {
			a_s[2 - i] = static_cast<char>(std::clamp(p[i] + (q[i] - p[i]) * k, 0.0F, 1.0F) * 255.0F);
		}
	}

	static void Quadro()
	{
		if (const auto f = fase.load(std::memory_order_relaxed)) {
			Pedido p;
			{
				std::scoped_lock l(trava);
				p = pedido;
			}
			if (GetTickCount64() > p.ate) {
				fase = 0;
				copia.Reset();
				copiaCeu.Reset();
				logger::warn("vista: passou da hora");
				Entrega(p.id, {});
			} else if (f == 1) {
				LARGE_INTEGER a, b, q;
				QueryPerformanceFrequency(&q);
				QueryPerformanceCounter(&a);
				const bool ok = Tira(p);
				QueryPerformanceCounter(&b);
				logger::info("vista: {} de {:X}, formato {}, {:.2f} ms", ok ? "tirada" : "nao saiu", p.quem, formato, static_cast<double>(b.QuadPart - a.QuadPart) * 1000.0 / static_cast<double>(q.QuadPart));
				fase = ok ? 2 : 0;
				if (!ok) {
					Entrega(p.id, {});
				}
			} else {
				Recolhe(p.id);
			}
		}
		Fn<void()>(0x2857710)();
	}

	// Nos quadros seguintes, quando a placa terminar: nunca a espera dela.
	static void Recolhe(std::uint32_t a_id)
	{
		const auto ctx = *reinterpret_cast<ID3D11DeviceContext**>(mundo::Rva(0x61DDC60));
		D3D11_MAPPED_SUBRESOURCE m{};
		const auto h = ctx->Map(copia.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m);
		if (h == DXGI_ERROR_WAS_STILL_DRAWING) {
			return;
		}
		D3D11_MAPPED_SUBRESOURCE mc{};
		if (copiaCeu) {
			const auto hc = ctx->Map(copiaCeu.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mc);
			if (FAILED(hc)) {
				if (hc == DXGI_ERROR_WAS_STILL_DRAWING && SUCCEEDED(h)) {
					ctx->Unmap(copia.Get(), 0);
					return;
				}
				mc.pData = nullptr;
			}
		}
		std::string b;
		const bool rgba = formato == DXGI_FORMAT_R8G8B8A8_UNORM || formato == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		if (SUCCEEDED(h)) {
			if (rgba || formato == DXGI_FORMAT_B8G8R8A8_UNORM || formato == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) {
				b.resize(static_cast<std::size_t>(L) * A * 3);
				auto* s = b.data();
				static const auto claro = [] {
					std::array<char, 256> t{};
					for (int i = 0; i < 256; ++i) {
						t[i] = static_cast<char>(std::pow(static_cast<float>(i) / 255.0F, 1 / 2.2F) * 255.0F + 0.5F);
					}
					return t;
				}();
				int vazios = 0, pintados = 0;
				for (UINT y = 0; y < A; ++y) {
					const auto* p = static_cast<const char*>(m.pData) + static_cast<std::size_t>(m.RowPitch) * y;
					for (UINT x = 0; x < L; ++x, p += 4, s += 3) {
						if (!(p[0] | p[1] | p[2] | p[3])) {  // nada desenhado ali: ceu, ou longe demais
							++vazios;
							const auto* c = mc.pData ? static_cast<const unsigned char*>(mc.pData) + static_cast<std::size_t>(mc.RowPitch) * y + static_cast<std::size_t>(x) * 4 : nullptr;
							if (!fora) {
								s[0] = s[1] = s[2] = 45;
							} else if (c && (c[0] | c[1] | c[2])) {
								++pintados;
								const unsigned char q[3]{ c[rgba ? 2 : 0], c[1], c[rgba ? 0 : 2] };
								for (int i = 0; i < 3; ++i) {
									s[i] = reto ? claro[q[i]] : static_cast<char>(q[i]);
								}
							} else {
								CorDoCeu(x, y, s);
							}
						} else {
							s[0] = p[rgba ? 2 : 0];
							s[1] = p[1];
							s[2] = p[rgba ? 0 : 2];
						}
					}
				}
				logger::info("vista: {}% vazio, {}% ceu desenhado", vazios * 100 / static_cast<int>(L * A), pintados * 100 / static_cast<int>(L * A));
			}
			ctx->Unmap(copia.Get(), 0);
		}
		if (mc.pData) {
			ctx->Unmap(copiaCeu.Get(), 0);
		}
		copia.Reset();
		copiaCeu.Reset();
		fase = 0;
		Entrega(a_id, std::move(b));
	}

	static void Entrega(std::uint32_t a_id, std::string a_b)
	{
		std::thread([a_id, b = std::move(a_b)]() mutable { aoSair(a_id, std::move(b)); }).detach();
	}

	static inline bool ligada{ false };
	static inline std::atomic<int> fase{ 0 };  // 1 = pedida, 2 = a placa esta terminando
	static inline std::mutex trava;
	static inline Pedido pedido;
	// So no fio que desenha.
	static inline bool tirando{ false }, fora{ true };
	static inline int formato{ 0 }, pintou{ 0 };
	static inline bool ceuQuebrou{ false }, reto{ true };
	static inline Lente lente{};
	static inline float ceuEm[3]{}, ceuBrilho{ 0 }, fz{ 0 }, cz{ 0 }, dz{ 0 }, meio2{ 1 };
	static inline float alto[3]{ 0.35F, 0.5F, 0.7F }, medio[3]{ 0.5F, 0.6F, 0.75F }, raso[3]{ 0.67F, 0.76F, 0.84F };
	static inline RE::NiAVObject *raiz{ nullptr }, *eu{ nullptr }, *outro{ nullptr };
	static inline Microsoft::WRL::ComPtr<ID3D11Texture2D> copia, copiaCeu;
};
