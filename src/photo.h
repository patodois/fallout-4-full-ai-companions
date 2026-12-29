#pragma once
// The companion's view: a camera in their eyes, which only exists while the image is taken.
// It is the one of the game's local map (LocalMapRenderer, 1DCDE0), made as in the console command that saves the map: it is born, draws, is gone.
// It draws only the colors, with no light, shadow or effects, and here in a 640x480 corner of the target. It runs at the same point of the frame where the
// game draws the Pip-Boy map, after the world and before the menus. Outside that, the cost is one read per frame.
#include "world.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <functional>
#include <mutex>
#include <optional>
#include <string_view>
#include <thread>
#include <vector>

class Photo
{
public:
	static constexpr UINT L = 640, A = 480;
	// Any thread. Empty = it did not work.
	static inline std::function<void(std::uint32_t a_id, std::string a_bgr)> onExit;
	static inline std::function<RE::Actor*(std::uint32_t)> actor;

	enum class Target
	{
		kAhead,  // what the player is looking at
		kPlayerId,
		kMe,  // themselves, from the front, as in a mirror
		// From where the player looks, but from their eyes.
		kUp,
		kLow,
		kLeftHand,
		kRightSide,
		kBehind
	};
	static Target Which(std::string_view a_t)
	{
		constexpr std::pair<std::string_view, Target> T[]{ { "player", Target::kPlayerId }, { "self", Target::kMe }, { "up", Target::kUp }, { "down", Target::kLow }, { "left", Target::kLeftHand }, { "right", Target::kRightSide }, { "behind", Target::kBehind } };
		for (const auto& [n, a] : T) {
			if (n == a_t) {
				return a;
			}
		}
		return Target::kAhead;
	}
	static inline std::atomic<bool> withSky{ true };
	static void Ask(std::uint32_t a_id, std::uint32_t a_whom, Target a_target)
	{
		if (!poweredOn) {
			return onExit(a_id, {});
		}
		{
			std::scoped_lock l(guard);
			request = { a_id, a_whom, a_target, GetTickCount64() + 2500 };
		}
		phase = 1;
	}

	static bool TurnOn()
	{
		struct Period
		{
			std::uintptr_t where, before;
			void* fresh;
		};
		const Period p[]{ { 0x1DD6B8, 0x281ADE0, &Join }, { 0x1DE7E1, 0x1D31B20, &Crop }, { 0x1DD754, 0x1DE700, &Scene }, { 0xD3CD76, 0x2857710, &Packet } };
		for (const auto& x : p) {  // all or nothing: another mod may have touched it
			const auto i = reinterpret_cast<const std::uint8_t*>(world::Rva(x.where));
			std::int32_t d = 0;
			std::memcpy(&d, i + 1, 4);
			if (*i != 0xE8 || reinterpret_cast<std::uintptr_t>(i) + 5 + d != world::Rva(x.before)) {
				return false;
			}
		}
		for (const auto& x : p) {
			F4SE::GetTrampoline().write_call<5>(world::Rva(x.where), x.fresh);
		}
		return poweredOn = true;
	}

private:
	using V3 = RE::NiPoint3;
	struct Request
	{
		std::uint32_t id{ 0 }, whom{ 0 };
		Target target{ Target::kAhead };
		std::uint64_t until{ 0 };
	};
	struct Lens  // NiFrustum
	{
		float leftSide, dir, up, low, nearby, farAway;
		bool flat;
	};
	struct Update  // NiUpdateData
	{
		float t{ 0 };
		void* camera{ nullptr };
		std::uint32_t signs{ 0 }, drawAll{ 0 }, background{ 0 };
	};
	template <class F>
	static F* Fn(std::uintptr_t a_r)
	{
		return reinterpret_cast<F*>(world::Rva(a_r));
	}
	static float Measure(const V3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
	static V3 Unit(const V3& a)
	{
		const auto m = std::max(Measure(a), 0.0001F);
		return { a.x / m, a.y / m, a.z / m };
	}
	static V3 Cross(const V3& a, const V3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }

	static RE::NiAVObject* Child(RE::NiAVObject* a_n, std::uint16_t a_i)
	{
		const auto n = a_n ? a_n->IsNode() : nullptr;
		const auto b = reinterpret_cast<const std::byte*>(n);
		return n && a_i < *reinterpret_cast<const std::uint16_t*>(b + 0x132) ? (*reinterpret_cast<RE::NiAVObject* const* const*>(b + 0x128))[a_i] : nullptr;
	}
	// While it lasts: shows or hides a branch of the scene, and then goes back to what it was.
	struct Display
	{
		Display(RE::NiAVObject* a_that, bool a_vanishes) :
			o(a_that), before(a_that && a_that->GetAppCulled())
		{
			if (o) {
				o->SetAppCulled(a_vanishes);
			}
		}
		~Display()
		{
			if (o) {
				o->SetAppCulled(before);
			}
		}
		Display(const Display&) = delete;
		Display& operator=(const Display&) = delete;
		RE::NiAVObject* o;
		bool before;
	};

	// The map only draws terrain and buildings. Here people (branch 0) and loose objects (branch 4) of each loaded cell go in too.
	static void Join(void* a_camera, RE::NiAVObject* a_scene, void* a_filter, bool a_b)
	{
		const auto game = Fn<void(void*, RE::NiAVObject*, void*, bool)>(0x281ADE0);
		game(a_camera, a_scene, a_filter, a_b);
		if (!takingOut) {
			return;
		}
		const Display he(me, true);
		std::optional<Display> playerId;
		playerId.emplace(other, true);  // their body goes apart, at the end: it does not always hang on the cell
		for (std::uint16_t i = 0; i < 400; ++i) {
			const auto cell = Child(root, i);
			for (const std::uint16_t r : { std::uint16_t{ 0 }, std::uint16_t{ 4 } }) {
				if (const auto n = Child(cell, r)) {
					const Display m(n, false);
					game(a_camera, n, a_filter, false);
				}
			}
		}
		playerId.emplace(other, false);
		if (other) {
			game(a_camera, other, a_filter, false);
		}
	}

	// In first person, or with the camera right on them, the game makes the player's body transparent, and what is transparent does not enter the photo.
	// Here it stays whole while this lasts. The arms and the head a first-person mod hides come back too.
	struct Whole
	{
		Whole(RE::NiAVObject* a_root, bool a_firstOne)
		{
			GoDown(a_root, a_firstOne, 0);
		}
		~Whole()
		{
			for (const auto& [p, v] : fades) {
				*p = v;
			}
			for (const auto o : hiddenOnes) {
				o->SetAppCulled(true);
			}
		}
		Whole(const Whole&) = delete;
		Whole& operator=(const Whole&) = delete;

		void GoDown(RE::NiAVObject* a_that, bool a_firstOne, int a_levelOf)
		{
			if (!a_that || a_levelOf > 60) {
				return;
			}
			if (a_that->IsFadeNode()) {
				const auto f = reinterpret_cast<float*>(reinterpret_cast<std::byte*>(a_that) + 0x1A0);  // fCurrentFade, fCurrentDecalFade
				smallest = std::min(smallest, *f);
				for (const auto p : { f, f + 1 }) {
					fades.emplace_back(p, *p);
					*p = 1.0F;
				}
			}
			if (a_levelOf && a_that->GetAppCulled()) {
				if (!a_firstOne || std::string_view(a_that->name.c_str()).find("Weapon") != std::string_view::npos) {
					return;
				}
				a_that->SetAppCulled(false);
				hiddenOnes.push_back(a_that);
			}
			pieces += a_that->IsGeometry() ? 1 : 0;
			for (std::uint16_t i = 0; i < 400; ++i) {
				const auto n = a_that->IsNode();
				if (!n || i >= *reinterpret_cast<const std::uint16_t*>(reinterpret_cast<const std::byte*>(n) + 0x132)) {
					break;
				}
				GoDown(Child(a_that, i), a_firstOne, a_levelOf + 1);
			}
		}
		std::vector<std::pair<float*, float>> fades;
		std::vector<RE::NiAVObject*> hiddenOnes;
		float smallest{ 1.0F };
		int pieces{ 0 };
	};
	static void Crop(void* a_targets)
	{
		takingOut ? Fn<void(void*, std::uint32_t, std::uint32_t)>(0x1D31A60)(a_targets, L, A) : Fn<void(void*)>(0x1D31B20)(a_targets);
	}
	static void Scene(void* a_camera, void* a_accumulate, int a_colorOf, int a_normalOne, int a_background)
	{
		Fn<void(void*, void*, int, int, int)>(0x1DE700)(a_camera, a_accumulate, a_colorOf, a_normalOne, a_background);
		const auto ctx = takingOut ? *reinterpret_cast<ID3D11DeviceContext**>(world::Rva(0x61DDC60)) : nullptr;
		if (!ctx || ctx->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE) {
			return;
		}
		CopyOf(ctx, copyOf);
		// The sky goes over the same target, and only shows in the photo where the first copy was empty.
		if (copyOf && outside && withSky && !skyBroke) {
			paintedIt = 0;
			if (!PaintSky(a_camera)) {
				skyBroke = true;
				logger::warn("view: the sky cannot be drawn; only its color stays");
			} else if (paintedIt) {
				CopyOf(ctx, copySky);
			}
		}
	}

	static std::byte* Sky() { return *reinterpret_cast<std::byte**>(world::Rva(0x59DB980)); }

	static bool PaintSky(void* a_camera)
	{
		__try {
			WholeSky(a_camera);
			return true;
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			return false;
		}
	}
	// The pieces of the sky, one by one, as the game does with the sun to know whether it is covered (282EBB0). Only plain values here: see PaintSky.
	static void WholeSky(void* a_camera)
	{
		const auto c = Sky();
		const auto r = c ? *reinterpret_cast<RE::NiAVObject**>(c + 0x08) : nullptr;
		const auto screen = *reinterpret_cast<const RE::NiAVObject* const*>(world::Rva(0x6723238));
		if (!r || !screen || *reinterpret_cast<const std::uint32_t*>(c + 0x36C) != 3) {  // 3 = whole sky
			return;
		}
		const auto cam = static_cast<RE::NiAVObject*>(a_camera);
		const auto &o = cam->world.translate, &m = screen->world.translate, &z = r->world.translate;
		// It moves with the player's camera: here it goes to theirs.
		const bool together = std::abs(z.x - m.x) + std::abs(z.y - m.y) + std::abs(z.z - m.z) < 6000.0F;
		const auto& b = together ? m : z;
		const float d[3]{ o.x - b.x, o.y - b.y, o.z - b.z };
		skyAt[0] = z.x - m.x, skyAt[1] = z.y - m.y, skyAt[2] = z.z - m.z;
		auto farAway = lens;
		farAway.farAway = 2000000.0F;
		Fn<void(void*, const Lens*)>(0x1BAC520)(a_camera, &farAway);
		Fn<void(void*, const void*, bool, float, float)>(0x1D215C0)(reinterpret_cast<void*>(world::Rva(0x6541EF0)), a_camera, false, 0.0F, 1.0F);
		const auto hdr = *reinterpret_cast<std::byte**>(world::Rva(0x67220E8));
		auto* const brightness = hdr ? reinterpret_cast<float*>(hdr + 0x9C) : nullptr;
		const auto before = brightness ? *brightness : 0.0F;
		skyBrightness = before;
		if (brightness) {
			*brightness = 1.0F;
		}
		SkyDown(r, d, 0);
		if (brightness) {
			*brightness = before;
		}
		Fn<void()>(0x287FBB0)();
	}
	static void SkyDown(RE::NiAVObject* a_that, const float (&a_d)[3], int a_levelOf)
	{
		if (!a_that || a_levelOf > 12 || a_that->GetAppCulled()) {
			return;
		}
		if (const auto g = reinterpret_cast<std::byte*>(a_that->IsGeometry())) {
			const auto p = *reinterpret_cast<std::byte**>(g + 0x138);
			if (!p || !*reinterpret_cast<void**>(g + 0x148) || *reinterpret_cast<std::uintptr_t*>(p) != RE::VTABLE::BSSkyShaderProperty[0].address()) {
				return;
			}
			const auto kind = *reinterpret_cast<const std::int32_t*>(p + 0xA8);
			if (kind == 1 || kind == 7) {  // glare over everything, and the mask of the moon
				return;
			}
			std::uint32_t manner = kind == 2 || kind == 4 ? 1 : kind == 5 ? 3 : 4;
			if (kind == 3) {  // clouds: one texture, two changing over, or one fading
				const auto emptyOne = *reinterpret_cast<void**>(world::Rva(0x6541FE0));
				const auto t0 = *reinterpret_cast<void**>(p + 0x80), t1 = *reinterpret_cast<void**>(p + 0x88);
				manner = *reinterpret_cast<const float*>(p + 0xA0) <= 0 ? 5 : t0 != emptyOne && t1 != emptyOne ? 6 : 7;
			}
			auto& w = a_that->world.translate;
			const auto x = w.x, y = w.y, z = w.z;
			w.x += a_d[0], w.y += a_d[1], w.z += a_d[2];
			alignas(16) std::byte step[0x60]{};
			Fn<void*(void*, void*, void*, void*, std::uint32_t, std::uint8_t, void**)>(0x287D2E0)(step, *reinterpret_cast<void**>(world::Rva(0x67329C0)), p, g, manner, 0, nullptr);
			Fn<bool(void*, std::uint32_t, bool)>(0x287F770)(step, manner, false);
			Fn<void(void*)>(0x287D350)(step);
			w.x = x, w.y = y, w.z = z;
			++paintedIt;
			return;
		}
		for (std::uint16_t i = 0; i < 64; ++i) {
			SkyDown(Child(a_that, i), a_d, a_levelOf + 1);
		}
	}

	static void CopyOf(ID3D11DeviceContext* ctx, Microsoft::WRL::ComPtr<ID3D11Texture2D>& a_stop)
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
		formatOf = e.Format;
		D3D11_RENDER_TARGET_VIEW_DESC see{};
		v->GetDesc(&see);
		straight = see.Format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB && see.Format != DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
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
		if (SUCCEEDED(d->CreateTexture2D(&e, nullptr, &a_stop))) {
			const D3D11_BOX b{ 0, 0, 0, L, A, 1 };
			ctx->CopySubresourceRegion(a_stop.Get(), 0, 0, 0, 0, t.Get(), 0, &b);
		}
	}

	static void Stopping(void*) {}  // the camera is already in place: the map's own would rise to the sky

	static bool TakeOut(const Request& a_p)
	{
		const auto c = actor(a_p.whom);
		const auto j = RE::PlayerCharacter::GetSingleton();
		const auto cell = c ? Fn<RE::NiAVObject*(void*)>(0x3B30F0)(c->parentCell) : nullptr;
		const auto screen = *reinterpret_cast<const RE::NiAVObject* const*>(world::Rva(0x6723238));
		if (!c || !j || !c->parentCell || !c->Get3D() || !cell || !cell->parent || !screen) {
			return false;
		}
		const auto eye = [](const RE::Actor* a_it) {
			V3 o{}, d{};
			a_it->GetEyeVector(o, d, false);
			const auto& p = a_it->data.location;
			return Measure({ o.x - p.x, o.y - p.y, o.z - p.z }) < 400 ? o : V3{ p.x, p.y, p.z + 100 };
		};
		auto origin = eye(c);
		V3 stop;
		float open = 1.2F;  // radians, from side to side
		float nearby = 4.0F;
		const bool mirror = a_p.target == Target::kMe;
		if (mirror) {
			// The camera is in front of them, turned to them. The near plane cuts whatever is in the middle: a wall, a door, another person.
			const auto& b = c->Get3D()->worldBound;
			const auto r = std::clamp(b.fRadius, 40.0F, 250.0F);
			const auto& p = c->data.location;
			const bool farAway = Measure({ b.center.x - p.x, b.center.y - p.y, b.center.z - p.z }) > 300;
			stop = farAway ? V3{ p.x, p.y, p.z + 66 } : b.center;
			open = 0.9F;
			const auto d = r * 1.05F / std::sin(open * 0.5F * 0.78F);  // it also fits in the height, which is smaller
			const auto z = c->data.angle.z;
			origin = { stop.x + std::sin(z) * d, stop.y + std::cos(z) * d, stop.z + d * 0.12F };
			nearby = std::max(4.0F, d - r * 1.2F);
		} else if (a_p.target == Target::kPlayerId) {
			// By the feet, never by the eyes: for the player, the game may answer with the camera, which is behind them. About 130 tall.
			const auto pe = j->data.location;
			stop = { pe.x, pe.y, pe.z + 66 };
			// The whole body with room to spare, even from afar.
			const auto farAway = std::max(Measure({ stop.x - origin.x, stop.y - origin.y, stop.z - origin.z }), 1.0F);
			open = std::clamp(2 * std::atan(120.0F / farAway), 0.25F, 1.5F);
		} else {
			const auto& m = screen->world;
			const auto& f = m.rotate.entry[0].v;
			if (a_p.target == Target::kAhead) {
				// The point the player looks at, seen from there. If it is the companion themselves, or too far, only the direction counts.
				const auto o = world::WhereLooking(const_cast<RE::PlayerCharacter*>(j));
				const auto p = o ? o->radius.Period() : pointTo::P{};
				const bool see = o && o->radius.hitIt && o->insideOf.get() != c && Measure({ p.x - origin.x, p.y - origin.y, p.z - origin.z }) > 120;
				stop = see ? V3{ p.x, p.y, p.z } : V3{ m.translate.x + f.x * 1500, m.translate.y + f.y * 1500, m.translate.z + f.z * 1500 };
			} else {
				const auto a = a_p.target;
				const auto g = std::atan2(f.x, f.y) + (a == Target::kRightSide ? 1.5708F : a == Target::kLeftHand ? -1.5708F : a == Target::kBehind ? 3.14159F : 0.0F);
				const auto h = a == Target::kUp ? 0.87F : a == Target::kLow ? -0.96F : 0.0F;  // 50 degrees up, 55 down
				stop = { origin.x + std::sin(g) * std::cos(h) * 1500, origin.y + std::cos(g) * std::cos(h) * 1500, origin.z + std::sin(h) * 1500 };
				open = a == Target::kUp ? 1.7F : 1.5F;
			}
		}
		// Each row of the camera is one of its axes in the world: front, up, right.
		const auto front = Unit({ stop.x - origin.x, stop.y - origin.y, stop.z - origin.z });
		const auto rightSide = Unit(std::abs(front.z) > 0.99F ? V3{ 1, 0, 0 } : Cross(front, { 0, 0, 1 }));
		const auto up = Cross(rightSide, front);

		alignas(16) static std::byte mapOf[0x400];
		std::memset(mapOf, 0, sizeof(mapOf));
		Fn<void*(void*, bool)>(0x1DCDE0)(mapOf, false);
		auto* const cam = mapOf + 0x1A0;
		static std::uintptr_t table[8];
		std::memcpy(table, *reinterpret_cast<const std::uintptr_t* const*>(cam), sizeof(table));
		table[3] = reinterpret_cast<std::uintptr_t>(&Stopping);  // only on this camera, which is gone right after
		*reinterpret_cast<const std::uintptr_t**>(cam) = table;
		const V3 bigger{ origin.x + 10000, origin.y + 10000, origin.z + 10000 }, smallest{ origin.x - 10000, origin.y - 10000, origin.z - 10000 };
		std::memcpy(cam + 0x38, &bigger, 12);
		std::memcpy(cam + 0x44, &smallest, 12);
		const auto no = *reinterpret_cast<RE::NiAVObject**>(cam + 0x20);
		const auto middle = std::tan(open / 2);
		const Lens f{ -middle, middle, middle * A / L, -middle * A / L, nearby, 20000.0F, false };
		lens = f;
		MeasureSky(front, up, rightSide, middle);
		Fn<void(void*, const Lens*)>(0x1BAC520)(*reinterpret_cast<void**>(cam + 0x58), &f);
		no->local.rotate.entry[0].v = { front.x, front.y, front.z, 0 };
		no->local.rotate.entry[1].v = { up.x, up.y, up.z, 0 };
		no->local.rotate.entry[2].v = { rightSide.x, rightSide.y, rightSide.z, 0 };
		no->local.translate = origin;
		Update u;
		Fn<void(void*, Update*)>(0x1BA3BE0)(no, &u);

		root = cell->parent;
		// In the mirror the roles change: the player, who may be in the middle, goes out, and they appear.
		me = mirror ? j->Get3D(false) : c->Get3D();
		other = mirror ? c->Get3D() : j->Get3D(false);
		outside = c->parentCell->IsExterior();
		copyOf.Reset();
		copySky.Reset();
		formatOf = paintedIt = 0;
		auto& fog = *reinterpret_cast<bool*>(world::Rva(0x36DA580));  // what is left to explore on the map: not something one can see
		const auto before = std::exchange(fog, false);
		{
			const auto pc = RE::PlayerCamera::GetSingleton();
			const bool firstOne = !mirror && pc && pc->currentState && pc->currentState->id == RE::CameraState::kFirstPerson;
			bool hanging = false;
			for (const RE::NiAVObject* p = other; p; p = p->parent) {
				hanging = hanging || p == root;
			}
			const bool vanished = other && other->GetAppCulled();
			const Whole body(other, firstOne);
			logger::info("view: {} at {:.0f}, {} person, {} pieces, {} in the scene, {}, opacity {:.2f}, {} hidden parts", mirror ? "themselves" : "player", mirror ? Measure({ stop.x - origin.x, stop.y - origin.y, stop.z - origin.z }) : Measure({ j->data.location.x - origin.x, j->data.location.y - origin.y, j->data.location.z - origin.z }),
				firstOne ? "first" : "third", body.pieces, hanging ? "is" : "is not", vanished ? "hidden" : "visible", body.smallest, body.hiddenOnes.size());
			takingOut = true;
			Fn<void*(void*, bool)>(0x1DD040)(mapOf, false);
			takingOut = false;
		}
		fog = before;
		if (outside) {
			logger::info("view: sky with {} pieces, {:.0f} {:.0f} {:.0f} from the camera, brightness {:.2f}", paintedIt, skyAt[0], skyAt[1], skyAt[2], skyBrightness);
		}
		root = nullptr;
		me = other = nullptr;
		Fn<void(void*)>(0x1DCF80)(mapOf);
		return copyOf != nullptr;
	}

	// The colors of the sky in this weather and at this hour, for where nothing was drawn.
	static void MeasureSky(const V3& a_f, const V3& a_c, const V3& a_d, float a_middle)
	{
		middle2 = a_middle * a_middle;
		fz = a_f.z, cz = a_c.z * a_middle * A / L, dz = a_d.z * a_middle;
		if (const auto c = Sky()) {
			const auto colorOf = reinterpret_cast<const float*>(c + 0xA8);
			for (int i = 0; i < 3; ++i) {
				tall[i] = colorOf[i], medium[i] = colorOf[7 * 3 + i], shallow[i] = colorOf[8 * 3 + i];
			}
		}
	}
	static void SkyColor(UINT a_x, UINT a_y, char* a_s)
	{
		const auto u = 2.0F * static_cast<float>(a_x) / L - 1, v = 1 - 2.0F * static_cast<float>(a_y) / A;
		const auto r = u * dz, t = v * cz;
		const auto h = std::clamp((fz + r + t) / std::sqrt(1 + (u * u + v * v * 0.5625F) * middle2), 0.0F, 1.0F);
		const auto &p = h < 0.2F ? shallow : medium, &q = h < 0.2F ? medium : tall;
		const auto k = h < 0.2F ? h / 0.2F : std::min((h - 0.2F) / 0.5F, 1.0F);
		for (int i = 0; i < 3; ++i) {
			a_s[2 - i] = static_cast<char>(std::clamp(p[i] + (q[i] - p[i]) * k, 0.0F, 1.0F) * 255.0F);
		}
	}

	static void Packet()
	{
		if (const auto f = phase.load(std::memory_order_relaxed)) {
			Request p;
			{
				std::scoped_lock l(guard);
				p = request;
			}
			if (GetTickCount64() > p.until) {
				phase = 0;
				copyOf.Reset();
				copySky.Reset();
				logger::warn("view: too late");
				HandOver(p.id, {});
			} else if (f == 1) {
				LARGE_INTEGER a, b, q;
				QueryPerformanceFrequency(&q);
				QueryPerformanceCounter(&a);
				const bool ok = TakeOut(p);
				QueryPerformanceCounter(&b);
				logger::info("view: {} of {:X}, format {}, {:.2f} ms", ok ? "taken" : "did not come out", p.whom, formatOf, static_cast<double>(b.QuadPart - a.QuadPart) * 1000.0 / static_cast<double>(q.QuadPart));
				phase = ok ? 2 : 0;
				if (!ok) {
					HandOver(p.id, {});
				}
			} else {
				Gather(p.id);
			}
		}
		Fn<void()>(0x2857710)();
	}

	// In the next frames, when the card finishes: never waiting for it.
	static void Gather(std::uint32_t a_id)
	{
		const auto ctx = *reinterpret_cast<ID3D11DeviceContext**>(world::Rva(0x61DDC60));
		D3D11_MAPPED_SUBRESOURCE m{};
		const auto h = ctx->Map(copyOf.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m);
		if (h == DXGI_ERROR_WAS_STILL_DRAWING) {
			return;
		}
		D3D11_MAPPED_SUBRESOURCE mc{};
		if (copySky) {
			const auto hc = ctx->Map(copySky.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mc);
			if (FAILED(hc)) {
				if (hc == DXGI_ERROR_WAS_STILL_DRAWING && SUCCEEDED(h)) {
					ctx->Unmap(copyOf.Get(), 0);
					return;
				}
				mc.pData = nullptr;
			}
		}
		std::string b;
		const bool rgba = formatOf == DXGI_FORMAT_R8G8B8A8_UNORM || formatOf == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		if (SUCCEEDED(h)) {
			if (rgba || formatOf == DXGI_FORMAT_B8G8R8A8_UNORM || formatOf == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) {
				b.resize(static_cast<std::size_t>(L) * A * 3);
				auto* s = b.data();
				static const auto bright = [] {
					std::array<char, 256> t{};
					for (int i = 0; i < 256; ++i) {
						t[i] = static_cast<char>(std::pow(static_cast<float>(i) / 255.0F, 1 / 2.2F) * 255.0F + 0.5F);
					}
					return t;
				}();
				int blanks = 0, painted = 0;
				for (UINT y = 0; y < A; ++y) {
					const auto* p = static_cast<const char*>(m.pData) + static_cast<std::size_t>(m.RowPitch) * y;
					for (UINT x = 0; x < L; ++x, p += 4, s += 3) {
						if (!(p[0] | p[1] | p[2] | p[3])) {  // nothing drawn there: sky, or too far
							++blanks;
							const auto* c = mc.pData ? static_cast<const unsigned char*>(mc.pData) + static_cast<std::size_t>(mc.RowPitch) * y + static_cast<std::size_t>(x) * 4 : nullptr;
							if (!outside) {
								s[0] = s[1] = s[2] = 45;
							} else if (c && (c[0] | c[1] | c[2])) {
								++painted;
								const unsigned char q[3]{ c[rgba ? 2 : 0], c[1], c[rgba ? 0 : 2] };
								for (int i = 0; i < 3; ++i) {
									s[i] = straight ? bright[q[i]] : static_cast<char>(q[i]);
								}
							} else {
								SkyColor(x, y, s);
							}
						} else {
							s[0] = p[rgba ? 2 : 0];
							s[1] = p[1];
							s[2] = p[rgba ? 0 : 2];
						}
					}
				}
				logger::info("view: {}% empty, {}% drawn sky", blanks * 100 / static_cast<int>(L * A), painted * 100 / static_cast<int>(L * A));
			}
			ctx->Unmap(copyOf.Get(), 0);
		}
		if (mc.pData) {
			ctx->Unmap(copySky.Get(), 0);
		}
		copyOf.Reset();
		copySky.Reset();
		phase = 0;
		HandOver(a_id, std::move(b));
	}

	static void HandOver(std::uint32_t a_id, std::string a_b)
	{
		std::thread([a_id, b = std::move(a_b)]() mutable { onExit(a_id, std::move(b)); }).detach();
	}

	static inline bool poweredOn{ false };
	static inline std::atomic<int> phase{ 0 };  // 1 = requested, 2 = the card is finishing
	static inline std::mutex guard;
	static inline Request request;
	// Only on the thread that draws.
	static inline bool takingOut{ false }, outside{ true };
	static inline int formatOf{ 0 }, paintedIt{ 0 };
	static inline bool skyBroke{ false }, straight{ true };
	static inline Lens lens{};
	static inline float skyAt[3]{}, skyBrightness{ 0 }, fz{ 0 }, cz{ 0 }, dz{ 0 }, middle2{ 1 };
	static inline float tall[3]{ 0.35F, 0.5F, 0.7F }, medium[3]{ 0.5F, 0.6F, 0.75F }, shallow[3]{ 0.67F, 0.76F, 0.84F };
	static inline RE::NiAVObject *root{ nullptr }, *me{ nullptr }, *other{ nullptr };
	static inline Microsoft::WRL::ComPtr<ID3D11Texture2D> copyOf, copySky;
};
