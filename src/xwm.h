#pragma once
// As falas do jogo sao .fuz: labios + som WMA dentro de um RIFF (xWMA). O Windows ja sabe abrir WMA; aqui so se desembrulha.
#include "util.h"

#include <cstring>
#include <string>
#include <string_view>
#include <mfapi.h>
#include <mftransform.h>
#include <wmcodecdsp.h>
#include <wrl/client.h>
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "wmcodecdspuuid.lib")
#pragma comment(lib, "ole32.lib")

namespace xwm
{
	inline std::uint32_t U4(std::string_view b, std::size_t i)
	{
		std::uint32_t v = 0;
		if (i + 4 <= b.size()) {
			std::memcpy(&v, b.data() + i, 4);
		}
		return v;
	}

	// So a parte de som de um .fuz; qualquer outro arquivo volta como veio.
	inline std::string_view SemLabios(std::string_view b)
	{
		if (!b.starts_with("FUZE")) {
			return b;
		}
		const std::size_t i = 12 + static_cast<std::size_t>(U4(b, 8));
		return i < b.size() ? b.substr(i) : std::string_view{};
	}

	struct Partes
	{
		WAVEFORMATEX f{};
		std::string_view som;
	};

	inline Partes Abre(std::string_view b)
	{
		Partes p;
		if (b.size() < 12 || !b.starts_with("RIFF") || b.substr(8, 4) != "XWMA") {
			return p;
		}
		for (std::size_t i = 12; i + 8 <= b.size();) {
			const auto nome = b.substr(i, 4);
			const std::size_t n = U4(b, i + 4), aqui = std::min(n, b.size() - i - 8);
			if (nome == "fmt " && aqui >= 16) {
				std::memcpy(&p.f, b.data() + i + 8, std::min<std::size_t>(aqui, sizeof(WAVEFORMATEX)));
				p.f.cbSize = 0;
			} else if (nome == "data") {
				p.som = b.substr(i + 8, aqui);
			}
			i += 8 + aqui + (aqui & 1);
		}
		return p;
	}

	// Vazio = nao e uma fala do jogo ou o Windows nao abriu.
	inline util::Wav Le(std::string_view a_b)
	{
		using Microsoft::WRL::ComPtr;
		const auto b = SemLabios(a_b);
		if (auto w = util::LeWav(std::string(b))) {
			return *w;  // mods costumam trazer .wav
		}
		const auto p = Abre(b);
		util::Wav w;
		if (p.f.wFormatTag != 0x161 || p.f.nChannels != 1 || p.f.nBlockAlign < 16 || p.f.nSamplesPerSec < 8000 || p.f.nSamplesPerSec > 48000 || p.som.empty() || p.som.size() > 4 * 1024 * 1024) {
			return w;
		}
		const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
		if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
			return w;
		}
		[&] {
#pragma pack(push, 1)
			struct
			{
				WAVEFORMATEX f;
				DWORD amostras{ 0 };
				WORD opcoes{ 31 };  // o xWMA nao guarda isto; e sempre 31
				DWORD super{ 0 };
			} e{ p.f };
#pragma pack(pop)
			e.f.cbSize = 10;
			ComPtr<IMFTransform> t;
			ComPtr<IMFMediaType> de, para;
			if (FAILED(CoCreateInstance(CLSID_CWMADecMediaObject, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&t))) ||
				FAILED(MFCreateMediaType(&de)) || FAILED(MFInitMediaTypeFromWaveFormatEx(de.Get(), &e.f, sizeof(e))) || FAILED(t->SetInputType(0, de.Get(), 0))) {
				return;
			}
			WAVEFORMATEX s{ WAVE_FORMAT_PCM, 1, p.f.nSamplesPerSec, p.f.nSamplesPerSec * 2, 2, 16, 0 };
			if (FAILED(MFCreateMediaType(&para)) || FAILED(MFInitMediaTypeFromWaveFormatEx(para.Get(), &s, sizeof(s))) || FAILED(t->SetOutputType(0, para.Get(), 0))) {
				return;
			}
			const auto tira = [&] {
				for (;;) {
					ComPtr<IMFSample> o;
					ComPtr<IMFMediaBuffer> m;
					if (FAILED(MFCreateSample(&o)) || FAILED(MFCreateMemoryBuffer(256 * 1024, &m)) || FAILED(o->AddBuffer(m.Get()))) {
						return;
					}
					MFT_OUTPUT_DATA_BUFFER d{ 0, o.Get(), 0, nullptr };
					DWORD st = 0;
					const auto h = t->ProcessOutput(0, 1, &d, &st);
					if (d.pEvents) {
						d.pEvents->Release();
					}
					BYTE* q = nullptr;
					DWORD n = 0;
					if (FAILED(h) || FAILED(m->Lock(&q, nullptr, &n))) {
						return;
					}
					const auto i = w.amostras.size();
					w.amostras.resize(i + n / 2);
					std::memcpy(w.amostras.data() + i, q, n / 2 * 2);
					m->Unlock();
					if (!n) {
						return;
					}
				}
			};
			LONGLONG quando = 0;
			for (std::size_t i = 0; i + p.f.nBlockAlign <= p.som.size(); i += p.f.nBlockAlign) {
				ComPtr<IMFSample> a;
				ComPtr<IMFMediaBuffer> m;
				BYTE* q = nullptr;
				if (FAILED(MFCreateSample(&a)) || FAILED(MFCreateMemoryBuffer(p.f.nBlockAlign, &m)) || FAILED(m->Lock(&q, nullptr, nullptr))) {
					return;
				}
				std::memcpy(q, p.som.data() + i, p.f.nBlockAlign);
				m->Unlock();
				m->SetCurrentLength(p.f.nBlockAlign);
				a->AddBuffer(m.Get());
				a->SetSampleTime(quando);
				quando += static_cast<LONGLONG>(p.f.nBlockAlign) * 10000000 / std::max<DWORD>(p.f.nAvgBytesPerSec, 1);
				if (FAILED(t->ProcessInput(0, a.Get(), 0))) {
					break;
				}
				tira();
			}
			t->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0);
			tira();
		}();
		w.taxa = p.f.nSamplesPerSec;
		MFShutdown();
		if (com) {
			CoUninitialize();
		}
		return w;
	}
}
