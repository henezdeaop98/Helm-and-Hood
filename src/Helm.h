#pragma once
// Taking a helmet off, carrying it round to the hip and hanging it there; no game types, so tests can film it.
// The helmet leads and the hands follow it. A helmet's own space is that of the head bone when worn: +X right, +Y face, +Z crown.
#include "Body.h"

#include <map>

namespace fx
{
	inline Xf Mix(const Xf& a, const Xf& b, float t) { return { Lerp(a.t, b.t, t), Slerp(a.r, b.r, t) }; }

	// Where it hangs, in the space of the pelvis.
	struct Hung
	{
		Xf    at;
		V3    out{ 1, 0, 0 };  // away from the body
		V3    hook;            // the point it swings from
		float lean = 0;
		float stands = 0;      // how far its middle is from the body's surface
		bool  ok = false;
	};

	struct Shell
	{
		std::vector<V3> v;
		V3              lo, hi, middle;
		float           right = 10, left = 10;  // how wide it is where the hands go
		float           gripY = 0.5f, gripZ = -1;
		static constexpr int   kRound = 24;
		static constexpr float kBrow = 4;
		std::array<float, kRound> round{};

		// Where a palm lies when it holds the helmet a_about radians from the face towards its right cheek.
		V3 Grip(float a_about, float a_off) const
		{
			const float q = a_about / (2 * kPi) * kRound, side = std::clamp(std::abs(std::sin(a_about)), 0.0f, 1.0f), cheek = Smooth((side - 0.55f) / 0.45f);
			const int   i = static_cast<int>(std::floor(q));
			const auto  at = [&](int k) { return round[((k % kRound) + kRound) % kRound]; };
			const V3    n{ std::sin(a_about), std::cos(a_about), 0 };
			const V3    brow = n * (at(i) + (at(i + 1) - at(i)) * (q - i) + a_off) + V3{ 0, 0, kBrow };
			const V3    ear{ (a_about < 0 ? -left - a_off : right + a_off), gripY, gripZ };
			return Lerp(brow, ear, cheek);
		}

		explicit Shell(std::vector<V3> a_points = {}) : v(std::move(a_points))
		{
			if (v.empty()) return;
			lo = hi = v[0];
			for (const V3& p : v) {
				lo = { std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z) }, hi = { std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z) };
			}
			middle = (lo + hi) * 0.5f;
			// The cheeks: near the middle, where nothing like a horn sticks out. In front of horns if need be, never behind them: arms don't go there.
			float best = 1e9f;
			for (float y = -2; y <= 7; y += 1) for (float z = -4; z <= 4; z += 1) {
				float r = 0, l = 0;
				for (const V3& p : v) {
					if (std::abs(p.y - y) > 2.5f || std::abs(p.z - z) > 2.5f) continue;
					r = std::max(r, p.x), l = std::max(l, -p.x);
				}
				if (r < 3 || l < 3) continue;
				if (const float cost = std::max({ 6.5f, r, l }) + 0.35f * std::hypot(y < 0.5f ? 1.5f * (y - 0.5f) : y - 0.5f, z + 1) + (y > 3 ? 1.5f : 0.0f); cost < best) best = cost, right = r, left = l, gripY = y, gripZ = z;
			}
			if (best > 1e8f) right = hi.x, left = -lo.x;
			{  // How far out its surface is all the way round, at the height of the brow, for a hand that slides along it.
				for (int k = 0; k < kRound; ++k) {
					const float a = 2 * kPi * k / kRound;
					const V3    n{ std::sin(a), std::cos(a), 0 }, u{ -n.y, n.x, 0 };
					float       d = 0;
					for (const V3& p : v) {
						if (std::abs(p.z - kBrow) < 2.5f && std::abs(Dot(p, u)) < 2.5f) d = std::max(d, Dot(p, n));
					}
					round[k] = std::clamp(d > 0 ? d : 8.0f, 6.5f, 14.0f);
				}
			}
			right = std::clamp(right, 6.5f, 16.0f), left = std::clamp(left, 6.5f, 16.0f);
		}

		// Laid against whatever he wears, the back of it to his side and the face outwards: tilted until it lies flattest, then pressed in.
		// a_about: degrees from straight ahead round to his right (negative: left).
		Hung Hang(const std::vector<V3>& a_body, float a_about, float a_high, float a_press) const
		{
			Hung  best;
			float cost = 1e9f;
			const Side side = Relief(a_body, a_about);
			for (float lean = -16; lean <= 16; lean += 4) {
				const Hung h = Lay(side, a_about, a_high, lean, a_press);
				if (const float c = h.stands + std::abs(lean) * 0.10f; c < cost) cost = c, best = h;
			}
			return best.ok ? best : Lay(side, a_about, a_high, 0, a_press);  // nothing there to lie against
		}
		// How far his side stands out, looked at from there, in cells.
		using Side = std::map<std::pair<int, int>, float>;
		static constexpr float kCell = 1.5f;
		static Side Relief(const std::vector<V3>& a_body, float a_about)
		{
			const V3 d{ std::sin(Rad(a_about)), std::cos(Rad(a_about)), 0 }, along{ -d.y, d.x, 0 };
			Side     body;
			for (const V3& p : a_body) {
				const float o = Dot(p, d);
				if (o < 0) continue;
				const int x = static_cast<int>(std::floor(Dot(p, along) / kCell)), z = static_cast<int>(std::floor(p.z / kCell));
				for (int i = -1; i <= 1; ++i) for (int j = -1; j <= 1; ++j) {
					auto [at, fresh] = body.try_emplace({ x + i, z + j }, o);
					if (!fresh) at->second = std::max(at->second, o);
				}
			}
			return body;
		}
		Hung Lay(const Side& body, float a_about, float a_high, float a_lean, float a_press) const
		{
			Hung        h;
			const float a = Rad(a_about);
			const V3    d{ std::sin(a), std::cos(a), 0 }, along{ -d.y, d.x, 0 };
			const Q     turn = AxisAngle(along, Rad(a_lean)) * AxisAngle({ 0, 0, 1 }, -a);
			h.lean = a_lean;
			const V3 m = Rot(turn, middle), base{ -m.x, -m.y, a_high - m.z };
			float    off = -1e9f, face = -1e9f;
			std::map<std::pair<int, int>, float> touch;
			for (const V3& p : v) {
				const V3 q = Rot(turn, p) + base;
				if (const auto at = body.find({ static_cast<int>(std::floor(Dot(q, along) / kCell)), static_cast<int>(std::floor(q.z / kCell)) }); at != body.end()) {
					auto [t, fresh] = touch.try_emplace(at->first, -1e9f);
					t->second = std::max(t->second, at->second - Dot(q, d));
				}
			}
			if (!touch.empty()) {
				std::vector<float> all;
				for (const auto& [cell, o] : touch) all.push_back(o);
				const auto k = all.begin() + static_cast<std::ptrdiff_t>(static_cast<float>(all.size() - 1) * 0.96f);
				std::nth_element(all.begin(), k, all.end()), off = *k;
			}
			for (const auto& [cell, o] : body) {
				if (std::abs(cell.first) <= 2 && std::abs(cell.second * kCell - a_high) < 4) face = std::max(face, o);
			}
			off = off < -1e8f ? 22 : std::min(off, 34.0f);
			h.at = { base + d * (off - a_press), turn }, h.out = d, h.ok = true, h.stands = off - face - a_press;
			float top = -1e9f;  // it hangs from its rim, on the belt's side
			for (const V3& p : v) top = std::max(top, (h.at * Xf{ p, {} }).t.z);
			h.hook = d * (off - 2) + V3{ 0, 0, top - 4 };
			return h;
		}
	};

	// It swings a little on its hook as he walks. Never into him.
	struct Swing
	{
		float  fore = 0, out = 0, foreV = 0, outV = 0;
		V3     was, speed, push;
		bool   first = true;
		void   Reset() { *this = {}; }
		void   Step(const V3& a_hook, const V3& a_along, const V3& a_out, float dt)  // all in the world
		{
			if (dt <= 0) return;
			const V3 v = (a_hook - was) * (1 / dt);
			if (first || Len(a_hook - was) > 150) {
				was = a_hook, speed = {}, push = {}, first = false;
				return;
			}
			const V3 a = (v - speed) * (1 / dt);
			was = a_hook, speed = v, push = Lerp(push, a, std::min(1.0f, dt * 12));
			constexpr float kOwn = 9.5f, kDamp = 4.2f, kArm = 90;  // 1.5 swings a second, soon at rest
			float left = std::min(dt, 0.1f);
			while (left > 0) {
				const float s = std::min(left, 1 / 120.0f);
				left -= s;
				foreV += (-kOwn * kOwn * fore - kDamp * foreV - std::clamp(Dot(push, a_along), -900.0f, 900.0f) / kArm) * s;
				outV += (-kOwn * kOwn * out - kDamp * outV - std::clamp(Dot(push, a_out), -900.0f, 900.0f) / kArm) * s;
				fore = std::clamp(fore + foreV * s, -Rad(13), Rad(13)), out += outV * s;
				if (out < 0) out = 0, outV = std::abs(outV) * 0.25f;  // it knocks against him
				if (out > Rad(11)) out = Rad(11), outV = 0;
			}
		}
		Xf On(const Hung& h) const
		{
			const V3 along{ -h.out.y, h.out.x, 0 };
			const Q  q = AxisAngle(h.out, fore) * AxisAngle(along, -out);
			return Xf{ h.hook, q } * Xf{ h.hook * -1.0f, {} } * h.at;
		}
	};

	// One removal. Putting it on is the same thing backwards.
	struct Doff
	{
		static constexpr float kReach = 0.75f, kUp = 1.25f, kOver = 1.51f, kFront = 1.90f, kRound = 2.38f, kSide = 2.80f, kHooked = 3.10f, kEnd = 3.70f;

		const Shell& shell;
		Hung         hung;
		bool         right = true, both = true;  // which side it goes to; whether the other hand is free to help

		struct Key { float t; Xf x; };
		static V3 Curve(const V3& a, const V3& b, const V3& va, const V3& vb, float T, float u)
		{
			const float u2 = u * u, u3 = u2 * u;
			return a * (2 * u3 - 3 * u2 + 1) + va * (T * (u3 - 2 * u2 + u)) + b * (3 * u2 - 2 * u3) + vb * (T * (u3 - u2));
		}

		Xf Helmet(float t, const Frames& f, const Xf& a_hung) const
		{
			if (t <= kReach) return f.head;
			if (t >= kHooked) return f.pelvis * a_hung;
			const float s = right ? 1.0f : -1.0f, big = std::clamp(shell.hi.z - shell.lo.z - 19, 0.0f, kHigh);  // no higher than he can reach
			const V3    out = hung.out;
			const float wide = 18 * Smooth((-out.y - 0.35f) / 0.5f);  // round the hip and what hangs there, on the way to his back
			const Key   k[]{
				{ kReach, f.head },
				{ kUp, f.head * Xf{ { 0, 4, kLift + big }, AxisAngle({ 1, 0, 0 }, Rad(9)) } },
				{ kOver, f.head * Xf{ { 1.5f * s, 21, 13 + big }, AxisAngle({ 1, 0, 0 }, Rad(-2)) } },
				{ kFront, f.chest * Xf{ { 3 * s, 28, 100 }, AxisAngle({ 0, 0, 1 }, Rad(-22) * s) * AxisAngle({ 1, 0, 0 }, Rad(-14)) } },
				{ kRound, Mix(f.chest * Xf{ { 29 * s, 17, 88 }, AxisAngle({ 0, 0, 1 }, Rad(-60) * s) * AxisAngle({ 1, 0, 0 }, Rad(-10)) }, f.pelvis * Xf{ V3{ wide * s, 6, 8 } + out * 12, {} } * a_hung, 0.45f) },
				{ kSide, f.pelvis * Xf{ out * 6 + V3{ wide * 0.45f * s, 1, 3 }, {} } * a_hung },
				{ kHooked, f.pelvis * a_hung },
			};
			return Path(k, static_cast<int>(std::size(k)), t);
		}
		static Xf Path(const Key* k, int n, float t)  // smoothly from place to place, starting and ending at rest
		{
			int           i = 0;
			while (i < n - 2 && t >= k[i + 1].t) ++i;
			const auto v = [&](int j) { return j <= 0 || j >= n - 1 ? V3{} : (k[j + 1].x.t - k[j - 1].x.t) * (1 / (k[j + 1].t - k[j - 1].t)); };
			const float T = k[i + 1].t - k[i].t, u = (t - k[i].t) / T;
			// Turning: smooth over all keys, not stopping at each.
			const auto turn = [&](float at) {
				int j = 0;
				while (j < n - 2 && at >= k[j + 1].t) ++j;
				return Slerp(k[j].x.r, k[j + 1].x.r, std::clamp((at - k[j].t) / (k[j + 1].t - k[j].t), 0.0f, 1.0f));
			};
			Q     q = turn(t);
			float w = 1;
			for (const float d : { -0.12f, -0.08f, -0.04f, 0.04f, 0.08f, 0.12f }) {
				const float e = std::min({ 1.0f, (t - k[0].t) / 0.12f, (k[n - 1].t - t) / 0.12f });
				w += 1, q = Slerp(q, turn(t + d * e), 1 / w);
			}
			return { Curve(k[i].x.t, k[i + 1].x.t, v(i), v(i + 1), T, u), q };
		}

		static float Bump(float t, float a, float b, float c, float d) { return Smooth((t - a) / (b - a)) * (1 - Smooth((t - c) / (d - c))); }

		// The back and the head; the hands come after, once those are where they go.
		Pose Stance(float t) const
		{
			Pose        p;
			const float s = right ? 1.0f : -1.0f, front = Bump(t, kReach, kFront, kFront, kSide), side = Bump(t, kFront, kSide, kHooked, kEnd);
			p.weight = Smooth(t / 0.45f) * Smooth((kEnd - t) / 0.50f);
			p.follow = Bump(t, kFront, kRound, kHooked, kEnd);
			p.pitch = kBow * Bump(t, 0, kReach, kReach, kOver) + Rad(3) * front + Rad(2) * side;
			p.twist = Rad(20) * side * s, p.roll = Rad(9) * side * s;
			p.headPitch = kNod * Bump(t, 0, kReach, kReach + 0.1f, kOver + 0.1f) + Rad(24) * front + Rad(24) * side;
			p.headYaw = (Rad(5) * front + Rad(34) * side) * s;
			const float reach = Smooth(t / 0.50f), carry = reach * (1 - Smooth((t - kHooked - 0.05f) / (kEnd - kHooked - 0.05f)));
			const float help = both ? reach * (1 - Smooth((t - kFront + 0.02f) / 0.55f)) : 0.0f;
			p.rightArm = right ? carry : help, p.leftArm = right ? help : carry;
			return p;
		}

		// Both palms on the cheeks of the helmet. The carrying hand turns about its place there as the arm comes down.
		void Hands(float t, const Xf& a_helmet, const Frames& f, Pose& p) const
		{
			const float open = 5 * (1 - Smooth((t - 0.15f) / (kReach - 0.20f)));                                        // comes in from outside
			const float away = Smooth((t - kHooked) / 0.30f) * 6, freed = Smooth((t - kFront) / 0.35f) * 6;
			// The carrying hand stays on the side away from him while the helmet turns under it: from the cheek to the brow.
			const float s = right ? 1.0f : -1.0f;
			const V3    ahead = Rot(Inv(f.pelvis.r) * a_helmet.r, { 0, 1, 0 });
			const float faces = std::atan2(ahead.x * s, ahead.y), out = std::abs(std::atan2(hung.out.x, hung.out.y));
			const float slid = Smooth((t - kFront + 0.10f) / (kSide - kFront)), over = kPi / 2 + (std::clamp(out - (faces < -1.0f ? faces + 2 * kPi : faces), 0.0f, kPi / 2) - kPi / 2) * slid;
			const float up = 1 - Smooth((t - kReach) / (kFront - kReach));  // elbows out while they are high
			p.rightElbow = Lerp({ 0.75f, -0.55f, -0.75f }, kElbow, up), p.leftElbow = { -p.rightElbow.x, p.rightElbow.y, p.rightElbow.z };
			for (V3* e : { &p.rightElbow, &p.leftElbow }) *e = Rot(f.chest.r, *e);
			// The hands keep their place and their way round on the helmet. Only the one that carries it goes round, slowly, as its arm
			// comes down: first the fingers point up along the cheek, in the end down. The other lets go in front of him and stays there.
			const Xf   there = t > kFront ? Helmet(std::min(t, kFront + 0.12f), f, hung.at) : a_helmet;
			const auto put = [&](bool a_right, const Xf& a_on, float a_about, float a_off, float a_back, V3& a_point, V3& a_palm, V3& a_fingers) {
				const V3 forth{ a_right ? -std::cos(a_about) : std::cos(a_about), std::abs(std::sin(a_about)), 0 };  // along the helmet, towards the face
				a_point = a_on.t + Rot(a_on.r, shell.Grip(a_about, kPalm + a_off)), a_palm = Rot(a_on.r, V3{ -std::sin(a_about), -std::cos(a_about), 0 });
				a_fingers = Rot(a_on.r, V3{ 0, 0, 1 } * std::cos(a_back) - forth * std::sin(a_back));
			};
			const float lift = 2.0f * std::sin(kPi * slid), hold_ = kBack[0] + (kBack[1] - kBack[0]) * Smooth((t - kReach) / (kFront - kReach));
			const float down = hold_ + (kBack[2] - kBack[1]) * Smooth((t - kFront + 0.05f) / (kSide - kFront));
			put(true, right ? a_helmet : there, right ? over : kPi / 2, open + (right ? away + lift : freed), right ? down : hold_, p.right, p.rightPalm, p.rightFingers);
			put(false, right ? there : a_helmet, right ? -kPi / 2 : -over, open + (right ? freed : away + lift), right ? hold_ : down, p.left, p.leftPalm, p.leftFingers);
			// First up in front of him, wherever the arms were, and only from there to the helmet.
			if (const float near = Smooth((t - 0.10f) / (kReach - 0.12f)); near < 1) {
				for (const bool r : { false, true }) {
					V3& to = r ? p.right : p.left;
					to = Lerp(f.chest.t + Rot(f.chest.r, V3{ (r ? 1.0f : -1.0f) * kReady.x, kReady.y, kReady.z }), to, near);
				}
			}
			// Down at the hip the elbow goes back and out as seen along the arm, wherever that points: so the two never fall together.
			{
				const V3 along = Unit(Rot(Inv(f.chest.r), (right ? p.right : p.left) - f.shoulder[right])), bend{ kBelt.x * s, kBelt.y, kBelt.z };
				const V3 to = Rot(f.chest.r, Rot(FromTo({ 0, 0, -1 }, along), bend));
				V3&      e = right ? p.rightElbow : p.leftElbow;
				e = Lerp(Unit(e), Unit(to), Smooth((t - kFront + 0.15f) / (kRound - kFront)));
			}
			p.flat = p.firm = true;
			p.on = 0;
			const float hold = Smooth((t - 0.25f) / (kReach - 0.25f));
			p.rightFist = 0.06f + 0.20f * hold * (1 - (right ? away : freed) / 6), p.leftFist = 0.06f + 0.20f * hold * (1 - (right ? freed : away) / 6);
		}
		static inline float kPalm = 1.8f, kAhead = 0.5f, kHigh = 16, kLift = 17.5f, kBow = Rad(19), kNod = Rad(25);
		static inline float kBack[3]{ Rad(52), Rad(-12), Rad(-115) };  // how far the fingers lean from straight up to the back of the helmet: at the head, in front, on the belt
		static inline V3    kHipElbow{ 0.2f, -1.0f, 0.1f };  // (a mask)
		static inline V3    kBelt{ -0.49f, -0.51f, 0.35f };
		static inline V3    kReady{ 13, 22, 98 };
		static inline V3    kElbow{ 0.15f, 1.0f, -1.0f };
	};
}
