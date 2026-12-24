// arm_test <in.bin> <clip...>: the move over real animations; env SKELETON=<skeleton.txt>, LOOK=1 he looks about, ONLY="<case>" prints that case frame by frame.
#define _CRT_SECURE_NO_WARNINGS
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include "Helm.h"
using namespace fx;
struct Clip { std::string name; std::vector<std::vector<Xf>> f; };
struct Bad { float x = 0; std::string at; void Up(float v, const std::string& w) { if (v > x) x = v, at = w; } };
static float Ang(const Q& a, const Q& b) { const Q q = Inv(a) * b; return 2 * std::acos(std::min(1.0f, std::abs(q.w))) * 180 / kPi; }
template <class P> void Dt(P& p, float dt) { if constexpr (requires { p.dt; }) p.dt = dt; }
static float Fold(const Body& b, const Skeleton::Arm& A) { const V3 S = b.Model(A.upper).t, E = b.Model(A.fore).t, W = b.Model(A.hand).t; return 180 - std::acos(std::clamp(Dot(Unit(S - E), Unit(W - E)), -1.0f, 1.0f)) * 57.3f; }
int main(int argc, char** argv)
{
	Skeleton s; std::vector<std::string> names; std::ifstream in(std::getenv("SKELETON") ? std::getenv("SKELETON") : "skeleton.txt"); std::string line; std::getline(in, line); const int n = std::stoi(line);
	for (int i = 0; i < n; ++i) { std::getline(in, line); const auto a = line.find('|'), b = line.rfind('|'); s.parent.push_back(std::stoi(line.substr(0, a))), names.push_back(line.substr(a + 1, b - a - 1)); std::istringstream f(line.substr(b + 1)); float x[12]; for (float& k : x) f >> k; s.rest.push_back({ { x[0], x[1], x[2] }, Norm({ x[4], x[5], x[6], x[7] }) }); }
	s.Find(n, [&](int i) { return names[i].c_str(); });
	FILE* f = std::fopen(argv[1], "rb"); std::vector<V3> pts[2]; for (auto& p : pts) { unsigned c; (void)std::fread(&c, 4, 1, f), p.resize(c), (void)std::fread(p.data(), 12, c, f); } std::fclose(f);
	Shell shell(pts[0]); const Hung hr = shell.Hang(pts[1], 148, 3, 6), hl = shell.Hang(pts[1], -148, 3, 6);
#ifndef OLD
	if (const char* e = std::getenv("TUNE")) { float x[13]; if (std::sscanf(e, "%f,%f,%f,%f,%f,%f,%f,%f,%f,%f,%f,%f", x, x + 1, x + 2, x + 3, x + 4, x + 5, x + 6, x + 7, x + 8, x + 9, x + 10, x + 11) == 12) for (int k = 0; k < 3; ++k) Doff::kBack[k] = Rad(x[k]), Doff::kElbow = { x[3], x[4], x[5] }, Doff::kBelt = { x[6], x[7], x[8] }, Doff::kNod = Rad(x[9]), Doff::kBow = Rad(x[10]), Doff::kLift = x[11]; }
#endif
	std::vector<Clip> clips;
	for (int k = 2; k < argc; ++k) {
		Clip c; c.name = argv[k]; c.name = c.name.substr(c.name.find_last_of("/\\") + 1);
		FILE* g = std::fopen(argv[k], "rb"); if (!g) continue; int h[2]; (void)std::fread(h, 4, 2, g); std::vector<float> d(size_t(h[0]) * h[1] * 7); (void)std::fread(d.data(), 4, d.size(), g); std::fclose(g);
		for (int i = 0; i < h[0]; ++i) { std::vector<Xf> l(n); for (int b = 0; b < n; ++b) { const float* x = &d[(size_t(i) * n + b) * 7]; l[b] = { { x[0], x[1], x[2] }, Norm({ x[3], x[4], x[5], x[6] }) }; } c.f.push_back(l); }
		clips.push_back(c);
	}
	const char* only = std::getenv("ONLY"); const bool verbose = only != nullptr;
	const bool look = std::getenv("LOOK") != nullptr; double sum = 0; int count = 0;
	Bad all[9]; int runs = 0, flips = 0, loose = 0, off_ = 0;
	const char* what[]{ "arm speed deg/s", "palm off the helmet", "palm slides u/s", "hand turns on it deg/s", "forearm's whole way", "wrist bent", "helmet above eyes", "elbow folded, deg open", "wrist into the chest" };
	for (const auto& c : clips) for (const float side : { 148.0f, -148.0f }) for (int back = 0; back < 2; ++back) for (const float fps : { 30.0f, 60.0f, 144.0f }) for (int ph = 0; ph < 4; ++ph) {
		if (std::getenv("SCORE") && (fps != 60 || back || ph % 2)) continue;
		const std::string id = c.name + (side > 0 ? " right" : " left") + (back ? " on" : " off") + " " + std::to_string(int(fps)) + " " + std::to_string(ph);
		if (only && id != only) continue;
		const Doff d{ shell, side > 0 ? hr : hl, side > 0 };
		Habit habit; float clock = back ? Doff::kEnd : 0; const float dt = 1 / fps; float real = ph * float(c.f.size()) / 240.0f + 0.01f, way[2]{};
		std::vector<Xf> was, bwas; Xf held[2]; bool on[2]{}, fl = false, lo = false, of = false;
		for (; back ? clock > 0 : clock < Doff::kEnd; clock += back ? -dt * 1.15f : dt, real += dt) {
			const float x = real * 60; const size_t i0 = size_t(x) % c.f.size(), i1 = (i0 + 1) % c.f.size(); const float u = i1 ? x - std::floor(x) : 0;
			auto l = c.f[i0]; for (int i = 0; i < n; ++i) l[i] = { Lerp(l[i].t, c.f[i1][i].t, u), Slerp(l[i].r, c.f[i1][i].r, u) };
			if (look) {  // he looks about, up to 70 degrees to the sides and 35 up and down, over a second or two, and once in a flash
				Body y(s, l); const float a = Rad(70) * std::sin(real * 2.3f + ph), e = Rad(35) * std::sin(real * 3.1f + 2 * ph);
				const Q r = AxisAngle({ 0, 0, 1 }, clock > 1.0f && ph == 3 ? -a : a) * AxisAngle({ 1, 0, 0 }, e) * y.Model(s.head).r; l[s.head].r = Norm(Inv(y.Model(s.parent[s.head]).r) * r);
			}
			const auto seen = [&](const Body& y) { const Q ch = Inv(y.Chest().r); std::vector<Xf> m(n); for (int i = 0; i < n; ++i) m[i] = y.Model(i), m[i].r = ch * m[i].r; return m; };
			const auto base = seen(Body(s, l));
			Body b(s, l, &habit); Pose p = d.Stance(clock); Dt(p, dt * 1.15f);
			p.aim = [&](const Body& y, Pose& q) { const auto k = y.Seen(); d.Hands(clock, d.Helmet(clock, k, d.hung.at), k, q); };
			b.Apply(p); const Xf h = d.Helmet(clock, b.Seen(), d.hung.at); const auto m = seen(b);
			char w[160]; std::snprintf(w, 160, "%s at %.2f", id.c_str(), clock);
			const float arms[2]{ p.weight * p.leftArm, p.weight * p.rightArm }; float sp[2]{}, bs = 0;
			Pose q = d.Stance(clock); d.Hands(clock, h, b.Seen(), q);
			for (int a = 0; a < 2; ++a) {
				const auto& A = a ? s.right : s.left;
				if (!was.empty()) for (int i : { A.upper, A.fore, A.hand }) { const float v = Ang(was[i].r, m[i].r); sp[a] = std::max(sp[a], v / dt), bs = std::max(bs, Ang(bwas[i].r, base[i].r) / dt); if (i == A.fore) way[a] += v; }
				all[0].Up(sp[a] - bs, w); if (sp[a] - bs > 990) fl = true;
				const Xf hand = b.Model(A.hand); const Xf in_ = Inv(h) * Xf{ (hand * Xf{ { a ? kGrip.x : -kGrip.x, kGrip.y, kGrip.z }, {} }).t, hand.r };
				const bool full = arms[a] > .97f && clock > Doff::kReach && clock < Doff::kHooked; const float miss = Len((h * in_).t - (a ? q.right : q.left));
				if (clock > 0.2f && arms[a] > .5f) { const V3 S = b.Model(A.upper).t, E = b.Model(A.fore).t, W = b.Model(A.hand).t; const float fold = std::acos(std::clamp(Dot(Unit(S - E), Unit(W - E)), -1.0f, 1.0f)) * 57.3f; all[7].Up(180 - fold, w); const V3 c_ = Rot(Inv(b.Chest().r), W - b.Chest().t); all[8].Up(20 + std::min({ 13 - std::abs(c_.x), 9 - std::abs(c_.y), 112 - c_.z }), w); }
				if (full) { all[1].Up(miss, w), all[5].Up(b.info[a].wrist, w); if (miss > 1.5f) of = true; }
				if (arms[a] > .5f && clock < Doff::kHooked) { const auto sq = [](float x) { x = std::max(0.0f, x); return x * x; }; ++count; sum += sq(miss / 1.0f) * (full ? 1 : 0) + sq((b.info[a].wrist - 40) / 15) + sq((std::abs(b.info[a].turn) - 60) / 15) + sq((sp[a] - bs) / 300) + sq((b.Model(A.fore).t.z - b.Model(A.upper).t.z - 4) / 5) + sq((std::abs(b.info[a].socket) - 60) / 20) + sq((Fold(b, A) - 138) / 4); }
				if (full && on[a]) { const float r = Ang(held[a].r, in_.r) / dt; all[2].Up(Len(in_.t - held[a].t) / dt, w), all[3].Up(r, w); sum += (clock < Doff::kFront ? 2 : 0.5f) * (r / 60) * (r / 60); if (r > 400) lo = true; }
				held[a] = in_, on[a] = full;
				if (verbose && a) std::printf("%.2f w %.2f arms %.2f %.2f speed %.0f %.0f base %.0f miss %.1f %.1f turn %.0f %.0f wrist %.0f %.0f socket %.0f %.0f\n", clock, p.weight, p.leftArm, p.rightArm, sp[0], sp[1], bs, b.info[0].miss, b.info[1].miss, b.info[0].turn, b.info[1].turn, b.info[0].wrist, b.info[1].wrist, b.info[0].socket, b.info[1].socket);
			}
			if (clock < 1.4f) all[6].Up(h.t.z - 120, w);
			was = m, bwas = base;
		}
		++runs, flips += fl, loose += lo, off_ += of; for (float r : way) all[4].Up(r, id);
	}
	if (std::getenv("SCORE")) return std::printf("%.3f %.1f %.1f %.0f %.0f %.0f %.0f\n", sum / count, all[1].x, all[5].x, all[0].x, all[3].x, all[4].x, all[7].x), 0;
	std::printf("%d runs: arm too fast in %d, palm off in %d, hand spins on the helmet in %d\n", runs, flips, off_, loose);
	for (int k = 0; k < 9; ++k) std::printf("  %-24s %6.1f  %s\n", what[k], all[k].x, all[k].at.c_str());
}
