// helm_test <skeleton.txt> <in.bin> <out.bin> <fps> [about high nose lean]   in.bin: helmet points (head bone), body points (pelvis at rest)
#define _CRT_SECURE_NO_WARNINGS
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include "../src/Helm.h"
using namespace fx;
// Something like the game's run: hips and chest turn against each other, he leans and bobs, the arms swing bent.
static void Run(const Skeleton& s, std::vector<Xf>& l, float t)
{
	const float w = 2 * kPi * 1.45f * t, a = std::sin(w), b = std::sin(2 * w); Body y(s, l);
	const auto turn = [&](int i, const Q& q) { const int p = s.parent[i]; const Q m = q * y.Model(i).r; l[i].r = Norm(p >= 0 ? Inv(y.Model(p).r) * m : m); };
	const V3 X{ 1, 0, 0 }, Y{ 0, 1, 0 }, Z{ 0, 0, 1 };
	l[s.com].t.z += -3 + 2.5f * b; turn(s.com, AxisAngle(Z, Rad(10) * a) * AxisAngle(X, Rad(-8))); turn(s.pelvis, AxisAngle(Y, Rad(5) * a));
	for (int i : s.spine) turn(i, AxisAngle(Z, Rad(-9) * a) * AxisAngle(X, Rad(-3 + 1.5f * b)));
	for (const auto* m : { &s.right, &s.left }) { const float g = m == &s.right ? 1.0f : -1.0f; turn(m->upper, AxisAngle(X, Rad(-15 - 45 * a * g))); turn(m->fore, AxisAngle(X, Rad(75))); }
}
int main(int argc, char** argv)
{
	Skeleton s; std::vector<std::string> names;
	std::ifstream in(argv[1]); std::string line; std::getline(in, line); const int n = std::stoi(line);
	for (int i = 0; i < n; ++i) {
		std::getline(in, line); const auto a = line.find('|'), b = line.rfind('|');
		s.parent.push_back(std::stoi(line.substr(0, a))), names.push_back(line.substr(a + 1, b - a - 1));
		std::istringstream f(line.substr(b + 1)); float x[12]; for (float& k : x) f >> k;
		s.rest.push_back({ { x[0], x[1], x[2] }, Norm({ x[4], x[5], x[6], x[7] }) });
	}
	s.Find(n, [&](int i) { return names[i].c_str(); });
	if (!s.ok) return puts("skeleton incomplete"), 1;
	FILE* f = std::fopen(argv[2], "rb"); std::vector<V3> pts[2];
	for (auto& p : pts) { unsigned c; std::fread(&c, 4, 1, f), p.resize(c), std::fread(p.data(), 12, c, f); } std::fclose(f);
	if (const char* e = std::getenv("TRY")) { float a = 0; std::sscanf(e, "%f,%f,%f,%f,%f", &a, &Doff::kElbow.x, &Doff::kElbow.y, &Doff::kElbow.z, &Doff::kPalm); Doff::kAhead = a; }
	if (const char* e = std::getenv("HIP")) std::sscanf(e, "%f,%f,%f", &Doff::kHipElbow.x, &Doff::kHipElbow.y, &Doff::kHipElbow.z);
	Shell shell(pts[0]); if (const char* e = std::getenv("GRIP")) (void)std::sscanf(e, "%f,%f", &shell.gripY, &shell.gripZ);
	const auto arg = [&](int i, float d) { return argc > i ? static_cast<float>(std::atof(argv[i])) : d; };
	const float fps = arg(4, 6), about = arg(5, 148), high = arg(6, 3), press = arg(7, 6);
	for (float a = 80; a <= 160; a += 10) { const Hung h = shell.Hang(pts[1], a, high, press); std::printf("at %3.0f: middle stands off %.1f lean %.0f\n", a, h.stands, h.lean); }
	Doff d{ shell, shell.Hang(pts[1], about, high, press), about > 0 };
	{ const V3 m = (d.hung.at * Xf{ shell.middle, {} }).t; std::printf("hangs at %.0f %.0f %.0f from the pelvis, stands off %.1f; grips %.1f %.1f at %.0f %.0f\n", m.x, m.y, m.z, d.hung.stands, shell.right, shell.left, shell.gripY, shell.gripZ); }
	f = std::fopen(argv[3], "wb"); const auto wr = [&](const auto& x) { std::fwrite(&x, sizeof(x), 1, f); };
	wr(n); for (auto& q : names) wr(static_cast<int>(q.size())), std::fwrite(q.data(), 1, q.size(), f);
	const char* stage[]{ "reach", "lift", "front", "round", "hook", "leave" }; const float ends[]{ Doff::kReach, Doff::kUp, Doff::kFront, Doff::kSide, Doff::kHooked, Doff::kEnd };
	const bool run = std::getenv("RUN") != nullptr; const float phase = run ? static_cast<float>(std::atof(std::getenv("RUN"))) : 0;
	std::vector<Xf> was; float next = 0, clock = 0; int bad = 0; const float dt = 1 / 60.0f; V3 helm, vel;
	const bool back = std::getenv("BACK") != nullptr; if (back) clock = Doff::kEnd; Habit habit; float real = 0;
	for (int gg = 0; gg < 6; ++gg) { const int g = back ? 5 - gg : gg;
		float miss[2]{}, wrist[2]{}, turn[2]{}, sock[2]{}, jump = 0, skull = 99, trunk = 99, acc = 0; std::string who;
		for (; back ? clock > (g ? ends[g - 1] : 0) : clock < ends[g]; clock += back ? -dt * 1.15f : dt, real += dt) {
			// The game's own arms: relaxed at his sides, breathing legs left out.
			auto l = s.rest; Body b(s, l, std::getenv("NOHABIT") ? nullptr : &habit); if (run) Run(s, l, real + phase); const auto game = l; Pose p = d.Stance(clock);
			(void)game;
			const auto frames = [&](const Body& y) { return y.Seen(); };
			p.aim = [&](const Body& y, Pose& q) { d.Hands(clock, d.Helmet(clock, frames(y), d.hung.at), frames(y), q); };
			b.Apply(p);
			const Xf h = d.Helmet(clock, frames(b), d.hung.at);
			std::vector<Xf> m(n); for (int i = 0; i < n; ++i) m[i] = b.Model(i);
			const float arms[2]{ p.weight * p.leftArm, p.weight * p.rightArm };
			for (int a = 0; a < 2; ++a) if (arms[a] > .97f) miss[a] = std::max(miss[a], b.info[a].miss), wrist[a] = std::max(wrist[a], b.info[a].wrist), turn[a] = std::max(turn[a], std::abs(b.info[a].turn)), sock[a] = std::max(sock[a], std::abs(b.info[a].socket));
			if (!was.empty()) for (const auto* a : { &s.left, &s.right }) for (int i : { a->upper, a->fore, a->hand }) { const Q q = Inv(was[i].r) * m[i].r; const float e = 2 * std::acos(std::min(1.0f, std::abs(q.w))) * 180 / kPi; if (e > jump) jump = e, who = names[i] + " at " + std::to_string(clock).substr(0, 4); }
			was = m;
			if (real > dt * 2) { const V3 v = (h.t - helm) * (1 / dt); if (real > dt * 3) acc = std::max(acc, Len(v - vel) / dt); vel = v; } helm = h.t;
			if (clock > Doff::kUp) for (const V3& q : shell.v) { const V3 w = (h * Xf{ q, {} }).t, k = (Inv(m[s.head]) * Xf{ w, {} }).t - V3{ 0, 2.8f, 2 }; skull = std::min(skull, (Len({ k.x / 6.3f, k.y / 8.8f, k.z / 10.5f }) - 1) * 6); const V3 c = (Inv(b.Chest()) * Xf{ w, {} }).t; if (c.z > 78 && c.z < 108) trunk = std::min(trunk, (std::hypot(c.x / 15, (c.y + 2) / 10) - 1) * 10); }
			if (real >= next) { next += 1 / fps; wr(1), wr(clock), std::fwrite(m.data(), sizeof(Xf), n, f), wr(h); }
		}
		const bool ok = std::max(miss[0], miss[1]) < 2 && std::max(wrist[0], wrist[1]) < 60 && jump < 16 && skull > 0 && trunk > 0; bad += !ok;
		std::printf("%-6s L/R off %.1f %.1f wrist %.0f %.0f forearm %.0f %.0f socket %.0f %.0f; fastest %.1f deg/frame (%s); helmet to skull %.1f trunk %.1f, hardest push %.0f %s\n", stage[g], miss[0], miss[1], wrist[0], wrist[1], turn[0], turn[1], sock[0], sock[1], jump, who.c_str(), skull, trunk, acc, ok ? "ok" : "BAD");
	}
	wr(0); std::fclose(f); return bad;
}
