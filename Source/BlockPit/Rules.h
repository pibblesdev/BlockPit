// BlockPit's rules, without any Unreal in them, so they can be tested on a PC (~/ps5/blockpit/test/rules.cpp).
// x points up on the screen, y right, z out of the pit. The pit is 5 x 5 and 10 deep; cells above it are allowed while a piece turns.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace Rules
{
	constexpr int W = 5, D = 10, Top = D + 4, Most = 5;      // Most: cubes in one piece

	struct Cell { int x = 0, y = 0, z = 0; };
	inline Cell operator+(Cell a, Cell b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
	inline bool operator==(Cell a, Cell b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

	// Where the x, y and z directions of the piece point now.
	struct Turn
	{
		Cell x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
		Cell operator()(Cell c) const { return {x.x * c.x + y.x * c.y + z.x * c.z, x.y * c.x + y.y * c.y + z.y * c.z, x.z * c.x + y.z * c.y + z.z * c.z}; }
		Turn Then(const Turn& t) const { return {t(x), t(y), t(z)}; }
	};
	inline const Turn TipRight{{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}, TipLeft{{1, 0, 0}, {0, 0, 1}, {0, -1, 0}}, TipAway{{0, 0, -1}, {0, 1, 0}, {1, 0, 0}},
		SpinRight{{0, 1, 0}, {-1, 0, 0}, {0, 0, 1}}, SpinLeft{{0, -1, 0}, {1, 0, 0}, {0, 0, 1}};

	struct Shape                            // the first cell is the one it turns around
	{
		Cell cells[Most]; int n = 0;
		const Cell* begin() const { return cells; }
		const Cell* end() const { return cells + n; }
		const Cell& operator[](int i) const { return cells[i]; }
	};
	enum class Set { Flat, PietHein, Annoying };
	constexpr int Sets = 3;
	inline const std::vector<Shape> Shapes[]{
		{   // Flat
			{{{0, 0, 0}, {0, -1, 0}, {0, 1, 0}, {1, 1, 0}}, 4},     // L
			{{{0, 0, 0}, {0, -1, 0}, {0, 1, 0}, {1, 0, 0}}, 4},     // T
			{{{0, 0, 0}, {0, -1, 0}, {1, 0, 0}, {1, 1, 0}}, 4},     // S
			{{{0, 0, 0}, {0, 1, 0}, {1, 0, 0}, {1, 1, 0}}, 4},      // square
			{{{0, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 2, 0}}, 4}},    // straight
		{   // Piet Hein: the seven pieces of his Soma cube
			{{{0, 0, 0}, {0, 1, 0}, {1, 0, 0}}, 3},                 // V
			{{{0, 0, 0}, {0, -1, 0}, {0, 1, 0}, {1, 1, 0}}, 4},     // L
			{{{0, 0, 0}, {0, -1, 0}, {0, 1, 0}, {1, 0, 0}}, 4},     // T
			{{{0, 0, 0}, {0, -1, 0}, {1, 0, 0}, {1, 1, 0}}, 4},     // Z
			{{{0, 0, 0}, {0, 1, 0}, {1, 0, 0}, {0, 1, 1}}, 4},      // twist
			{{{0, 0, 0}, {0, 1, 0}, {1, 0, 0}, {1, 0, 1}}, 4},      // twist, mirrored
			{{{0, 0, 0}, {0, 1, 0}, {1, 0, 0}, {0, 0, 1}}, 4}}};    // corner

	enum Event : unsigned { Moved = 1, Turned = 2, Landed = 4, Cleared = 8, LevelUp = 16, Over = 32, Dropped = 64, Emptied = 128 };

	class Game
	{
	public:
		explicit Game(std::uint32_t seed = 1, Set from = Set::Flat) : set(from), random(seed ? seed : 1) { next = Draw(); Spawn(); }

		bool Filled(Cell c) const { return grid[c.z][c.x][c.y]; }
		bool Fits(const Shape& what, const Turn& t, Cell at) const
		{
			for (Cell c : what)
			{
				const Cell p = at + t(c);
				if (p.x < 0 || p.x >= W || p.y < 0 || p.y >= W || p.z < 0 || p.z >= Top || Filled(p)) return false;
			}
			return true;
		}
		Shape Cells(Cell at) const
		{
			Shape r = piece;
			for (Cell& c : r.cells) c = at + turn(c);
			return r;
		}
		Cell Ghost() const { Cell g = pos; while (Fits(piece, turn, g + Cell{0, 0, -1})) --g.z; return g; }

		bool Move(int dx, int dy)
		{
			if (over || !Fits(piece, turn, pos + Cell{dx, dy, 0})) return false;
			pos = pos + Cell{dx, dy, 0}; events |= Moved; Touched(); return true;
		}
		// Turns the piece. If it doesn't fit, tries the nearest free places: beside it, above it, then two away.
		bool Rotate(const Turn& t)
		{
			if (over) return false;
			static constexpr Cell kicks[]{{0, 0, 0}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {1, 1, 0}, {1, -1, 0}, {-1, 1, 0}, {-1, -1, 0}, {0, 0, 1}, {2, 0, 0}, {-2, 0, 0}, {0, 2, 0}, {0, -2, 0}, {0, 0, 2}};
			const Turn wanted = turn.Then(t);
			for (Cell k : kicks)
				if (Fits(piece, wanted, pos + k)) { turn = wanted; pos = pos + k; events |= Turned; Touched(); return true; }
			return false;
		}
		void Drop()
		{
			if (over) return;
			const Cell g = Ghost(); score += pos.z - g.z; pos = g; events |= Dropped; Lock();
		}
		// Time passes: the piece sinks, and settles after resting for half a second.
		void Step(double seconds)
		{
			if (over) return;
			if (!Fits(piece, turn, pos + Cell{0, 0, -1}))
			{
				fall = 0;
				if ((rest += seconds) >= .5) Lock();
				return;
			}
			rest = 0;
			for (fall += seconds; fall >= Interval() && Fits(piece, turn, pos + Cell{0, 0, -1}); fall -= Interval()) --pos.z;
		}
		double Interval() const { double t = 2; for (int i = 1; i < level; ++i) t *= .85; return std::max(t, .08); }

		// The best place for this piece, for the self-playing demo and the tests.
		struct Plan { Turn turn; int x = 0, y = 0; bool found = false; };
		Plan Best() const
		{
			Plan best; double top = -1e9;
			std::vector<Turn> turns{Turn{}};
			for (std::size_t i = 0; i < turns.size(); ++i)
				for (const Turn* t : {&TipRight, &TipAway, &SpinRight})
				{
					const Turn n = turns[i].Then(*t);
					if (std::none_of(turns.begin(), turns.end(), [&](const Turn& o) { return o.x == n.x && o.y == n.y; })) turns.push_back(n);
				}
			for (const Turn& t : turns)
				for (int x = 0; x < W; ++x)
					for (int y = 0; y < W; ++y)
					{
						Cell at{x, y, D};
						if (!Fits(piece, t, at)) continue;
						while (Fits(piece, t, at + Cell{0, 0, -1})) --at.z;
						const double s = Judge(t, at);
						if (s > top) { top = s; best = {t, x, y, true}; }
					}
			return best;
		}

		bool grid[Top][W][W]{};
		Set set; Shape piece, next;
		int score = 0, level = 1, layers = 0, pieces = 0;
		Turn turn; Cell pos;
		bool over = false;
		unsigned events = 0;                    // what happened since the owner last set this to 0
		Shape landed;           // the piece that settled last
		std::vector<int> full;                  // the layers it completed, lowest first, numbered as they were before clearing
		bool before[Top][W][W]{};               // the pit just before those layers went

	private:
		void Touched() { if (touches < 12) { ++touches; rest = 0; } }
		void Spawn()
		{
			piece = next; next = Draw(); turn = Turn{}; pos = {W / 2, W / 2, D - 1}; fall = rest = 0; touches = 0; ++pieces;
			if (!Fits(piece, turn, pos)) { over = true; events |= Over; }
		}
		void Lock()
		{
			landed = Cells(pos); full.clear(); events |= Landed;
			for (Cell c : landed) grid[c.z][c.x][c.y] = true;
			std::copy(&grid[0][0][0], &grid[0][0][0] + Top * W * W, &before[0][0][0]);
			int to = 0;
			for (int z = 0; z < Top; ++z)
			{
				const bool* first = &grid[z][0][0];
				if (std::all_of(first, first + W * W, [](bool b) { return b; })) { full.push_back(z); continue; }
				if (to != z) std::copy(first, first + W * W, &grid[to][0][0]);
				++to;
			}
			for (; to < Top; ++to) std::fill(&grid[to][0][0], &grid[to][0][0] + W * W, false);
			if (!full.empty())
			{
				static constexpr int points[Most + 1]{0, 100, 300, 600, 1000, 1500};
				events |= Cleared; score += points[full.size()] * level; layers += int(full.size());
				if (std::none_of(&grid[0][0][0], &grid[0][0][0] + Top * W * W, [](bool b) { return b; })) { score += 1000 * level; events |= Emptied; }
				if (const int l = 1 + layers / 3; l != level) { level = l; events |= LevelUp; }
			}
			for (int x = 0; x < W; ++x)
				for (int y = 0; y < W; ++y)
					if (grid[D][x][y]) over = true;       // still sticking out of the pit
			if (over) { events |= Over; return; }
			Spawn();
		}
		double Judge(const Turn& t, Cell at) const
		{
			bool g[Top][W][W]; std::copy(&grid[0][0][0], &grid[0][0][0] + Top * W * W, &g[0][0][0]);
			double height = 0;
			for (Cell c : piece) { const Cell p = at + t(c); g[p.z][p.x][p.y] = true; height += p.z; }
			double s = -height * .6;
			int done = 0;
			for (int z = 0; z < Top; ++z)
			{
				int n = 0; for (int i = 0; i < W * W; ++i) n += (&g[z][0][0])[i];
				if (n == W * W) ++done; else s += n * n * .012;
			}
			for (int x = 0; x < W; ++x)
				for (int y = 0; y < W; ++y)
				{
					bool roof = false;
					for (int z = Top - 1; z >= 0; --z) { if (g[z][x][y]) roof = true; else if (roof) s -= 5; }
				}
			return s + done * 12;
		}
		int Roll(int n) { random ^= random << 13; random ^= random >> 17; random ^= random << 5; return int(random % std::uint32_t(n)); }
		Shape Draw()
		{
			if (set == Set::Annoying) return Grow();
			const std::vector<Shape>& all = Shapes[int(set)];
			if (bag.empty()) bag = all;             // every piece comes by once before any comes back
			std::swap(bag[Roll(int(bag.size()))], bag.back());
			const Shape s = bag.back(); bag.pop_back(); return s;
		}
		// Three to five cubes, stuck together at random. It turns around its middle cube and never reaches further than two from it,
		// so it can always turn in the middle of an empty pit.
		Shape Grow()
		{
			static constexpr Cell sides[]{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
			for (;;)
			{
				Shape s; s.n = 1; const int dice = Roll(6), size = dice == 0 ? 3 : dice < 3 ? 4 : 5;
				while (s.n < size)
				{
					const Cell c = s[Roll(s.n)] + sides[Roll(6)];
					if (std::find(s.begin(), s.end(), c) == s.end()) s.cells[s.n++] = c;
				}
				int middle = 0, least = 1 << 30;
				for (int i = 0; i < s.n; ++i)
				{
					int far = 0; for (Cell c : s) { const int x = c.x - s[i].x, y = c.y - s[i].y, z = c.z - s[i].z; far += x * x + y * y + z * z; }
					if (far < least) { least = far; middle = i; }
				}
				std::swap(s.cells[0], s.cells[middle]);
				const Cell m = s[0]; bool reach = true;
				for (int i = 0; i < s.n; ++i) { Cell& c = s.cells[i]; c = {c.x - m.x, c.y - m.y, c.z - m.z}; reach = reach && std::max({std::abs(c.x), std::abs(c.y), std::abs(c.z)}) <= 2; }
				if (reach) return s;
			}
		}
		std::uint32_t random; std::vector<Shape> bag; int touches = 0;
		double fall = 0, rest = 0;
	};
}
