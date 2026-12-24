#pragma once
#include "Vec.h"

inline fx::V3       V(const RE::NiPoint3& p) { return { p.x, p.y, p.z }; }
inline RE::NiPoint3 P(const fx::V3& v) { return { v.x, v.y, v.z }; }
inline fx::Xf       ToXf(const RE::NiTransform& t)
{
	const auto&  e = t.rotate.entry;
	const fx::M3 m{ { e[0][0], e[1][0], e[2][0] }, { e[0][1], e[1][1], e[2][1] }, { e[0][2], e[1][2], e[2][2] } };
	return { V(t.translate), fx::ToQ(m) };
}
inline RE::NiTransform ToNi(const fx::Xf& x, float a_scale = 1.0f)
{
	const auto      m = fx::ToM(x.r);
	RE::NiTransform t;
	auto&           e = t.rotate.entry;
	e[0][0] = m.x.x, e[1][0] = m.x.y, e[2][0] = m.x.z;
	e[0][1] = m.y.x, e[1][1] = m.y.y, e[2][1] = m.y.z;
	e[0][2] = m.z.x, e[1][2] = m.z.y, e[2][2] = m.z.z;
	t.translate = P(x.t);
	t.scale = a_scale;
	return t;
}
