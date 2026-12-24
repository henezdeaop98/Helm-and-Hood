#pragma once
// Lets a hood down: the worn mesh itself is refined, its outer sheet simulated as cloth while the front edge is drawn back over
// the head, and the lining carried along. No game types. Space: the body's rest pose, z up, +y forward, game units.
#include "Vec.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>

namespace fx::hood
{
	using Tri = std::array<int, 3>;
	inline V3 operator-(const V3& a) { return a * -1.0f; }

	// Signed distance to what he wears, on a grid. Only near the surface; far away it reads kFar.
	class Body
	{
	public:
		static constexpr float kFar = 4.0f, kCell = 0.8f;

		void Build(const std::vector<V3>& p, const std::vector<Tri>& t, V3 lo, V3 hi)
		{
			_lo = lo;
			_n = { int((hi.x - lo.x) / kCell) + 2, int((hi.y - lo.y) / kCell) + 2, int((hi.z - lo.z) / kCell) + 2 };
			_d.assign(std::size_t(_n[0]) * _n[1] * _n[2], kFar);
			std::vector<V3> n(p.size());
			std::map<std::array<int, 3>, V3> at;  // smooth over seams
			auto key = [](const V3& v) { return std::array{ int(std::lround(v.x * 50)), int(std::lround(v.y * 50)), int(std::lround(v.z * 50)) }; };
			for (auto& f : t) {
				const V3 c = Unit(Cross(p[f[1]] - p[f[0]], p[f[2]] - p[f[0]]), { 0, 0, 0 });
				for (int k = 0; k < 3; ++k) {
					const V3 a = Unit(p[f[(k + 1) % 3]] - p[f[k]]), b = Unit(p[f[(k + 2) % 3]] - p[f[k]]);
					auto&    s = at[key(p[f[k]])];
					s = s + c * std::acos(std::clamp(Dot(a, b), -1.0f, 1.0f));
				}
			}
			for (std::size_t i = 0; i < p.size(); ++i) n[i] = Unit(at[key(p[i])]);
			for (auto& f : t) {
				const V3 &a = p[f[0]], &b = p[f[1]], &c = p[f[2]];
				int      l[3], h[3];
				const float mn[3]{ std::min({ a.x, b.x, c.x }) - lo.x, std::min({ a.y, b.y, c.y }) - lo.y, std::min({ a.z, b.z, c.z }) - lo.z };
				const float mx[3]{ std::max({ a.x, b.x, c.x }) - lo.x, std::max({ a.y, b.y, c.y }) - lo.y, std::max({ a.z, b.z, c.z }) - lo.z };
				for (int k = 0; k < 3; ++k) l[k] = std::max(0, int(std::floor((mn[k] - 3) / kCell))), h[k] = std::min(_n[k] - 1, int((mx[k] + 3) / kCell) + 1);
				for (int z = l[2]; z <= h[2]; ++z)
					for (int y = l[1]; y <= h[1]; ++y)
						for (int x = l[0]; x <= h[0]; ++x) {
							const V3 q = _lo + V3{ x * kCell, y * kCell, z * kCell };
							V3       w;
							const V3 c0 = Nearest(q, a, b, c, w);
							const float d = Len(q - c0);
							auto&       cell = _d[At(x, y, z)];
							if (d < std::abs(cell)) cell = Dot(q - c0, n[f[0]] * w.x + n[f[1]] * w.y + n[f[2]] * w.z) < 0 ? -d : d;
						}
			}
		}
		float Dist(const V3& p, V3* grad = nullptr) const
		{
			const float g[3]{ (p.x - _lo.x) / kCell, (p.y - _lo.y) / kCell, (p.z - _lo.z) / kCell };
			int         i[3];
			float       f[3];
			for (int k = 0; k < 3; ++k) {
				i[k] = int(std::floor(g[k])), f[k] = g[k] - i[k];
				if (i[k] < 0 || i[k] >= _n[k] - 1) return kFar;
			}
			float v[2][2][2];
			for (int c = 0; c < 8; ++c) v[c >> 2][c >> 1 & 1][c & 1] = _d[At(i[0] + (c & 1), i[1] + (c >> 1 & 1), i[2] + (c >> 2))];
			auto mix = [](float a, float b, float t) { return a + (b - a) * t; };
			auto face = [&](int z) { return mix(mix(v[z][0][0], v[z][0][1], f[0]), mix(v[z][1][0], v[z][1][1], f[0]), f[1]); };
			const float d = mix(face(0), face(1), f[2]);
			if (grad) {
				float x = 0, y = 0;
				for (int z = 0; z < 2; ++z) {
					const float wz = z ? f[2] : 1 - f[2];
					x += wz * mix(v[z][0][1] - v[z][0][0], v[z][1][1] - v[z][1][0], f[1]);
					y += wz * (mix(v[z][1][0], v[z][1][1], f[0]) - mix(v[z][0][0], v[z][0][1], f[0]));
				}
				*grad = Unit({ x, y, face(1) - face(0) });
			}
			return d;
		}
		static V3 Nearest(const V3& p, const V3& a, const V3& b, const V3& c, V3& w)  // w: barycentric
		{
			const V3    ab = b - a, ac = c - a, ap = p - a;
			const float d1 = Dot(ab, ap), d2 = Dot(ac, ap);
			if (d1 <= 0 && d2 <= 0) return w = { 1, 0, 0 }, a;
			const V3    bp = p - b;
			const float d3 = Dot(ab, bp), d4 = Dot(ac, bp);
			if (d3 >= 0 && d4 <= d3) return w = { 0, 1, 0 }, b;
			const float vc = d1 * d4 - d3 * d2;
			if (vc <= 0 && d1 >= 0 && d3 <= 0) {
				const float v = d1 / (d1 - d3);
				return w = { 1 - v, v, 0 }, a + ab * v;
			}
			const V3    cp = p - c;
			const float d5 = Dot(ab, cp), d6 = Dot(ac, cp);
			if (d6 >= 0 && d5 <= d6) return w = { 0, 0, 1 }, c;
			const float vb = d5 * d2 - d1 * d6;
			if (vb <= 0 && d2 >= 0 && d6 <= 0) {
				const float v = d2 / (d2 - d6);
				return w = { 1 - v, 0, v }, a + ac * v;
			}
			const float va = d3 * d6 - d5 * d4;
			if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
				const float v = (d4 - d3) / ((d4 - d3) + (d5 - d6));
				return w = { 0, 1 - v, v }, b + (c - b) * v;
			}
			const float s = va + vb + vc;
			if (std::abs(s) < 1e-12f) return w = { 1, 0, 0 }, a;
			w = { va / s, vb / s, vc / s };
			return a * w.x + b * w.y + c * w.z;
		}

	private:
		std::size_t        At(int x, int y, int z) const { return (std::size_t(z) * _n[1] + y) * _n[0] + x; }
		V3                 _lo;
		std::array<int, 3> _n{};
		std::vector<float> _d;
	};

	// The mesh as drawn. from/mix: every point as a blend of the original ones, for texture places, tangents and weights.
	struct Mesh
	{
		std::vector<V3>                  p;
		std::vector<Tri>                 t;
		std::vector<std::array<int, 2>>  half;  // the two points it lies between, the same twice for an original
	};
	inline void Refine(Mesh& m)
	{
		std::map<std::pair<int, int>, int> mid;
		std::vector<Tri>                   out;
		auto                               halfway = [&](int a, int b) {
            const auto k = std::minmax(a, b);
            auto [it, fresh] = mid.try_emplace({ k.first, k.second }, int(m.p.size()));
            if (fresh) m.p.push_back((m.p[a] + m.p[b]) * 0.5f), m.half.push_back({ a, b });
            return it->second;
		};
		for (auto& f : m.t) {
			const int a = halfway(f[0], f[1]), b = halfway(f[1], f[2]), c = halfway(f[2], f[0]);
			out.push_back({ f[0], a, c }), out.push_back({ a, f[1], b }), out.push_back({ c, b, f[2] }), out.push_back({ a, b, c });
		}
		m.t = std::move(out);
	}

	// What becomes of each loose piece of what he wears on his head.
	enum class Role : char
	{
		kCloth,  // the hood
		kFace,   // a cloth over mouth and nose, pulled down round the neck before the hood goes
		kRide,   // sewn on: goes where the cloth under it goes
		kStill   // stays where it is: a bib, a brooch
	};
	struct Parts
	{
		std::vector<Role> of;  // every triangle's
		bool              hood = false, face = false, open = false;  // open: his face looks out of it
	};
	inline std::array<int, 3> Key(const V3& q) { return { int(std::lround(q.x * 50)), int(std::lround(q.y * 50)), int(std::lround(q.z * 50)) }; }
	inline Parts Sort(const Mesh& m, const V3& head)
	{
		std::map<std::array<int, 3>, int> at;
		std::vector<int>                  node, up;
		for (auto& q : m.p) node.push_back(at.try_emplace(Key(q), int(at.size())).first->second);
		for (int i = 0; i < int(at.size()); ++i) up.push_back(i);
		auto root = [&](int i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; };
		for (auto& f : m.t) up[root(node[f[1]])] = root(node[f[0]]), up[root(node[f[2]])] = root(node[f[0]]);
		struct Piece { V3 lo{ 1e9f, 1e9f, 1e9f }, hi{ -1e9f, -1e9f, -1e9f }; float area = 0; Role role = Role::kStill; };
		std::map<int, Piece> piece;
		for (auto& f : m.t) {
			auto& c = piece[root(node[f[0]])];
			for (int i : f) {
				const V3& q = m.p[i];
				c.lo = { std::min(c.lo.x, q.x), std::min(c.lo.y, q.y), std::min(c.lo.z, q.z) }, c.hi = { std::max(c.hi.x, q.x), std::max(c.hi.y, q.y), std::max(c.hi.z, q.z) };
			}
			c.area += Len(Cross(m.p[f[1]] - m.p[f[0]], m.p[f[2]] - m.p[f[0]]));
		}
		Parts  o;
		float  most = 0;
		for (auto& [k, c] : piece)
			if (c.hi.z > head.z + 3) most = std::max(most, c.area);
		for (auto& [k, c] : piece) {
			if (c.hi.z > head.z + 3 && c.area > 0.15f * most) c.role = Role::kCloth, o.hood = true;
			else if (c.hi.z <= head.z + 3 && c.hi.z > head.z - 4 && c.lo.z < head.z - 10 && c.hi.y > head.y + 5 && c.hi.x - c.lo.x > 8 && c.hi.y - c.lo.y > 10) c.role = Role::kFace, o.face = true;
		}
		// Small pieces that lie on the hood go along with it.
		std::vector<Tri> cloth;
		for (auto& f : m.t)
			if (piece[root(node[f[0]])].role == Role::kCloth) cloth.push_back(f);
		std::map<int, float> off;
		std::vector<char>    seen(m.p.size());
		for (auto& f : m.t) {
			const int k = root(node[f[0]]);
			if (piece[k].role != Role::kStill) continue;
			for (int i : f) {
				if (std::exchange(seen[i], char(1))) continue;
				float near = 1e9f;
				for (auto& c : cloth) {
					V3 w;
					near = std::min(near, Len(m.p[i] - Body::Nearest(m.p[i], m.p[c[0]], m.p[c[1]], m.p[c[2]], w)));
				}
				off[k] = std::max(off[k], near);
			}
		}
		for (auto& [k, d] : off)
			if (d < 2.5f && o.hood) piece[k].role = Role::kRide;
		for (auto& f : m.t) o.of.push_back(piece[root(node[f[0]])].role);
		// Can he look out? From the middle of his head to the front, about the height of the nose.
		int shut = 0;
		for (const float x : { -1.5f, 0.0f, 1.5f })
			for (const float z : { -1.0f, -3.0f, -5.0f }) {
				bool hit = false;
				for (auto& f : cloth) {
					const V3 &a = m.p[f[0]], &b = m.p[f[1]], &c = m.p[f[2]];
					const float px = head.x + x, pz = head.z + z, d = (b.x - a.x) * (c.z - a.z) - (c.x - a.x) * (b.z - a.z);
					if (std::abs(d) < 1e-6f) continue;
					const float u = ((px - a.x) * (c.z - a.z) - (c.x - a.x) * (pz - a.z)) / d, v = ((b.x - a.x) * (pz - a.z) - (px - a.x) * (b.z - a.z)) / d;
					if (u >= 0 && v >= 0 && u + v <= 1 && a.y + (b.y - a.y) * u + (c.y - a.y) * v > head.y) hit = true;
				}
				shut += hit;
			}
		o.open = shut < 5;
		return o;
	}

	struct Tune
	{
		float gravity = 900, stretch = 1e-6f, bend = 1e-3f, damp = 0.985f, gap = 1.1f, skin = 0.55f, rub = 0.5f;
		float apart = 7.5f, sub = 40, ease = 1e9f, give = 1.35f, grab = 1.0f, smooth = 2, lining = 0.35f;
		float pull = 1.1f, settle = 0.8f, back = -13.0f, low = -12.0f, lift = 1.0f;  // seconds, seconds, where the edge is let go (from the head's middle)
		float neck = 17, crest = 6.5f, over = 1.8f, drop = 0.5f;  // how far below the head's middle a cape begins; a face cloth: how high it stands once folded, how far out
	};

	class Fold
	{
	public:
		Mesh             mesh;
		std::vector<int> toWeld;           // drawn point -> cloth node
		std::vector<V3>  x, rest, shown;   // nodes: solved, worn, as drawn
		std::vector<char> outer;           // node is on the outer sheet (or its edge)
		std::vector<char> pinned;
		V3               head;             // middle of the skull
		Tune             tune;
		int              hold[2]{ -1, -1 };  // left, right: nodes on the edge for the hands

		static Mesh Finer(const std::vector<V3>& p, const std::vector<Tri>& t, int refine)
		{
			Mesh m;
			m.p = p, m.t = t;
			for (int i = 0; i < int(p.size()); ++i) m.half.push_back({ i, i });
			for (int k = 0; k < refine; ++k) Refine(m);
			return m;
		}
		bool Build(Mesh a_mesh, const std::vector<Role>& a_of, Role a_mine, const V3& a_head, const Body& body)
		{
			head = a_head, _body = &body, _face = a_mine == Role::kFace;
			mesh = std::move(a_mesh);
			Weld(a_of, a_mine);
			Sides();
			Springs();
			Pins();
			Reach();
			Lining();
			_v.assign(x.size(), {});
			_t = 0;
			return !_edges.empty() && !_grip.empty();
		}
		float Length() const { return tune.pull + tune.settle; }
		void  Step(float dt)
		{
			const int kSub = int(tune.sub);
			const float   h = dt / kSub;
			Neighbours();
			for (int s = 0; s < kSub; ++s) {
				_t += h;
				auto was = x;
				for (int i : _cloth)
					if (!pinned[i]) _v[i].z -= tune.gravity * h, _v[i] = _v[i] * std::pow(tune.damp, h * 480), x[i] = x[i] + _v[i] * h;
				Pull();
				for (auto& e : _edges) Hold(e, tune.stretch / (h * h));
				for (auto& e : _bends) Hold(e, tune.bend / (h * h));
				Apart();
				for (int i : _cloth) {
					if (pinned[i]) continue;
					V3          g;
					const float d = _body->Dist(x[i], &g), want = std::min(tune.skin, _clear[i]);
					if (d < want) {
						x[i] = x[i] + g * std::min(want - d, 0.5f);
						V3       move = x[i] - was[i];
						move = move - g * Dot(move, g);
						x[i] = x[i] - move * tune.rub * (_t > tune.pull ? 1.0f : 0.1f);
					}
				}
				for (int i : _cloth) {
					_v[i] = (x[i] - was[i]) * (1 / h);
					if (const float l = Len(_v[i]); l > 120) _v[i] = _v[i] * (120 / l);
				}
			}
			Carry();
		}
		// How badly it sits: longest stretch of an edge, deepest point in the body.
		void Judge(float& stretch, float& deep) const
		{
			stretch = 1, deep = 0;
			for (auto& e : _edges) stretch = std::max(stretch, Len(x[e.a] - x[e.b]) / e.l);
			for (int i : _cloth)
				if (!pinned[i]) deep = std::max(deep, std::min(0.0f, _clear[i]) - _body->Dist(x[i]));
		}
		// How free every point is: 0 where it's held, 1 from a_far along the cloth.
		std::vector<float> Free(float a_far) const
		{
			std::vector<float> far(x.size(), 1e9f);
			for (int i : _cloth)
				if (pinned[i]) far[i] = 0;
			for (bool more = true; more;) {
				more = false;
				for (auto& e : _edges) {
					if (far[e.a] + e.l < far[e.b] - 1e-3f) far[e.b] = far[e.a] + e.l, more = true;
					if (far[e.b] + e.l < far[e.a] - 1e-3f) far[e.a] = far[e.b] + e.l, more = true;
				}
			}
			for (auto& f : far) f = Smooth(f / a_far);
			for (std::size_t i = 0; i < far.size(); ++i)
				if (!_kind[i]) far[i] = 0;
			for (auto& b : _carried) far[b.i] = far[b.f[0]] * b.w.x + far[b.f[1]] * b.w.y + far[b.f[2]] * b.w.z;
			return far;
		}
		std::size_t Cloth() const { return _cloth.size(); }

	private:
		struct Edge { int a, b; float l; };

		void Weld(const std::vector<Role>& a_of, Role a_mine)
		{
			std::map<std::array<int, 3>, int> at;
			x.clear(), toWeld.clear();
			for (auto& q : mesh.p) {
				auto [it, fresh] = at.try_emplace(Key(q), int(x.size()));
				if (fresh) x.push_back(q);
				toWeld.push_back(it->second);
			}
			rest = shown = x;
			_tri.clear(), _kind.assign(x.size(), 0);
			for (std::size_t k = 0; k < mesh.t.size(); ++k) {
				auto&     f = mesh.t[k];
				const Tri w{ toWeld[f[0]], toWeld[f[1]], toWeld[f[2]] };
				if (!_face && a_of[k] == Role::kRide)
					for (int i : w) _kind[i] = 2;
				if (a_of[k] != a_mine) continue;
				for (int i : w) _kind[i] = 1;
				if (w[0] != w[1] && w[1] != w[2] && w[2] != w[0]) _tri.push_back(w);
			}
		}
		// Outside or lining: does the surface look away from the hood's hollow? Decided by neighbours together, so that folds don't speckle.
		void Sides()
		{
			std::vector<float> s;
			std::map<std::pair<int, int>, std::vector<int>> by;
			const V3 middle = head;
			for (int k = 0; k < int(_tri.size()); ++k) {
				auto&    f = _tri[k];
				const V3 n = Unit(Cross(x[f[1]] - x[f[0]], x[f[2]] - x[f[0]])), c = (x[f[0]] + x[f[1]] + x[f[2]]) * (1 / 3.0f);
				const V3 m{ middle.x, middle.y, std::min(middle.z, c.z) };  // a column below the head
				s.push_back(Dot(n, Unit(c - m)));
				for (int q = 0; q < 3; ++q) by[std::minmax(f[q], f[(q + 1) % 3])].push_back(k);
			}
			for (int pass = 0; pass < 12; ++pass) {
				auto o = s;
				for (auto& [e, l] : by)
					if (l.size() == 2) {
						auto normal = [&](int k) { return Unit(Cross(x[_tri[k][1]] - x[_tri[k][0]], x[_tri[k][2]] - x[_tri[k][0]])); };
						const float w = std::max(0.0f, Dot(normal(l[0]), normal(l[1]))) * 0.3f;  // sharp turns, the hem, keep them apart
						o[l[0]] += w * s[l[1]], o[l[1]] += w * s[l[0]];
					}
				for (auto& v : o) v = std::clamp(v, -1.0f, 1.0f);
				s = o;
			}
			// Patches of outside surrounded by lining hang on nothing: they are lining too.
			std::vector<int> up(x.size());
			for (int i = 0; i < int(up.size()); ++i) up[i] = i;
			auto root = [&](int i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; };
			for (int k = 0; k < int(_tri.size()); ++k)
				if (s[k] > 0) up[root(_tri[k][1])] = root(_tri[k][0]), up[root(_tri[k][2])] = root(_tri[k][0]);
			std::map<int, float> area;
			float                most = 0;
			for (int k = 0; k < int(_tri.size()); ++k)
				if (auto& f = _tri[k]; s[k] > 0) most = std::max(most, area[root(f[0])] += Len(Cross(x[f[1]] - x[f[0]], x[f[2]] - x[f[0]])));
			outer.assign(x.size(), 0), _shell.clear();
			for (int k = 0; k < int(_tri.size()); ++k)
				if (s[k] > 0 && area[root(_tri[k][0])] > 0.08f * most) {
					_shell.push_back(_tri[k]);
					for (int i : _tri[k]) outer[i] = 1;
				}
			_cloth.clear();
			for (int i = 0; i < int(x.size()); ++i)
				if (outer[i]) _cloth.push_back(i);
		}
		void Springs()
		{
			std::map<std::pair<int, int>, std::vector<int>> by;
			for (auto& f : _shell)
				for (int q = 0; q < 3; ++q) by[std::minmax(f[q], f[(q + 1) % 3])].push_back(f[(q + 2) % 3]);
			_edges.clear(), _bends.clear(), _rim.assign(x.size(), 0), _beside.assign(x.size(), {});
			for (auto& [e, l] : by) {
				_edges.push_back({ e.first, e.second, Len(x[e.first] - x[e.second]) });
				_beside[e.first].push_back(e.second), _beside[e.second].push_back(e.first);
				if (l.size() == 2) _bends.push_back({ l[0], l[1], Len(x[l[0]] - x[l[1]]) });
				else _rim[e.first] = _rim[e.second] = 1;
			}
			_clear.assign(x.size(), 99.0f);
			for (int i : _cloth) _clear[i] = _body->Dist(x[i]);  // where the maker already sank it into the armour, leave it so
		}
		void Pins()
		{
			float lo = 1e9f, hi = -1e9f;
			for (int i : _cloth) lo = std::min(lo, x[i].z), hi = std::max(hi, x[i].z);
			constexpr int      kPart = 24;
			std::vector<float> hem(kPart, 1e9f);
			auto               part = [&](const V3& q) { return std::clamp(int((std::atan2(q.y - head.y, q.x - head.x) / (2 * kPi) + 0.5f) * kPart), 0, kPart - 1); };
			for (int i : _cloth) hem[part(x[i])] = std::min(hem[part(x[i])], x[i].z);
			pinned.assign(x.size(), 0);
			for (int i : _cloth) pinned[i] = x[i].z < hem[part(x[i])] + 1.2f && x[i].z < lo + 0.42f * (hi - lo);
			// With a cape on it, or a broad collar, only what is above the shoulders is hood.
			if (!_face && lo < head.z - 34)
				for (int i : _cloth)
					if (x[i].z < head.z - tune.neck || (x[i].z < head.z - tune.neck + 6 && std::hypot(x[i].x - head.x, x[i].y - head.y + 2) > 15)) pinned[i] = 1;
			if (_face) return Rim(hem, part);
			// the top of the face opening is what the hands take
			int   best = -1;
			float top = -1e9f;
			for (int i : _cloth)
				if (_rim[i] && !pinned[i] && x[i].y > head.y && x[i].z > top) top = x[i].z, best = i;
			_grip.clear();
			if (best < 0) return;
			for (int i : _cloth)
				if (_rim[i] && !pinned[i] && Len(x[i] - x[best]) < 5.5f) _grip.push_back(i);
			_from = x[best];
			// where the hands take it: on the edge, to either side of the middle
			for (int side = 0; side < 2; ++side) {
				const V3 want = _from + V3{ side ? tune.apart : -tune.apart, -1.0f, -2.5f };
				float    near = 1e9f;
				for (int i : _cloth)
					if (_rim[i] && !pinned[i] && Len(x[i] - _from) < 8.5f && std::abs(x[i].x - _from.x) < 7)
						if (const float d = Len(x[i] - want); d < near) near = d, hold[side] = i;
			}
		}
		// A face cloth: its whole upper edge goes down, folded outwards over itself. Every point of the edge has its own way.
		template <class Part>
		void Rim(const std::vector<float>& a_hem, const Part& a_part)
		{
			_grip.clear(), _way.clear();
			for (int i : _cloth)
				if (_rim[i] && !pinned[i] && x[i].z > a_hem[a_part(x[i])] + 3) _grip.push_back(i);
			if (_grip.empty()) return;
			int best = _grip[0];
			for (int i : _grip)
				if (x[i].y - head.y + 0.3f * x[i].z > x[best].y - head.y + 0.3f * x[best].z) best = i;
			_from = x[best];
			const V3 axis{ head.x, head.y - 3, 0 };
			for (int i : _grip) {
				const V3 out = Unit(V3{ x[i].x - axis.x, x[i].y - axis.y, 0 });
				V3       hem;  // the held edge below it
				float    near = 1e9f;
				for (int j : _cloth)
					if (pinned[j])
						if (const float d = Len(Unit(V3{ x[j].x - axis.x, x[j].y - axis.y, 0 }) - out); d < near) near = d, hem = x[j];
				const float l = Len(x[i] - hem) * 1.1f, crest = std::min(0.6f * l, tune.crest);
				const float r = std::hypot(hem.x - axis.x, hem.y - axis.y) + tune.over;
				_way.push_back({ axis.x + out.x * r, axis.y + out.y * r, hem.z + std::max(2 * crest - l, tune.drop) });
			}
			for (int side = 0; side < 2; ++side) {
				const V3 want{ head.x + (side ? 4.0f : -4.0f), _from.y - 2, _from.z };
				float    near = 1e9f;
				for (int i : _grip)
					if (const float d = Len(x[i] - want); d < near) near = d, hold[side] = i;
			}
		}
		void Lining()
		{
			_carried.clear();
			for (int i = 0; i < int(x.size()); ++i) {
				if (outer[i] || !_kind[i]) continue;
				Bound b{ i, {}, {}, 0 };
				float near = 1e9f;
				for (auto& f : _shell) {
					V3          w;
					const V3    c = Body::Nearest(x[i], x[f[0]], x[f[1]], x[f[2]], w);
					const float d = Len(x[i] - c);
					if (d < near) near = d, b.f = f, b.w = w, b.off = x[i] - c;
				}
				b.d = near;
				_carried.push_back(b);
			}
			// the offset in the frame of the triangle it hangs on
			for (auto& b : _carried) {
				V3 u, v, n;
				Frame(b, u, v, n, x);
				b.off = { Dot(b.off, u), Dot(b.off, v), Dot(b.off, n) };
			}
			std::map<std::pair<int, int>, int> seen;
			_seams.clear();
			for (auto& f : _tri)
				for (int q = 0; q < 3; ++q)
					if (const int a = f[q], b = f[(q + 1) % 3]; (!outer[a] || !outer[b]) && seen.try_emplace(std::minmax(a, b), 0).second) _seams.push_back({ a, b, Len(x[a] - x[b]) });
		}
		void Pull()
		{
			const float hold = _t < tune.pull ? 1.0f : 1 - (_t - tune.pull) / tune.ease;  // let go gently, or it springs back
			if (hold <= 0) return;
			const float t = Smooth(_t / tune.pull);
			if (_face) {
				for (std::size_t k = 0; k < _grip.size(); ++k) {
					const int i = _grip[k];
					const V3  a = rest[i], out = Unit(V3{ a.x - head.x, a.y - head.y + 3, 0 });
					const V3  to = Lerp(a, _way[k], t) + out * (tune.lift * std::sin(t * kPi)), d = to - x[i];  // out over nose and chin
					x[i] = x[i] + d * (std::min(1.0f, tune.grab / std::max(Len(d), 1e-4f)) * hold * hold * hold);
				}
				return;
			}
			// on an arc over the skull, from the brow to behind the neck
			const V3    a = _from - head;
			const float a0 = std::atan2(a.z, a.y), a1 = std::atan2(tune.low, tune.back) + 2 * kPi * (tune.low < 0 ? 1 : 0);
			const float r0 = std::hypot(a.y, a.z), r1 = std::hypot(tune.low, tune.back);
			const float ang = a0 + (a1 - a0) * t, r = r0 + (r1 - r0) * t + tune.lift * std::sin(t * kPi);
			const V3    to{ _from.x + (head.x - _from.x) * t, head.y + r * std::cos(ang), head.z + r * std::sin(ang) };
			const Q     turn = AxisAngle({ 1, 0, 0 }, (ang - a0) * 0.8f);
			V3 shift;  // no further than the cloth reaches from where it is held
			for (int pass = 0; pass < 8; ++pass)
				for (auto& [pin, far] : _reach) {
					const V3    d = to + shift - x[pin];
					const float l = Len(d);
					if (l > far) shift = shift - d * ((l - far) / l);
				}
			for (int i : _grip) {
				const V3 d = to + shift + Rot(turn, rest[i] - _from) - x[i];
				x[i] = x[i] + d * (std::min(1.0f, tune.grab / std::max(Len(d), 1e-4f)) * hold * hold * hold);
			}
		}
		// Along the cloth from the grip to every held point.
		void Reach()
		{
			std::vector<float> far(x.size(), 1e9f);
			std::vector<std::pair<float, int>> heap;
			auto more = [](auto& a, auto& b) { return a.first > b.first; };
			for (int i : _grip) far[i] = Len(x[i] - _from), heap.push_back({ far[i], i });
			std::make_heap(heap.begin(), heap.end(), more);
			while (!heap.empty()) {
				std::pop_heap(heap.begin(), heap.end(), more);
				const auto [d, i] = heap.back();
				heap.pop_back();
				if (d > far[i]) continue;
				for (int j : _beside[i])
					if (const float n = d + Len(x[i] - x[j]); n < far[j]) far[j] = n, heap.push_back({ n, j }), std::push_heap(heap.begin(), heap.end(), more);
			}
			_reach.clear();
			for (int i : _cloth)
				if (pinned[i] && far[i] < 1e8f) _reach.push_back({ i, far[i] * tune.give });
		}
		void Hold(const Edge& e, float soft)
		{
			const float wa = Fixed(e.a) ? 0.0f : 1.0f, wb = Fixed(e.b) ? 0.0f : 1.0f;
			if (wa + wb == 0) return;
			const V3    d = x[e.b] - x[e.a];
			const float l = Len(d);
			if (l < 1e-5f) return;
			const V3 c = d * ((l - e.l) / l / (wa + wb + soft));
			x[e.a] = x[e.a] + c * wa, x[e.b] = x[e.b] - c * wb;
		}
		bool Fixed(int i) const { return pinned[i] != 0; }
		void Neighbours()
		{
			_close.clear();
			for (std::size_t a = 0; a < _cloth.size(); ++a)
				for (std::size_t b = a + 1; b < _cloth.size(); ++b) {
					const int i = _cloth[a], j = _cloth[b];
					if (Fixed(i) && Fixed(j)) continue;
					const V3 d = x[i] - x[j];
					if (Dot(d, d) > 9) continue;
					const float l = Len(rest[i] - rest[j]);
					_close.push_back({ i, j, std::min(tune.gap, l * 0.8f) });
				}
		}
		void Apart()
		{
			for (auto& e : _close) {
				const V3    d = x[e.b] - x[e.a];
				const float q = Dot(d, d);
				if (q >= e.l * e.l || q < 1e-8f) continue;
				const float wa = Fixed(e.a) ? 0.0f : 1.0f, wb = Fixed(e.b) ? 0.0f : 1.0f, l = std::sqrt(q);
				const V3    c = d * ((l - e.l) / l / (wa + wb));
				x[e.a] = x[e.a] + c * wa, x[e.b] = x[e.b] - c * wb;
			}
		}
		struct Bound { int i; Tri f; V3 w; float d; V3 off; Bound(int a, Tri b, V3 c, float e) : i(a), f(b), w(c), d(e) {} };
		static void Frame(const Bound& b, V3& u, V3& v, V3& n, const std::vector<V3>& x)
		{
			n = Unit(Cross(x[b.f[1]] - x[b.f[0]], x[b.f[2]] - x[b.f[0]]));
			u = Unit(x[b.f[1]] - x[b.f[0]]), v = Cross(n, u);
		}
		void Carry()
		{
			const float in = Smooth(_t / 0.4f);
			shown = x;
			for (int pass = 0; pass < int(tune.smooth); ++pass) {
				const auto from = shown;
				for (int i : _cloth) {
					if (pinned[i] || _beside[i].empty()) continue;
					V3 m;
					for (int j : _beside[i]) {
						if (_rim[i] && !_rim[j]) continue;
						m = m + V3{ from[j].x, from[j].y, from[j].z }, _count += 1;
					}
					if (_count) shown[i] = Lerp(from[i], m * (1.0f / _count), 0.5f * in);
					_count = 0;
				}
			}
			std::vector<V3> n(x.size());
			for (auto& f : _shell) {
				const V3 c = Cross(shown[f[1]] - shown[f[0]], shown[f[2]] - shown[f[0]]);
				for (int i : f) n[i] = n[i] + c;
			}
			for (int i : _cloth) n[i] = Unit(n[i]);
			for (auto& b : _carried) {
				V3 u, v, nn;
				Frame(b, u, v, nn, shown);
				const V3    on = shown[b.f[0]] * b.w.x + shown[b.f[1]] * b.w.y + shown[b.f[2]] * b.w.z;
				const V3    full = on + u * b.off.x + v * b.off.y + nn * b.off.z;
				const V3    thin = on - Unit(n[b.f[0]] * b.w.x + n[b.f[1]] * b.w.y + n[b.f[2]] * b.w.z) * std::min(b.d, tune.lining);
				shown[b.i] = _kind[b.i] == 2 ? full : Lerp(full, thin, in);
			}
			// Where neighbours of the lining hang on parts that went different ways, they stay together all the same.
			for (int pass = 0; pass < 8; ++pass)
				for (auto& e : _seams) {
					const V3    d = shown[e.b] - shown[e.a];
					const float l = Len(d), most = std::max(e.l * 2.5f, e.l + 1.0f);
					if (l <= most) continue;
					const float wa = outer[e.a] ? 0.0f : 1.0f, wb = outer[e.b] ? 0.0f : 1.0f;
					const V3    c = d * ((l - most) / l / (wa + wb));
					shown[e.a] = shown[e.a] + c * wa, shown[e.b] = shown[e.b] - c * wb;
				}
		}

		const Body*                   _body = nullptr;
		std::vector<Tri>              _tri, _shell;
		std::vector<int>              _cloth, _grip;
		std::vector<Edge>             _edges, _bends, _close, _seams;
		std::vector<std::vector<int>> _beside;
		std::vector<char>             _rim, _kind;  // kind: 1 this cloth, 2 sewn onto it, 0 not ours
		std::vector<V3>               _way;         // a face cloth: where each point of the edge goes
		bool                          _face = false;
		std::vector<float>            _clear;
		std::vector<Bound>            _carried;
		std::vector<V3>               _v;
		std::vector<std::pair<int, float>> _reach;
		V3                            _from;
		float                         _t = 0;
		int                           _count = 0;
	};
}
