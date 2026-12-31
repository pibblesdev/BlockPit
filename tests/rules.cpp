// Checks BlockPit's rules on the PC. Build and run: test/rules.sh
#include "Rules.h"
#include <cstdio>
#include <cstdlib>
using namespace Rules;
#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
int count(const Game& g) { int n = 0; for (int i = 0; i < Top * W * W; ++i) n += (&g.grid[0][0][0])[i]; return n; }
void sound(const Game& g)
{
	if (!g.over) CHECK(g.Fits(g.kind, g.turn, g.pos));
	for (int z = 0; z < D; ++z) { int n = 0; for (int i = 0; i < W * W; ++i) n += (&g.grid[z][0][0])[i]; CHECK(n < W * W); }
}
int main()
{
	for (const Turn* t : {&TipRight, &TipLeft, &TipAway, &SpinRight, &SpinLeft})      // four quarter turns end where they began, and never mirror
	{
		Turn a; for (int i = 0; i < 4; ++i) a = a.Then(*t);
		CHECK(a.x == (Cell{1, 0, 0}) && a.y == (Cell{0, 1, 0}) && a.z == (Cell{0, 0, 1}));
		const Cell &x = t->x, &y = t->y, &z = t->z;
		CHECK(x.x * (y.y * z.z - y.z * z.y) - x.y * (y.x * z.z - y.z * z.x) + x.z * (y.x * z.y - y.y * z.x) == 1);
	}
	CHECK(TipRight({0, 0, 1}) == (Cell{0, 1, 0})); CHECK(TipLeft({0, 0, 1}) == (Cell{0, -1, 0})); CHECK(TipAway({0, 0, 1}) == (Cell{1, 0, 0}));
	CHECK(SpinRight({1, 0, 0}) == (Cell{0, 1, 0})); CHECK(SpinLeft({1, 0, 0}) == (Cell{0, -1, 0}));

	{   // a layer with one gap, filled by an upright straight piece: the layer goes and the rest sinks by one
		Game g(3); std::fill(&g.grid[0][0][0], &g.grid[0][0][0] + W * W, true); g.grid[0][2][2] = false; g.grid[1][0][0] = true;
		g.kind = 4; g.turn = Turn{}; g.pos = {2, 2, 8}; CHECK(g.Rotate(TipRight)); while (g.pos.y < 2) CHECK(g.Move(0, 1)); while (g.pos.y > 2) CHECK(g.Move(0, -1));
		g.Drop(); CHECK(g.events & Cleared); CHECK(g.full == std::vector<int>{0}); CHECK(g.layers == 1); CHECK(count(g) == 4); CHECK(g.grid[0][0][0] && g.grid[2][2][2] && !g.grid[3][2][2]); CHECK(!g.over);
	}
	{   // walls stop it; resting settles it after half a second
		Game g(5); int n = 0; while (g.Move(0, 1)) ++n; CHECK(n <= 3); CHECK(!g.Move(0, 1));
		g.pos = g.Ghost(); g.events = 0; g.Step(.3); CHECK(!(g.events & Landed)); g.Step(.3); CHECK(g.events & Landed); CHECK(g.pieces == 2);
	}
	{   // stacking in the middle ends the game
		Game g(9); int n = 0; while (!g.over && n < 200) { g.Drop(); ++n; } CHECK(g.over && (g.events & Over)); CHECK(n < 40); CHECK(!g.Move(1, 0)); const int s = g.score; g.Drop(); g.Step(5); CHECK(s == g.score);
	}
	std::uint32_t r = 77; auto roll = [&](int n) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return int(r % n); };
	long locks = 0;
	for (int game = 1; game <= 3000; ++game)      // random play: nothing ever overlaps, leaves the pit, or loses a block
	{
		Game g(game); int had = 0;
		for (int i = 0; i < 4000 && !g.over; ++i)
		{
			g.events = 0; const int before = count(g);
			switch (roll(9)) { case 0: g.Move(1, 0); break; case 1: g.Move(-1, 0); break; case 2: g.Move(0, 1); break; case 3: g.Move(0, -1); break; case 4: g.Rotate(TipRight); break;
				case 5: g.Rotate(TipAway); break; case 6: g.Rotate(SpinLeft); break; case 7: g.Step(roll(100) / 50.0); break; case 8: if (roll(4) == 0) g.Drop(); }
			if (g.events & Landed) { ++locks; CHECK(count(g) == before + 4 - 25 * int(g.full.size())); } else CHECK(count(g) == before);
			sound(g); had = i;
		}
		CHECK(had < 3999 || !g.over);
	}
	long layers = 0; int least = 1 << 30, most = 0;
	for (int game = 1; game <= 20; ++game)        // the self-playing demo has to be able to clear layers
	{
		Game g(game * 7919); while (!g.over && g.pieces < 400) { const auto p = g.Best(); if (!p.found) { g.Drop(); continue; } g.turn = p.turn; g.pos = {p.x, p.y, D}; g.Drop(); sound(g); }
		layers += g.layers; least = std::min(least, g.layers); most = std::max(most, g.layers);
	}
	CHECK(layers > 20 * 5);
	std::printf("all rules hold: %ld random landings; self-play clears %ld layers a game (%d to %d, at most 400 pieces)\n", locks, layers / 20, least, most);
}
