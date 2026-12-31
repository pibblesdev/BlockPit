// Checks BlockPit's rules on the PC. Build and run: test/rules.sh
#include "Rules.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <set>
using namespace Rules;
#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
int count(const Game& g) { int n = 0; for (int i = 0; i < Top * W * W; ++i) n += (&g.grid[0][0][0])[i]; return n; }
void sound(const Game& g)
{
	if (!g.over) CHECK(g.Fits(g.piece, g.turn, g.pos));
	for (int z = 0; z < D; ++z) { int n = 0; for (int i = 0; i < W * W; ++i) n += (&g.grid[z][0][0])[i]; CHECK(n < W * W); }
}
// The same number for a piece whichever way it is turned; mirror images differ.
std::vector<std::array<int, 3>> name(const Shape& s)
{
	std::vector<Turn> turns{Turn{}}; std::vector<std::array<int, 3>> best;
	for (std::size_t i = 0; i < turns.size(); ++i)
	{
		for (const Turn* t : {&TipRight, &TipAway, &SpinRight})
		{
			const Turn n = turns[i].Then(*t);
			if (std::none_of(turns.begin(), turns.end(), [&](const Turn& o) { return o.x == n.x && o.y == n.y; })) turns.push_back(n);
		}
		std::vector<std::array<int, 3>> v; int lx = 99, ly = 99, lz = 99;
		for (Cell c : s) { const Cell p = turns[i](c); v.push_back({p.x, p.y, p.z}); lx = std::min(lx, p.x); ly = std::min(ly, p.y); lz = std::min(lz, p.z); }
		for (auto& c : v) { c[0] -= lx; c[1] -= ly; c[2] -= lz; }
		std::sort(v.begin(), v.end()); if (best.empty() || v < best) best = v;
	}
	CHECK(turns.size() == 24); return best;
}
void joined(const Shape& s)      // one piece, no cube twice
{
	std::vector<Cell> seen{s[0]};
	for (std::size_t i = 0; i < seen.size(); ++i) for (Cell c : s)
	{
		const int d = std::abs(c.x - seen[i].x) + std::abs(c.y - seen[i].y) + std::abs(c.z - seen[i].z);
		if (d == 1 && std::find(seen.begin(), seen.end(), c) == seen.end()) seen.push_back(c);
	}
	CHECK(int(seen.size()) == s.n); for (int i = 0; i < s.n; ++i) for (int j = 0; j < i; ++j) CHECK(!(s[i] == s[j])); CHECK(s[0] == Cell{});
}
int main()
{
	{   // the sets: 5 flat pieces, the 7 of the Soma cube (27 cubes), and random ones of 3 to 5 cubes
		for (int k = 0; k < 2; ++k) { std::set<std::vector<std::array<int, 3>>> all; int cubes = 0; for (const Shape& s : Shapes[k]) { joined(s); all.insert(name(s)); cubes += s.n; } CHECK(all.size() == (k ? 7u : 5u)); CHECK(cubes == (k ? 27 : 20)); }
		std::set<std::vector<std::array<int, 3>>> all; int sizes[Most + 1]{};
		Game g(11, Set::Annoying);
		for (int i = 0; i < 20000; ++i) { joined(g.next); ++sizes[g.next.n]; all.insert(name(g.next)); std::fill(&g.grid[0][0][0], &g.grid[0][0][0] + Top * W * W, false); g.Drop(); CHECK(!g.over); }
		CHECK(sizes[0] + sizes[1] + sizes[2] == 0); std::printf("annoying: %d, %d and %d pieces of 3, 4 and 5 cubes, %d different ones\n", sizes[3], sizes[4], sizes[5], int(all.size()));
		CHECK(all.size() == 2 + 8 + 29);          // every way to join 3, 4 or 5 cubes, mirror images counted
	}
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
		g.piece = Shapes[0][4]; g.turn = Turn{}; g.pos = {2, 2, 8}; CHECK(g.Rotate(TipRight)); while (g.pos.y < 2) CHECK(g.Move(0, 1)); while (g.pos.y > 2) CHECK(g.Move(0, -1));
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
	for (int game = 1; game <= 4500; ++game)      // random play: nothing ever overlaps, leaves the pit, or loses a block
	{
		Game g(game, Set(game % Sets)); int had = 0;
		for (int i = 0; i < 4000 && !g.over; ++i)
		{
			g.events = 0; const int before = count(g), cubes = g.piece.n;
			switch (roll(9)) { case 0: g.Move(1, 0); break; case 1: g.Move(-1, 0); break; case 2: g.Move(0, 1); break; case 3: g.Move(0, -1); break; case 4: g.Rotate(TipRight); break;
				case 5: g.Rotate(TipAway); break; case 6: g.Rotate(SpinLeft); break; case 7: g.Step(roll(100) / 50.0); break; case 8: if (roll(4) == 0) g.Drop(); }
			if (g.events & Landed) { ++locks; CHECK(count(g) == before + cubes - 25 * int(g.full.size())); } else CHECK(count(g) == before);
			sound(g); had = i;
		}
		CHECK(had < 3999 || !g.over);
	}
	std::printf("all rules hold: %ld random landings\n", locks);
	for (int k = 0; k < Sets; ++k)               // the self-playing demo has to be able to clear layers in every set
	{
		long layers = 0, pieces = 0; int least = 1 << 30, most = 0;
		for (int game = 1; game <= 12; ++game)
		{
			Game g(game * 7919, Set(k)); while (!g.over && g.pieces < 300) { const auto p = g.Best(); if (!p.found) { g.Drop(); continue; } g.turn = p.turn; g.pos = {p.x, p.y, D}; g.Drop(); sound(g); }
			layers += g.layers; pieces += g.pieces; least = std::min(least, g.layers); most = std::max(most, g.layers);
		}
		std::printf("set %d: self-play clears %ld layers in %ld pieces a game (%d to %d layers, at most 300 pieces)\n", k, layers / 12, pieces / 12, least, most);
		CHECK(layers > 12 * 3);
	}
}
