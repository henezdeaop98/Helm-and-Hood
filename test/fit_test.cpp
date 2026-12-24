// fit_test <in.bin>: where a helmet comes to hang over the whole range of the settings, and how long that takes to work out.
#define _CRT_SECURE_NO_WARNINGS
#include <chrono>
#include <cstdio>
#include HELM
using namespace fx;
int main(int, char** argv)
{
	FILE* f = std::fopen(argv[1], "rb"); std::vector<V3> pts[2];
	for (auto& p : pts) { unsigned c; std::fread(&c, 4, 1, f), p.resize(c), std::fread(p.data(), 12, c, f); } std::fclose(f);
	const Shell shell(pts[0]); double worst = 0;
	for (float a : { -175.f, -148.f, -60.f, 60.f, 90.f, 120.f, 148.f, 175.f }) for (float z : { -10.f, -4.f, 3.f, 9.f, 15.f }) for (float p : { 0.f, 6.f, 14.f }) {
		const auto t = std::chrono::steady_clock::now(); const Hung h = shell.Hang(pts[1], a, z, p);
		worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
		const V3 m = (h.at * Xf{ shell.middle, {} }).t;
		std::printf("%4.0f %3.0f %2.0f: %.4f %.4f %.4f lean %.0f stands %.4f\n", a, z, p, m.x, m.y, m.z, h.lean, h.stands);
	}
	std::fprintf(stderr, "%zu + %zu points, slowest %.1f ms\n", pts[0].size(), pts[1].size(), worst);
}
