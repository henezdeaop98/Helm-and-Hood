#pragma once
// Small maths kit with no game types, so the pose, rig and fight code can be tested outside the game.
#include <algorithm>
#include <cmath>

namespace fx
{
	constexpr float kPi = 3.14159265f;
	constexpr float Rad(float d) { return d * kPi / 180.0f; }

	struct V3
	{
		float x = 0, y = 0, z = 0;
		V3 operator+(const V3& o) const { return { x + o.x, y + o.y, z + o.z }; }
		V3 operator-(const V3& o) const { return { x - o.x, y - o.y, z - o.z }; }
		V3 operator*(float s) const { return { x * s, y * s, z * s }; }
	};
	inline float Dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	inline V3    Cross(const V3& a, const V3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
	inline float Len(const V3& a) { return std::sqrt(Dot(a, a)); }
	inline V3    Unit(const V3& a, const V3& fallback = { 0, 0, 1 })
	{
		const float l = Len(a);
		return l > 1e-5f ? a * (1.0f / l) : fallback;
	}
	inline V3    Lerp(const V3& a, const V3& b, float t) { return a + (b - a) * t; }
	inline float Smooth(float t)
	{
		t = std::clamp(t, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	struct Q
	{
		float x = 0, y = 0, z = 0, w = 1;
	};
	inline Q operator*(const Q& a, const Q& b)
	{
		return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
			a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
	}
	inline Q Inv(const Q& q) { return { -q.x, -q.y, -q.z, q.w }; }
	inline Q Norm(const Q& q)
	{
		const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
		return l > 1e-6f ? Q{ q.x / l, q.y / l, q.z / l, q.w / l } : Q{};
	}
	inline V3 Rot(const Q& q, const V3& v)
	{
		const V3 u{ q.x, q.y, q.z };
		const V3 t = Cross(u, v) * 2.0f;
		return v + t * q.w + Cross(u, t);
	}
	inline Q AxisAngle(const V3& axis, float a)
	{
		const float s = std::sin(a * 0.5f);
		return { axis.x * s, axis.y * s, axis.z * s, std::cos(a * 0.5f) };
	}
	inline Q FromTo(const V3& from, const V3& to)
	{
		const V3    f = Unit(from), t = Unit(to);
		const float d = Dot(f, t);
		if (d < -0.9999f) {
			const V3 any = std::abs(f.x) < 0.9f ? V3{ 1, 0, 0 } : V3{ 0, 1, 0 };
			return AxisAngle(Unit(Cross(f, any)), kPi);
		}
		const V3 c = Cross(f, t);
		return Norm({ c.x, c.y, c.z, 1.0f + d });
	}
	inline Q Slerp(const Q& a, Q b, float t)
	{
		float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
		if (d < 0) {
			b = { -b.x, -b.y, -b.z, -b.w };
			d = -d;
		}
		if (d > 0.9995f) {
			return Norm({ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t });
		}
		const float o = std::acos(d), s = std::sin(o), p = std::sin((1 - t) * o) / s, q = std::sin(t * o) / s;
		return { a.x * p + b.x * q, a.y * p + b.y * q, a.z * p + b.z * q, a.w * p + b.w * q };
	}

	struct M3
	{
		V3 x, y, z;  // columns
	};
	inline M3 ToM(const Q& q) { return { Rot(q, { 1, 0, 0 }), Rot(q, { 0, 1, 0 }), Rot(q, { 0, 0, 1 }) }; }
	inline Q  ToQ(const M3& m)
	{
		const float t = m.x.x + m.y.y + m.z.z;
		Q           q;
		if (t > 0) {
			const float s = std::sqrt(t + 1.0f) * 2.0f;
			q = { (m.y.z - m.z.y) / s, (m.z.x - m.x.z) / s, (m.x.y - m.y.x) / s, 0.25f * s };
		} else if (m.x.x > m.y.y && m.x.x > m.z.z) {
			const float s = std::sqrt(1.0f + m.x.x - m.y.y - m.z.z) * 2.0f;
			q = { 0.25f * s, (m.y.x + m.x.y) / s, (m.z.x + m.x.z) / s, (m.y.z - m.z.y) / s };
		} else if (m.y.y > m.z.z) {
			const float s = std::sqrt(1.0f + m.y.y - m.x.x - m.z.z) * 2.0f;
			q = { (m.y.x + m.x.y) / s, 0.25f * s, (m.z.y + m.y.z) / s, (m.z.x - m.x.z) / s };
		} else {
			const float s = std::sqrt(1.0f + m.z.z - m.x.x - m.y.y) * 2.0f;
			q = { (m.z.x + m.x.z) / s, (m.z.y + m.y.z) / s, 0.25f * s, (m.x.y - m.y.x) / s };
		}
		return Norm(q);
	}

	struct Xf
	{
		V3 t;
		Q  r;
	};
	inline Xf operator*(const Xf& a, const Xf& b) { return { a.t + Rot(a.r, b.t), a.r * b.r }; }
	inline Xf Inv(const Xf& a)
	{
		const Q i = Inv(a.r);
		return { Rot(i, a.t * -1.0f), i };
	}

	// Critically damped follow: smooth starts and stops without overshoot.
	struct Spring
	{
		float v = 0;
		void  To(float& x, float target, float time, float dt)
		{
			const float o = 2.0f / std::max(time, 0.01f), k = o * dt, e = 1.0f / (1.0f + k + 0.48f * k * k + 0.235f * k * k * k);
			const float c = x - target, m = (v + c * o) * dt;
			v = (v - m * o) * e;
			x = target + (c + m) * e;
		}
	};
}
