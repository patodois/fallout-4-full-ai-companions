#pragma once
// The mouth, from the sound: 30 times a second, how much of each of the game's 43 mouth shapes goes with what is being heard. A small network, measured
// against the lip files of the game itself; its numbers are in mouth.bin. Only sums, without the game: tested in test.cpp.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <numbers>
#include <string_view>
#include <vector>

namespace mouth
{
	constexpr int BANDS = 20, SIDE = 3, WINDOWS = 2 * SIDE + 1, INPUTS = BANDS * WINDOWS, SHAPES = 43, SILENCE = 40, FFT = 2048;
	constexpr double PACE = 30.0;    // steps per second, as in the game's files
	constexpr double AHEAD = 0.1;    // the game's own mouths move this much before the sound
	constexpr float SHARPNESS = 1.6F;  // the network hedges between shapes; this gives back the reach of the real ones
	using Weights = std::array<float, SHAPES>;

	struct Net
	{
		int hidden{ 0 };
		std::vector<float> mean, spread, a, b, c, d;

		// "MOUTH1\0\0", how many hidden cells, and the six tables in the order above.
		bool Load(std::string_view a_b)
		{
			std::uint32_t h = 0;
			if (a_b.size() < 12 || std::memcmp(a_b.data(), "MOUTH1\0\0", 8) != 0) {
				return false;
			}
			std::memcpy(&h, a_b.data() + 8, 4);
			if (h < 1 || h > 1024 || a_b.size() != 12 + 4 * (std::size_t(INPUTS) * (2 + h) + h + std::size_t(h) * SHAPES + SHAPES)) {
				return false;
			}
			std::size_t at = 12;
			for (const auto& [t, n] : { std::pair{ &mean, std::size_t(INPUTS) }, { &spread, std::size_t(INPUTS) }, { &a, std::size_t(INPUTS) * h }, { &b, std::size_t(h) }, { &c, std::size_t(h) * SHAPES }, { &d, std::size_t(SHAPES) } }) {
				t->resize(n);
				std::memcpy(t->data(), a_b.data() + at, n * 4);
				at += n * 4;
			}
			hidden = static_cast<int>(h);
			return true;
		}
		Weights Run(const std::array<float, INPUTS>& a_x) const
		{
			std::vector<float> h(b);
			for (std::size_t i = 0; i < INPUTS; ++i) {
				const float x = (a_x[i] - mean[i]) / spread[i];
				for (std::size_t k = 0; k < h.size(); ++k) {
					h[k] += x * a[i * h.size() + k];
				}
			}
			std::array<float, SHAPES> o;
			std::copy(d.begin(), d.end(), o.begin());
			for (std::size_t k = 0; k < h.size(); ++k) {
				const float t = std::tanh(h[k]);
				for (std::size_t j = 0; j < SHAPES; ++j) {
					o[j] += t * c[k * SHAPES + j];
				}
			}
			const float top = *std::max_element(o.begin(), o.end());
			float sum = 0;
			for (auto& v : o) {
				sum += v = std::exp(SHARPNESS * (v - top));
			}
			for (auto& v : o) {
				v /= sum;
			}
			return o;
		}
	};

	inline void Transform(std::vector<std::complex<float>>& a_x)
	{
		const std::size_t n = a_x.size();
		for (std::size_t i = 1, j = 0; i < n; ++i) {
			std::size_t bit = n >> 1;
			for (; j & bit; bit >>= 1) {
				j ^= bit;
			}
			j ^= bit;
			if (i < j) {
				std::swap(a_x[i], a_x[j]);
			}
		}
		static const auto turns = [] {
			std::vector<std::complex<float>> r(FFT / 2);
			for (std::size_t k = 0; k < r.size(); ++k) {
				const double t = -2.0 * std::numbers::pi * static_cast<double>(k) / FFT;
				r[k] = { static_cast<float>(std::cos(t)), static_cast<float>(std::sin(t)) };
			}
			return r;
		}();
		for (std::size_t size = 2; size <= n; size *= 2) {
			for (std::size_t i = 0; i < n; i += size) {
				for (std::size_t k = 0; k < size / 2; ++k) {
					const auto u = a_x[i + k], v = a_x[i + k + size / 2] * turns[k * (FFT / size)];
					a_x[i + k] = u + v;
					a_x[i + k + size / 2] = u - v;
				}
			}
		}
	}

	// One sentence. Who calls says where the sound is; each step is worked out once.
	class Follower
	{
	public:
		// a_first may be negative or past the end: silence. Fills a_out and returns the loudest sample so far, from 0 to 1.
		using Sound = std::function<float(std::ptrdiff_t a_first, std::vector<float>& a_out)>;

		explicit Follower(std::uint32_t a_rate) :
			rate(a_rate), window(static_cast<std::size_t>(std::lround(a_rate * 0.04)))
		{
			if (!Works()) {
				return;
			}
			double weight = 0;
			for (std::size_t k = 0; k < window; ++k) {
				hann.push_back(static_cast<float>(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(k + 1) / static_cast<double>(window + 1))));
				weight += static_cast<double>(hann.back()) * hann.back();
			}
			const auto mel = [](double f) { return 2595.0 * std::log10(1.0 + f / 700.0); };
			std::array<double, BANDS + 2> c;
			for (std::size_t i = 0; i < c.size(); ++i) {
				c[i] = 700.0 * (std::pow(10.0, (mel(80) + (mel(7500) - mel(80)) * static_cast<double>(i) / (BANDS + 1)) / 2595.0) - 1.0);
			}
			for (std::size_t i = 0; i < BANDS; ++i) {
				double sum = 0;
				bank[i].resize(FFT / 2 + 1);
				for (std::size_t k = 0; k <= FFT / 2; ++k) {
					const double f = static_cast<double>(k) * rate / FFT;
					const double v = std::max(0.0, std::min((f - c[i]) / (c[i + 1] - c[i]), (c[i + 2] - f) / (c[i + 2] - c[i + 1])));
					bank[i][k] = static_cast<float>(v);
					sum += v;
				}
				for (auto& v : bank[i]) {
					v = static_cast<float>(v / sum / weight);
				}
			}
		}
		bool Works() const { return window >= 200 && window <= FFT; }
		// a_t: where the sound is, in seconds. a_has: how many samples there are already; a_whole: no more will come.
		Weights At(const Net& a_net, double a_t, std::size_t a_has, bool a_whole, const Sound& a_sound)
		{
			const double s = std::max(0.0, (a_t + AHEAD) * PACE);
			const int n = static_cast<int>(s);
			const float f = static_cast<float>(s - n);
			auto x = Step(a_net, n, a_has, a_whole, a_sound);
			const auto y = Step(a_net, n + 1, a_has, a_whole, a_sound);
			for (std::size_t i = 0; i < SHAPES; ++i) {
				x[i] += (y[i] - x[i]) * f;
			}
			return x;
		}

	private:
		std::uint32_t rate;
		std::size_t window;
		std::vector<float> hann;
		std::array<std::vector<float>, BANDS> bank;
		std::map<int, std::array<float, BANDS>> heard;  // the strength of each band, before the volume is evened out
		std::map<int, Weights> steps;
		float loudest{ 0 };

		Weights Step(const Net& a_net, int a_n, std::size_t a_has, bool a_whole, const Sound& a_sound)
		{
			if (const auto i = steps.find(a_n); i != steps.end()) {
				return i->second;
			}
			bool sure = true;
			std::array<std::array<float, BANDS>, WINDOWS> all{};
			for (int k = 0; k < WINDOWS; ++k) {
				all[static_cast<std::size_t>(k)] = Bands(a_n + k - SIDE, a_has, a_whole, a_sound, sure);
			}
			const float even = loudest > 1e-4F ? 0.8F / loudest : 1.0F;
			std::array<float, INPUTS> x;
			for (std::size_t i = 0; i < INPUTS; ++i) {
				x[i] = std::log10(std::max(all[i / BANDS][i % BANDS] * even * even, 1e-8F));
			}
			const auto r = a_net.Run(x);
			if (sure) {
				steps[a_n] = r;
				while (steps.size() > 8) {
					steps.erase(steps.begin());
				}
			}
			return r;
		}
		std::array<float, BANDS> Bands(int a_n, std::size_t a_has, bool a_whole, const Sound& a_sound, bool& a_sure)
		{
			if (a_n < 0) {
				return {};
			}
			if (const auto i = heard.find(a_n); i != heard.end()) {
				return i->second;
			}
			const auto first = static_cast<std::ptrdiff_t>(a_n / PACE * rate) - static_cast<std::ptrdiff_t>(window / 2);
			std::vector<float> s(window);
			loudest = std::max(loudest, a_sound(first, s));
			std::vector<std::complex<float>> x(FFT);
			for (std::size_t k = 0; k < window; ++k) {
				x[k] = s[k] * hann[k];
			}
			Transform(x);
			std::array<float, BANDS> r{};
			for (std::size_t k = 0; k <= FFT / 2; ++k) {
				const float p = std::norm(x[k]);
				for (std::size_t i = 0; i < BANDS; ++i) {
					r[i] += p * bank[i][k];
				}
			}
			if (a_whole || first + static_cast<std::ptrdiff_t>(window) <= static_cast<std::ptrdiff_t>(a_has)) {
				heard[a_n] = r;
				while (heard.size() > 16) {
					heard.erase(heard.begin());
				}
			} else {
				a_sure = false;
			}
			return r;
		}
	};
}
