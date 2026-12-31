// BlockPit's music (MP3 tracks) and sound effects (made while playing). No Unreal in here, so a PC can render it to a file (~/ps5/blockpit/test/sound.sh).
// Effects take their notes from the scale of the track that is playing, so they always fit. Orders come from the game thread, Render runs on the audio thread.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wundef"
#endif
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#define DRMP3_API static
#include "dr_mp3.h"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace Sound
{
	constexpr int Rate = 48000;
	enum class Cue : int { Move, Turn, Land, Drop, Clear, Level, Over, Start, Pause };

	// An MP3 file in memory: 48 kHz, stereo. root: the note its major pentatonic scale starts on, 0 = C.
	struct Track { const void* data; std::size_t size; int root; };

	class Synth
	{
	public:
		Synth() : echoL(Rate / 2), echoR(Rate / 2) { voices.reserve(64); }
		~Synth() { if (isOpen) drmp3_uninit(&mp3); }
		Synth(const Synth&) = delete; Synth& operator=(const Synth&) = delete;

		void Add(Track t) { tracks.push_back(t); }              // all of them before the first Render
		void Skip(int by) { skip.fetch_add(by); }
		int Playing() const { return playing.load(); }          // the track's number, or -1

		// From the game thread. amount: how many layers for Clear.
		void Play(Cue cue, int amount = 1)
		{
			const unsigned at = written.load(std::memory_order_relaxed);
			if (at - read.load(std::memory_order_acquire) >= Orders) return;
			orders[at % Orders] = {cue, amount}; written.store(at + 1, std::memory_order_release);
		}
		std::atomic<float> music{1};        // 0 to 1; changes glide

		// From the audio thread: stereo, 16 bits.
		void Render(std::int16_t* out, int frames)
		{
			for (unsigned r = read.load(std::memory_order_relaxed); r != written.load(std::memory_order_acquire); read.store(++r, std::memory_order_release)) Begin(orders[r % Orders]);
			const float target = music.load(std::memory_order_relaxed);
			for (int i = 0; i < frames; ++i)
			{
				++now; loud += (target - loud) * .00006f;
				float l = 0, r = 0, send = 0;
				Music(l, r);
				for (std::size_t v = 0; v < voices.size();) if (Add(voices[v], l, r, send)) ++v; else { voices[v] = voices.back(); voices.pop_back(); }
				// an echo that bounces from side to side
				const std::size_t e = now % Echo; const float el = echoL[e], er = echoR[e];
				soft += (el - soft) * .35f;
				echoL[e] = send + er * .42f; echoR[e] = soft * .9f; l += el * .5f; r += er * .5f;
				out[i * 2] = Final(l); out[i * 2 + 1] = Final(r);
			}
		}

	private:
		enum Wave { Sine, Bell, Noise };
		struct Voice { float freq, to, glide, amp, attack, decay, pan, send; Wave wave; int wait; float phase = 0, age = 0, low = 0; };
		struct Order { Cue cue; int amount; };
		static constexpr unsigned Orders = 64;
		static constexpr int Step = Rate * 60 / 84 / 4;              // for runs of notes and the echo
		static constexpr std::size_t Echo = Step * 3 / 2;
		static constexpr float Pi2 = 6.2831853f;

		static float Hz(float note) { return 440 * std::exp2((note - 69) / 12); }
		static std::int16_t Final(float x) { return std::int16_t(std::tanh(x * .9f) * 30000); }
		// Notes of the track's scale, going up, five to the octave.
		float Note(int i) const { static constexpr int steps[5] = {0, 2, 4, 7, 9}; return float(52 + (root + 8) % 12 + steps[i % 5] + 12 * (i / 5)); }
		float Random() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return float(seed) / 4294967296.f; }
		void Tone(float note, float amp, float decay, float pan, float send = .3f, int wait = 0)
		{
			if (voices.size() < 64) voices.push_back({Hz(note), Hz(note), 1, amp, .003f, decay, pan, send, Bell, wait});
		}
		void Thump(float from, float to, float amp, float decay) { if (voices.size() < 64) voices.push_back({from, to, .035f, amp, .002f, decay, 0, 0, Sine, 0}); }
		void Hiss(float cut, float amp, float decay, float attack, float send) { if (voices.size() < 64) voices.push_back({cut, cut, 1, amp, attack, decay, 0, send, Noise, 0}); }

		void Begin(Order o)
		{
			const int s = Step / 2;
			switch (o.cue)
			{
			case Cue::Move: Tone(Note(4 + int(Random() * 3)), .045f, .07f, Random() - .5f, .15f); break;
			case Cue::Turn: Tone(Note(5), .06f, .1f, -.2f, .25f); Tone(Note(6), .06f, .14f, .2f, .3f, s * 2 / 3); break;
			case Cue::Land: Thump(110, 60, .22f, .09f); Tone(Note(0), .07f, .2f, 0, .2f); break;
			case Cue::Drop: Thump(170, 44, .55f, .16f); Hiss(900, .12f, .05f, .001f, .1f); Tone(Note(0), .11f, .3f, 0, .3f); break;
			case Cue::Clear:
				Thump(120, 40, .5f, .3f); Hiss(5000, .07f, .5f, .15f, .5f);
				for (int i = 0, n = 5 + 2 * std::min(o.amount, 4); i < n; ++i) Tone(Note(4 + i), .12f, .45f, (i % 2 ? .5f : -.5f), .5f, i * s);
				break;
			case Cue::Level: for (int i = 0; i < 4; ++i) { Tone(Note(8 + i), .1f, .8f, i * .4f - .6f, .6f, i * s * 2); Tone(Note(4 + i), .1f, .8f, .6f - i * .4f, .6f, i * s * 2); } break;
			case Cue::Over: for (int i = 0; i < 7; ++i) Tone(Note(8 - i), .13f, .6f, (i % 2 ? .4f : -.4f), .5f, i * s * 2); Thump(90, 30, .5f, .7f); break;
			case Cue::Start: for (int i = 0; i < 4; ++i) Tone(Note(4 + i), .12f, .9f, i * .3f - .45f, .5f, i * s); break;
			case Cue::Pause: Tone(Note(6), .08f, .15f, 0, .2f); Tone(Note(4), .08f, .25f, 0, .2f, s); break;
			}
		}
		// The tracks, one after the other. A skip fades out first.
		void Music(float& l, float& r)
		{
			if (tracks.empty()) return;
			if (taken == have)
			{
				taken = 0; have = isOpen ? int(drmp3_read_pcm_frames_f32(&mp3, Block, block)) : 0;
				const int by = fade <= 0 ? skip.exchange(0) : 0;
				if (by || have == 0) { Open(by ? by : isOpen || failed ? 1 : 0); return; }
			}
			fade = skip.load(std::memory_order_relaxed) ? std::max(0.f, fade - 1.f / (Rate * .25f)) : std::min(1.f, fade + 1.f / (Rate * .25f));
			l += block[taken * 2] * loud * fade; r += block[taken * 2 + 1] * loud * fade; ++taken;
		}
		void Open(int by)
		{
			if (isOpen) drmp3_uninit(&mp3);
			const int n = int(tracks.size()); track = ((track + by) % n + n) % n; taken = have = 0; fade = .001f;
			isOpen = drmp3_init_memory(&mp3, tracks[track].data, tracks[track].size, nullptr) && mp3.channels == 2;
			failed = !isOpen; root = tracks[track].root; playing.store(isOpen ? track : -1);
		}
		bool Add(Voice& v, float& l, float& r, float& send)
		{
			if (v.wait > 0) { --v.wait; return true; }
			v.age += 1.f / Rate; v.freq += (v.to - v.freq) / (v.glide * Rate);
			const float env = std::min(1.f, v.age / v.attack) * std::exp(-std::max(0.f, v.age - v.attack) / v.decay);
			float x;
			if (v.wave == Noise) { const float n = Random() * 2 - 1; v.low += (n - v.low) * std::min(1.f, Pi2 * v.freq / Rate); x = v.freq > 4000 ? n - v.low : v.low; }
			else { v.phase += v.freq / Rate; v.phase -= std::floor(v.phase); x = std::sin(Pi2 * v.phase); if (v.wave == Bell) x += .35f * env * std::sin(Pi2 * 2 * v.phase) + .2f * env * env * std::sin(Pi2 * 4 * v.phase); }
			x *= env * v.amp;
			l += x * std::min(1.f, 1 - v.pan); r += x * std::min(1.f, 1 + v.pan); send += x * v.send;
			return v.age < v.attack || env > .0004f;
		}

		Order orders[Orders]{}; std::atomic<unsigned> written{0}, read{0};
		std::vector<Voice> voices; std::vector<float> echoL, echoR;
		std::uint64_t now = 0; std::uint32_t seed = 2463534242u; 
		float loud = 0, soft = 0, fade = 0;
		static constexpr int Block = 1152;
		drmp3 mp3; float block[Block * 2]; int taken = 0, have = 0, track = 0, root = 0; bool isOpen = false, failed = false;
		std::vector<Track> tracks; std::atomic<int> skip{0}, playing{-1};
	};
}
