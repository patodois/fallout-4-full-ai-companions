#pragma once
// A line that starts playing while the rest is still being made. Only sums, without the game: tested in test.cpp.
// The game opens a file with the beginning of the voice and silence until the end; the rest enters the sound's memory, always ahead of what has played.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace stream
{
	// util::Pauses with the sound arriving bit by bit: long silence shrinks, the voice passes as it came, the click at the end goes out.
	class Pauses
	{
	public:
		Pauses(std::uint32_t a_rate, float a_stay) :
			q(std::max<std::size_t>(1, a_rate / 100)), stay(std::clamp(a_stay, 0.0F, 1.0F)) {}

		std::vector<std::int16_t> More(const std::vector<std::int16_t>& a_x, bool a_finishAt)
		{
			x.insert(x.end(), a_x.begin(), a_x.end());
			std::vector<std::int16_t> s;
			if (a_finishAt) {
				ClickNoise();
			}
			// The end waits a little: only what comes next tells whether it is a click.
			const std::size_t until = a_finishAt ? x.size() : x.size() > TAIL * q ? x.size() - TAIL * q : 0;
			for (; readSoFar + q <= until; readSoFar += q) {
				const double f = Strength(readSoFar, readSoFar + q);
				strengths.insert(std::upper_bound(strengths.begin(), strengths.end(), f), f);
				if (f < Ground()) {
					++mutedOnes;
					if (mutedOnes <= BEGINNING) {  // this always stays
						s.insert(s.end(), x.begin() + In(readSoFar), x.begin() + In(readSoFar + q));
					}
					continue;
				}
				Silence(s, readSoFar);
				s.insert(s.end(), x.begin() + In(readSoFar), x.begin() + In(readSoFar + q));
			}
			if (a_finishAt) {
				Silence(s, readSoFar);
				s.insert(s.end(), x.begin() + In(readSoFar), x.end());
				readSoFar = x.size();
			}
			return s;
		}

	private:
		static constexpr std::size_t SHORT_ONE = 15, BEGINNING = 7, TAIL = 14;  // in 10 ms blocks
		std::size_t q;
		float stay;
		std::vector<std::int16_t> x;
		std::vector<double> strengths;  // in order
		std::size_t readSoFar{ 0 }, mutedOnes{ 0 };

		static std::ptrdiff_t In(std::size_t a_i) { return static_cast<std::ptrdiff_t>(a_i); }
		double Strength(std::size_t a_from, std::size_t a_until) const
		{
			double s = 0;
			for (std::size_t i = a_from; i < a_until; ++i) {
				s += static_cast<double>(x[i]) * x[i];
			}
			return a_until > a_from ? std::sqrt(s / static_cast<double>(a_until - a_from)) : 0.0;
		}
		// 32 dB below the voice. Before hearing a voice, the volume the program gives every line counts.
		double Ground() const { return (std::max)(7200.0, strengths[strengths.size() * 95 / 100]) * 0.025; }
		// What was left unsaid of the silence that ended at a_until, with a 10 ms joint.
		void Silence(std::vector<std::int16_t>& a_s, std::size_t a_until)
		{
			if (mutedOnes > BEGINNING) {
				const std::size_t entire = mutedOnes * q, shortOne = SHORT_ONE * q;
				const auto must = entire <= shortOne ? entire : shortOne + static_cast<std::size_t>(static_cast<float>(entire - shortOne) * stay);
				const auto remains = must - BEGINNING * q;
				const auto origin = a_until - remains, cutAt = a_until - (mutedOnes - BEGINNING) * q;
				for (std::size_t k = 0; k < remains; ++k) {
					const float g = origin == cutAt || k >= q ? 1.0F : static_cast<float>(k) / static_cast<float>(q);
					a_s.push_back(static_cast<std::int16_t>(static_cast<float>(x[cutAt + (std::min)(k, remains - 1)]) * (1 - g) + static_cast<float>(x[origin + k]) * g));
				}
			}
			mutedOnes = 0;
		}
		void ClickNoise()
		{
			const std::size_t tail = q * 46 / 10;
			if (x.size() < readSoFar + 3 * tail) {
				return;
			}
			const std::size_t finishAt = x.size() - tail, before = finishAt - 2 * tail;
			if (const double a = Strength(before, finishAt); !strengths.empty() && a < Ground() && Strength(finishAt, x.size()) > 3 * a) {
				x.resize(finishAt);
			}
		}
	};

	// A sentence: whoever listens to the program puts in, the game's sound thread takes out.
	struct Speech
	{
		std::mutex guard;                 // guards everything that is not atomic
		std::uint32_t rate{ 0 };
		std::vector<std::int16_t> sound;    // what already arrived, ready to play
		std::uint64_t since{ 0 };         // when the first chunk arrived
		std::size_t base{ 0 };                 // where in the sound the file that is playing starts: a line may need more than one
		std::size_t readSoFar{ 0 };            // how much sound is already in the game's memory
		std::size_t written{ 0 };         // where the next one goes
		std::size_t fits{ 0 };            // how many samples the file the game opened has
		std::size_t lacked{ 0 };          // silence the delay put in the middle
		int times{ 0 };
		bool erased{ false };
		std::atomic<bool> finishAt{ false };   // everything arrived
		std::atomic<bool> alive{ false };  // the game is playing and the memory is the expected one
		std::atomic<bool> doesNotFit{ false }; // the game opened it another way: the rest needs a new file
		std::array<std::uint32_t, 5> opened{};  // how it opened it, for the log: samples, channels, bytes per sample, straight from the disk, position
		std::atomic<std::uint32_t> cursor{ 0 }, id{ 0xFFFFFFFF };

		// On the sound thread. a_m holds a_fits samples; a_played = the one going out now.
		void Refill(std::int16_t* a_m, std::size_t a_fits, std::size_t a_played)
		{
			cursor = static_cast<std::uint32_t>(a_played);
			const std::size_t slack = rate * 6 / 100, ramp = rate / 200;
			auto remains = sound.size() - readSoFar;
			const bool delayed = a_played + slack > written;
			if (!remains || written >= a_fits) {
				if (written < a_fits && !finishAt && !erased && delayed && written > a_played + slack / 3 && written >= ramp) {  // sound is about to run out: fades away, without a click
					for (std::size_t k = 0; k < ramp; ++k) {
						auto& v = a_m[written - ramp + k];
						v = static_cast<std::int16_t>(v * static_cast<int>(ramp - k) / static_cast<int>(ramp));
					}
					erased = true;
				}
				return;
			}
			if (delayed) {
				if (!finishAt && remains < rate * 4 / 10) {
					return;  // gathers a little before coming back, so it does not stutter
				}
				const auto fresh = a_played + slack;
				lacked += fresh - written;
				++times;
				written = fresh;
				erased = true;
			}
			if (written >= a_fits) {
				return;  // the file is over: the rest goes in the next one
			}
			remains = (std::min)(remains, a_fits - written);
			std::memcpy(a_m + written, sound.data() + readSoFar, remains * sizeof(std::int16_t));
			if (erased) {
				for (std::size_t k = 0; k < (std::min)(ramp, remains); ++k) {
					a_m[written + k] = static_cast<std::int16_t>(a_m[written + k] * static_cast<int>(k) / static_cast<int>(ramp));
				}
				erased = false;
			}
			readSoFar += remains;
			written += remains;
		}
		// How much of the file takes voice. The silence after it is there so that the position is seen going past the last word.
		std::size_t Room() const { return fits > rate / 2 ? fits - rate / 2 : 0; }
		bool Finished() const { return ((finishAt && readSoFar == sound.size()) || (Room() && written >= Room())) && cursor >= written; }
		// What is left goes on in another file. False = there is nothing left worth a file.
		bool GoOn()
		{
			if (finishAt && sound.size() - readSoFar < rate / 5) {
				return false;
			}
			base = readSoFar;
			written = fits = 0;
			erased = false;
			cursor = 0;
			id = 0xFFFFFFFF;
			alive = doesNotFit = false;
			return true;
		}
		float Waiting() const { return rate ? static_cast<float>(sound.size() - base) / static_cast<float>(rate) : 0.0F; }
		float SecondsOf() const { return rate ? static_cast<float>(sound.size()) / static_cast<float>(rate) : 0.0F; }
	};

	// The pace measured in the previous lines.
	struct Pace
	{
		float perLetter{ 0.08F };  // seconds of speech per letter
		float delay{ 1.15F };    // seconds to make a second of speech; the first line of a session is the slowest
		float measured{ 0 };     // the same, only from real lines and with nothing added; 0 = none yet
		void Learn(std::size_t a_letters, float a_secondsOf, float a_restOf, float a_took)
		{
			if (a_letters >= 10 && a_secondsOf > 0.5F) {
				perLetter += (std::clamp(a_secondsOf / static_cast<float>(a_letters), 0.02F, 0.2F) - perLetter) * 0.3F;
			}
			if (a_restOf > 1.0F) {
				const float took = std::clamp(a_took / a_restOf, 0.1F, 4.0F);
				delay += (took - delay) * 0.4F;
				measured = measured > 0 ? measured + (took - measured) * 0.4F : took;
			}
		}
		// The pace of this PC, kept from one session to the next: "0.0920 0.8500". The first line of a session is a little slower, so it starts 10% more careful.
		// What is kept is what was measured, without that care: otherwise sessions of one line would never learn. Empty = nothing measured yet.
		std::string Keep() const
		{
			if (measured <= 0) {
				return {};
			}
			char t[32];
			std::snprintf(t, sizeof(t), "%.4f %.4f", static_cast<double>(perLetter), static_cast<double>(measured));
			return t;
		}
		bool Recall(const std::string& a_text)
		{
			float p = 0, d = 0;
			if (sscanf_s(a_text.c_str(), "%f %f", &p, &d) != 2 || !(p >= 0.02F && p <= 0.2F) || !(d >= 0.1F && d <= 4.0F)) {
				return false;
			}
			perLetter = p;
			measured = d;
			delay = d * 1.1F;
			return true;
		}
		float Total(std::size_t a_letters) const { return (std::max)(1.0F, static_cast<float>(a_letters) * perLetter); }
		// How much to have in hand to start and not run out in the middle. a_has = seconds already prepared.
		bool Can(std::size_t a_letters, float a_has) const
		{
			const float restOf = (std::max)(0.0F, Total(a_letters) - a_has);
			return a_has >= 0.6F + (std::max)(0.0F, delay * 1.1F - 1.0F) * restOf;
		}
	};
	// The size of the file the game opens. Always the same: files of 22 seconds are known to open whole, and one of 41 was once refused.
	// A longer line goes on in the next file.
	inline std::size_t Fits(std::uint32_t a_rate) { return std::size_t(22) * a_rate; }
}
