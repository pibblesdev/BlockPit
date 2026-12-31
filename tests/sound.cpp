// Renders BlockPit's music and every effect to a WAV file and checks levels. Build and run: test/sound.sh
#include "Synth.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
int main(int, char** a)
{
	using namespace Sound; Synth s; std::vector<char> files[3]; const int roots[] = {8, 0, 0}; int played[3] = {};
	for (int i = 0; i < 3; ++i) { std::ifstream in(a[2 + i], std::ios::binary); files[i].assign(std::istreambuf_iterator<char>(in), {}); s.Add({files[i].data(), files[i].size(), roots[i]}); }
	static const char junk[5000] = {}; s.Add({junk, sizeof junk, 0});          // a broken file must be stepped over
	 std::vector<std::int16_t> all; const int block = 512, seconds = 48; int peak = 0, clip = 0;
	const auto t0 = std::chrono::steady_clock::now();
	for (int b = 0; b * block < seconds * Rate; ++b)
	{
		const double t = double(b) * block / Rate, n = double(b + 1) * block / Rate;
		auto at = [&](double x) { return x >= t && x < n; };
		if (at(8)) s.Play(Cue::Start); for (int i = 0; i < 6; ++i) if (at(10 + i * .4)) s.Play(Cue::Move);
		if (at(13)) s.Play(Cue::Turn); if (at(14)) s.Play(Cue::Land); if (at(15)) s.Play(Cue::Drop); if (at(17)) s.Play(Cue::Clear, 1); if (at(20)) s.Play(Cue::Clear, 4);
		if (at(23)) s.Play(Cue::Level); if (at(28) || at(34)) s.Skip(1); if (at(38)) { s.Play(Cue::Pause); s.music = .3f; } if (at(42)) { s.music = 1; s.Play(Cue::Over); }
		if (at(45)) for (int i = 0; i < 200; ++i) s.Play(Cue(i % 9), 4);          // far too much at once must not break it
		if (at(46)) s.Skip(1); if (at(47)) s.Skip(-1);
		if (s.Playing() >= 0) ++played[s.Playing()];
		std::int16_t o[block * 2]; s.Render(o, block); all.insert(all.end(), o, o + block * 2);
	}
	const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	for (std::size_t i = 0; i < all.size(); ++i) { const int v = std::abs(int(all[i])); if (i < 44u * Rate * 2) { peak = std::max(peak, v); clip += v > 29000; } }
	FILE* f = std::fopen(a[1], "wb"); std::uint32_t size = all.size() * 2, rate = Rate, bytes = Rate * 4, riff = size + 36, sixteen = 16; std::uint16_t h[] = {1, 2}, g[] = {4, 16};
	std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f); std::fwrite(&sixteen, 4, 1, f); std::fwrite(h, 2, 2, f); std::fwrite(&rate, 4, 1, f); std::fwrite(&bytes, 4, 1, f); std::fwrite(g, 2, 2, f); std::fwrite("data", 1, 4, f); std::fwrite(&size, 4, 1, f); std::fwrite(all.data(), 2, all.size(), f); std::fclose(f);
	std::printf("peak %.2f, loudest samples near the limit: %d, %.1f%% of one core\n", peak / 32768., clip, took / seconds * 100);
	std::printf("tracks heard: %d %d %d, now %d\n", played[0], played[1], played[2], s.Playing());
	return clip > 200 || peak < 6000 || !played[0] || !played[1] || !played[2];
}
