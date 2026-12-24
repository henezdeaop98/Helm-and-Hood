// sway_test <skeleton.txt> <hin.bin> <out.bin> <fps>: hood down; he stands, runs, turns, stops, jumps. Writes frames as lower_test does.
#define _CRT_SECURE_NO_WARNINGS
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include "../src/Lower.h"
#include "../src/Sway.h"
using namespace fx;
template <class T> std::vector<T> Get(FILE* f) { unsigned n = 0; std::fread(&n, 4, 1, f); std::vector<T> v(n); std::fread(v.data(), sizeof(T), n, f); return v; }
int main(int argc, char** argv)
{
	if (argc < 5) return 2;
	Skeleton s; std::vector<std::string> names; std::ifstream in(argv[1]); std::string line; std::getline(in, line); const int n = std::stoi(line);
	for (int i = 0; i < n; ++i) {
		std::getline(in, line); const auto a = line.find('|'), b = line.rfind('|'); s.parent.push_back(std::stoi(line.substr(0, a))), names.push_back(line.substr(a + 1, b - a - 1));
		std::istringstream f(line.substr(b + 1)); float x[12]; for (float& k : x) f >> k; s.rest.push_back({ { x[0], x[1], x[2] }, Norm({ x[4], x[5], x[6], x[7] }) });
	}
	s.Find(n, [&](int i) { return names[i].c_str(); });
	FILE* f = std::fopen(argv[2], "rb"); const auto hp = Get<V3>(f); const auto ht = Get<hood::Tri>(f); const auto bp = Get<V3>(f); const auto bt = Get<hood::Tri>(f); const auto hd = Get<V3>(f); std::fclose(f);
	
	const Folded cloth = Folded::Make(hp, ht, hd[0], bp, bt); if (cloth.at.empty()) return 1; const auto& fold = cloth; const auto& body = cloth.body; Sway sway; if (const char* e = std::getenv("SWAY")) std::sscanf(e, "%f,%f,%f,%f,%f,%f", &sway.tune.stiff, &sway.tune.loose, &sway.tune.damp, &sway.tune.join, &sway.tune.gain, &sway.tune.air);
	const auto free = cloth.free; const auto& at = cloth.at.back(); auto t0 = std::chrono::steady_clock::now(); sway.Build(at, free, body); std::printf("built in %.1f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
	f = std::fopen(argv[3], "wb"); const auto wr = [&](const auto& x) { std::fwrite(&x, sizeof(x), 1, f); }; const auto put = [&](const auto& v) { wr(unsigned(v.size())); std::fwrite(v.data(), sizeof(v[0]), v.size(), f); }; put(fold.mesh.half), put(fold.mesh.t), put(fold.weld);
	const float fps = float(std::atof(argv[4])); float next = 0; const float hz = std::getenv("HZ") ? float(std::atof(std::getenv("HZ"))) : 60; std::vector<V3> was, v; V3 pos; float yaw = 0, speed = 0, stride = 0; std::srand(1);
	struct Stat { const char* n; float to, most = 0, mean = 0, jerk = 0, deep = 0, tear = 1; int c = 0; } st[]{ { "stand", 1 }, { "run", 3.5f }, { "turn", 4.5f }, { "stop", 6 }, { "jump", 7 }, { "stand", 8.5f } }; int g = 0; double cost = 0; int steps = 0;
	for (float t = 0; t < 8.5f;) {
		const float dt = (1 / hz) * (std::getenv("JITTER") ? 0.6f + 0.8f * float(std::rand()) / RAND_MAX : 1.0f); t += dt; if (g < 5 && t > st[g].to) ++g;
		const float want = t > 1 && t < 4.5f ? 370.0f : 0.0f; speed += std::clamp(want - speed, -1800 * dt, 1200 * dt); if (t > 3.5f && t < 4.5f) yaw += 3.0f * dt; stride += dt * 1.45f; const float k = speed / 370;
		auto l = s.rest; const float w = 2 * kPi * stride, a = std::sin(w), b = std::sin(2 * w); Body y(s, l);
		const auto turn = [&](int i, const Q& q) { const int p = s.parent[i]; const Q m = q * y.Model(i).r; l[i].r = Norm(p >= 0 ? Inv(y.Model(p).r) * m : m); }; const V3 X{ 1, 0, 0 }, Y{ 0, 1, 0 }, Z{ 0, 0, 1 };
		l[s.com].t.z += k * (-3 + 2.5f * b); turn(s.com, AxisAngle(Z, Rad(10) * a * k) * AxisAngle(X, Rad(-8) * k)); turn(s.pelvis, AxisAngle(Y, Rad(5) * a * k)); for (int i : s.spine) turn(i, AxisAngle(Z, Rad(-9) * a * k) * AxisAngle(X, Rad(-3 + 1.5f * b) * k));
		for (const auto* m : { &s.right, &s.left }) { const float q = m == &s.right ? 1.0f : -1.0f; turn(m->upper, AxisAngle(X, Rad(-15 - 45 * a * q) * k)); turn(m->fore, AxisAngle(X, Rad(75) * k)); }
		const Q face = AxisAngle(Z, -yaw); pos = pos + Rot(face, V3{ 0, speed * dt, 0 }); const float j = t - 6; pos.z = j > 0 && j < 0.7f ? 250 * j - 357 * j * j : 0;
		auto c0 = std::chrono::steady_clock::now(); const Xf chest = y.Chest(); sway.Step(Xf{ pos, face } * chest, dt); std::vector<V3> x(at.size()); for (std::size_t i = 0; i < x.size(); ++i) x[i] = at[i] + sway.Off(int(i)); cost += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - c0).count(), ++steps;
		auto& S = st[g]; float mean = 0; for (std::size_t i = 0; i < x.size(); ++i) { const float d = Len(x[i] - at[i]); mean += d, S.most = std::max(S.most, d); if (!fold.pinned[i]) S.deep = std::max(S.deep, std::min(0.3f, body.Dist(at[i])) - body.Dist(x[i])); if (!was.empty()) { const V3 vv = (x[i] - was[i]) * (1 / dt); if (!v.empty()) S.jerk = std::max(S.jerk, Len(vv - v[i])); if (v.empty()) v.resize(x.size()); v[i] = vv; } } S.mean += mean / x.size(), ++S.c; was = x;
		for (const auto& q : fold.mesh.t) for (int e = 0; e < 3; ++e) { const int p0 = fold.weld[q[e]], p1 = fold.weld[q[(e + 1) % 3]]; const float L = Len(at[p0] - at[p1]); if (L > 0.5f) S.tear = std::max(S.tear, Len(x[p0] - x[p1]) / L); }
		if (t >= next) { next += 1 / fps; std::vector<Xf> w2(n); for (int i = 0; i < n; ++i) w2[i] = y.Model(i); wr(1), wr(t), std::fwrite(w2.data(), sizeof(Xf), n, f), std::fwrite(x.data(), 12, x.size(), f), wr(1.0f); }
	}
	wr(0); std::fclose(f); for (auto& S : st) std::printf("%-6s most %.2f mean %.2f, speed change per frame %.0f, into him %.2f, stretch %.2f\n", S.n, S.most, S.mean / std::max(1, S.c), S.jerk, S.deep, S.tear); std::printf("%.3f ms a frame\n", cost / steps);
}
