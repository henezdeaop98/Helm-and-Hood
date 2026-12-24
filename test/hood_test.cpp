// hood_test <in.bin> <out.bin> <fps> [name=value ...]: lets a hood down over a man and writes every frame
#define _CRT_SECURE_NO_WARNINGS
#include "../src/Lower.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
using namespace fx;
template <class T> std::vector<T> Get(FILE* f) { std::uint32_t n = 0; fread(&n, 4, 1, f); std::vector<T> v(n); fread(v.data(), sizeof(T), n, f); return v; }
template <class T> void Put(FILE* f, const std::vector<T>& v) { const auto n = std::uint32_t(v.size()); fwrite(&n, 4, 1, f); fwrite(v.data(), sizeof(T), n, f); }
int main(int c, char** a)
{
	if (c < 4) return 2;
	FILE* f = fopen(a[1], "rb");
	const auto hp = Get<V3>(f); const auto ht = Get<hood::Tri>(f); const auto bp = Get<V3>(f); const auto bt = Get<hood::Tri>(f); const auto hd = Get<V3>(f);
	fclose(f);
	const float fps = float(atof(a[3]));
	struct { hood::Tune tune; } h; int refine = -1;
	for (int k = 4; k < c; ++k) {
		std::string s = a[k]; const auto q = s.find('='); const float v = float(atof(s.c_str() + q + 1)); s.resize(q); auto& t = h.tune;
#define SET(n) if (s == #n) t.n = v;
		SET(gravity) SET(stretch) SET(bend) SET(damp) SET(gap) SET(skin) SET(rub) SET(pull) SET(settle) SET(back) SET(low) SET(lift) SET(give) SET(ease) SET(sub) SET(grab) SET(smooth) SET(lining) SET(neck) SET(crest) SET(over) SET(drop)
		if (s == "refine") refine = int(v);
	}
	auto now = [] { return std::chrono::steady_clock::now(); }; auto ms = [&](auto t) { return std::chrono::duration<double, std::milli>(now() - t).count(); };
	auto t0 = now(); const auto o = Folded::Make(hp, ht, hd[0], bp, bt, &h.tune, refine);
	if (o.at.empty()) { puts("refused"); return 1; }
	int pins = 0; for (char q : o.pinned) pins += q;
	float worst = 1;  // the longest any edge ever gets, among the points that count
	for (const auto& x : o.at) for (const auto& t : o.mesh.t) for (int e = 0; e < 3; ++e) { const int a0 = o.weld[t[e]], b0 = o.weld[t[(e + 1) % 3]]; const float l = Len(o.rest[a0] - o.rest[b0]); if (l > 0.8f) worst = std::max(worst, Len(x[a0] - x[b0]) / l); }
	printf("nodes %zu pinned %d%s, stretch %.2f (worst %.2f) deepest %.2f, %.0f ms, face %.2f of %.2f s\n", o.rest.size(), pins, o.face > 0 ? " FACE CLOTH" : "", o.stretch, worst, o.deep, ms(t0), o.face, o.Length());
	f = fopen(a[2], "wb"); Put(f, o.mesh.half); Put(f, o.mesh.t); Put(f, o.weld);
	std::vector<int> mark; for (std::size_t i = 0; i < o.rest.size(); ++i) mark.push_back(o.mouth[i] ? 4 : o.outer[i] + 2 * o.pinned[i]); Put(f, mark);
	for (float t = 0;; t += 1 / fps) {
		std::vector<V3> x; for (std::size_t i = 0; i < o.rest.size(); ++i) x.push_back(o.Node(int(i), t));
		Put(f, x); if (t >= o.Length()) break;
	}
	fclose(f);
}
