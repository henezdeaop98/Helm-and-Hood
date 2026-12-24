// lower_test <skeleton.txt> <hin.bin> <out.bin> <fps>: a man lets his hood down; env BACK=1 up again, RUN=phase running
#define _CRT_SECURE_NO_WARNINGS
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include "Unmask.h"
using namespace fx;
static void Run(const Skeleton& s, std::vector<Xf>& l, float t)
{
	const float w = 2 * kPi * 1.45f * t, a = std::sin(w), b = std::sin(2 * w); Body y(s, l);
	const auto turn = [&](int i, const Q& q) { const int p = s.parent[i]; const Q m = q * y.Model(i).r; l[i].r = Norm(p >= 0 ? Inv(y.Model(p).r) * m : m); };
	const V3 X{ 1, 0, 0 }, Y{ 0, 1, 0 }, Z{ 0, 0, 1 };
	l[s.com].t.z += -3 + 2.5f * b; turn(s.com, AxisAngle(Z, Rad(10) * a) * AxisAngle(X, Rad(-8))); turn(s.pelvis, AxisAngle(Y, Rad(5) * a));
	for (int i : s.spine) turn(i, AxisAngle(Z, Rad(-9) * a) * AxisAngle(X, Rad(-3 + 1.5f * b)));
	for (const auto* m : { &s.right, &s.left }) { const float g = m == &s.right ? 1.0f : -1.0f; turn(m->upper, AxisAngle(X, Rad(-15 - 45 * a * g))); turn(m->fore, AxisAngle(X, Rad(75))); }
}
template <class T> std::vector<T> Get(FILE* f) { unsigned n = 0; std::fread(&n, 4, 1, f); std::vector<T> v(n); std::fread(v.data(), sizeof(T), n, f); return v; }
int main(int , char** argv)
{
	Skeleton s; std::vector<std::string> names; std::ifstream in(argv[1]); std::string line; std::getline(in, line); const int n = std::stoi(line);
	for (int i = 0; i < n; ++i) {
		std::getline(in, line); const auto a = line.find('|'), b = line.rfind('|'); s.parent.push_back(std::stoi(line.substr(0, a))), names.push_back(line.substr(a + 1, b - a - 1));
		std::istringstream f(line.substr(b + 1)); float x[12]; for (float& k : x) f >> k; s.rest.push_back({ { x[0], x[1], x[2] }, Norm({ x[4], x[5], x[6], x[7] }) });
	}
	s.Find(n, [&](int i) { return names[i].c_str(); });
	FILE* f = std::fopen(argv[2], "rb"); const auto hp = Get<V3>(f); const auto ht = Get<hood::Tri>(f); const auto bp = Get<V3>(f); const auto bt = Get<hood::Tri>(f); const auto hd = Get<V3>(f); std::fclose(f);
	
	if (const char* e = std::getenv("TRY")) std::sscanf(e, "%f,%f,%f,%f,%f,%f,%f", &Lower::kBy.x, &Lower::kBy.y, &Lower::kBy.z, &Lower::kPole.x, &Lower::kPole.y, &Lower::kPole.z, &Lower::kSoon);
	const Folded cloth = Folded::Make(hp, ht, hd[0], bp, bt); if (cloth.at.empty()) return puts("no hood"), 1; const auto& fold = cloth;
	auto rl = s.rest; const Xf head = Body(s, rl).Model(s.head); const Lower m{ cloth, head, !std::getenv("ONE") };
	std::vector<V3> mp, wp; if (const char* e = std::getenv("MASK")) { f = std::fopen(e, "rb"); mp = Get<V3>(f), wp = Get<V3>(f); std::fclose(f); }
	const bool masked = !mp.empty(); const Shell shell(mp); const Hung hung = masked ? shell.Hang(wp, 148, 3, Unmask::Press(shell, 6)) : Hung{}; const Reveal rev{ { shell, hung }, m }; const float End = masked ? rev.End() : m.End(), lead = masked ? Reveal::kLead : 0;
	if (masked) std::printf("mask stands off %.1f lean %.0f\n", hung.stands, hung.lean);
	std::printf("holds %.0f %.0f %.0f / %.0f %.0f %.0f, length %.2f\n", fold.rest[cloth.hold[0]].x, fold.rest[cloth.hold[0]].y, fold.rest[cloth.hold[0]].z, fold.rest[cloth.hold[1]].x, fold.rest[cloth.hold[1]].y, fold.rest[cloth.hold[1]].z, End);
	f = std::fopen(argv[3], "wb"); const auto wr = [&](const auto& x) { std::fwrite(&x, sizeof(x), 1, f); };
	const auto put = [&](const auto& v) { wr(static_cast<unsigned>(v.size())); std::fwrite(v.data(), sizeof(v[0]), v.size(), f); }; put(fold.mesh.half), put(fold.mesh.t), put(fold.weld), put(std::vector<int>(cloth.mouth.begin(), cloth.mouth.end())); wr(int(masked));
	std::vector<std::vector<Xf>> clip; if (const char* e = std::getenv("CLIP")) if (FILE* g = std::fopen(e, "rb")) { int h[2]; (void)std::fread(h, 4, 2, g); for (int i = 0; i < h[0]; ++i) { std::vector<Xf> x(h[1]); for (auto& b : x) { float v[7]; (void)std::fread(v, 4, 7, g); b = { { v[0], v[1], v[2] }, Norm({ v[3], v[4], v[5], v[6] }) }; } clip.push_back(x); } std::fclose(g); }
	const float fps = float(std::atof(argv[4])), dt = 1 / 60.0f; const bool back = std::getenv("BACK"), run = std::getenv("RUN"); const float phase = run ? float(std::atof(std::getenv("RUN"))) : 0;
	float next = 0, real = 0, jump = 0, miss = 0, wrist = 0, sock = 0; std::string who; std::vector<Xf> was; Habit habit; int count = 0;
	for (float c = back ? End : 0; back ? c > 0 : c < End; c += back ? -dt * 1.1f : dt, real += dt) {
		auto l = s.rest; if (run) Run(s, l, real + phase); if (!clip.empty()) l = clip[size_t((real + phase) * 60) % clip.size()]; Body b(s, l, &habit); Pose p = masked ? rev.Stance(c) : m.Stance(c); p.aim = [&](const Body& y, Pose& q) { if (masked) rev.Hands(c, rev.mask.Helmet(c, y.Seen(), hung.at), y.Seen(), q); else m.Hands(c, y.Seen(), q); }; b.Apply(p);
		std::vector<Xf> w(n); for (int i = 0; i < n; ++i) w[i] = b.Model(i);
		for (int a = m.both ? 0 : 1; a < 2; ++a) if (p.weight * (a ? p.rightArm : p.leftArm) > .97f) miss = std::max(miss, b.info[a].miss), wrist = std::max(wrist, b.info[a].wrist), sock = std::max(sock, std::abs(b.info[a].socket));
		if (!was.empty()) for (const auto* a : { &s.left, &s.right }) for (int i : { a->upper, a->fore, a->hand }) { const Q q = Inv(was[i].r) * w[i].r; const float e = 2 * std::acos(std::min(1.0f, std::abs(q.w))) * 180 / kPi; if (e > jump) jump = e, who = names[i] + " at " + std::to_string(c).substr(0, 4); }
		was = w;
		if (real >= next) { next += 1 / fps; wr(1), wr(c), std::fwrite(w.data(), sizeof(Xf), n, f); const float hc = Lower::Hood(c - lead); std::vector<V3> x(fold.rest.size()); for (std::size_t i = 0; i < x.size(); ++i) x[i] = cloth.Node(int(i), hc); std::fwrite(x.data(), 12, x.size(), f); wr(Lower::Loose(hc - cloth.face)), wr(Lower::Mouth(hc)), wr(rev.mask.Helmet(c, b.Seen(), hung.at)); ++count; }
	}
	wr(0); std::fclose(f); std::printf("%d frames; fastest %.1f deg/frame (%s), hands off by %.1f, wrist %.0f, socket %.0f %s\n", count, jump, who.c_str(), miss, wrist, sock, jump < 17 && miss < 2 ? "ok" : "BAD");
}
