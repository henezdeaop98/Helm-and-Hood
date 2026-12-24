#pragma once
// The lowered hood moves a little as he does; no game types. A few masses spread over the folded cloth, each on a spring to where it
// lies, joined to their neighbours; every point of the cloth goes along with the ones near it, so layers that lie on each other stay so.
#include "Hood.h"

namespace fx
{
	struct Sway
	{
		struct Tune
		{
			float most = 2.6f;           // how far it can ever get, units
			float stiff = 24, loose = 15;  // how fast it swings back: near the hem, at the free end (radians a second)
			float damp = 0.22f, join = 160, gain = 0.55f, air = 0.55f;
		} tune;

		bool ok = false;

		// a_at: the cloth as it lies, a_free: 0 where it's held to 1 at its free end
		void Build(const std::vector<V3>& a_at, std::vector<float> a_free, const hood::Body& a_body)
		{
			const int n = static_cast<int>(a_at.size());
			_masses.clear(), _pull.assign(n, {}), ok = false;
			if (n < 10) return;
			{  // what lies together is equally free
				std::vector<std::vector<int>> near(n);
				for (int i = 0; i < n; ++i)
					for (int j = 0; j < n; ++j)
						if (const V3 d = a_at[i] - a_at[j]; Dot(d, d) < 2.6f * 2.6f) near[i].push_back(j);
				for (int pass = 0; pass < 4; ++pass) {
					auto was = a_free;
					for (int i = 0; i < n; ++i) {
						float s = 0;
						for (int j : near[i]) s += was[j];
						a_free[i] = s / static_cast<float>(near[i].size());
					}
				}
			}
			std::vector<float> gap(n, 1e9f);
			int                next = static_cast<int>(std::max_element(a_free.begin(), a_free.end()) - a_free.begin());
			for (int c = 0; c < kMasses; ++c) {  // each as far from the others as can be
				Mass m;
				m.at = a_at[next], m.free = a_free[next];
				_masses.push_back(m);
				float most = 0;
				for (int i = 0; i < n; ++i) {
					gap[i] = std::min(gap[i], Len(a_at[i] - m.at));
					if (gap[i] > most) most = gap[i], next = i;
				}
				if (most < 1.5f) break;
			}
			for (auto& m : _masses) {
				float d = a_body.Dist(m.at, &m.out);
				m.room = std::clamp(d - 0.5f, 0.15f, 0.6f);  // as far as it can go towards him
				if (d >= hood::Body::kFar) m.out = {};
			}
			for (std::size_t a = 0; a < _masses.size(); ++a)
				for (std::size_t b = a + 1; b < _masses.size(); ++b)
					if (const float d = Len(_masses[a].at - _masses[b].at); d < 7) _joins.push_back({ static_cast<int>(a), static_cast<int>(b), 1 - d / 9 });
			for (int i = 0; i < n; ++i) {
				_pull[i].room = std::max(0.0f, a_body.Dist(a_at[i], &_pull[i].out) - 0.2f);
				if (_pull[i].room > hood::Body::kFar - 0.5f) _pull[i].out = {};
				std::vector<std::pair<float, int>> w;
				for (std::size_t c = 0; c < _masses.size(); ++c) {
					const V3 d = a_at[i] - _masses[c].at;
					w.push_back({ std::exp(-Dot(d, d) / (2 * 3.2f * 3.2f)), static_cast<int>(c) });
				}
				std::partial_sort(w.begin(), w.begin() + std::min<std::size_t>(kNear, w.size()), w.end(), [](auto& a, auto& b) { return a.first > b.first; });
				float s = 1e-9f;
				for (int q = 0; q < kNear && q < static_cast<int>(w.size()); ++q) s += w[q].first;
				for (int q = 0; q < kNear && q < static_cast<int>(w.size()); ++q) _pull[i].mass[q] = w[q].second, _pull[i].w[q] = w[q].first / s * a_free[i];
			}
			Reset(), ok = true;
		}
		void Reset()
		{
			for (auto& m : _masses) m.d = m.v = m.speed = m.push = {};
			_first = 2;
		}

		// a_now: from rest pose to the world, for what hangs on his back; a_carried: from the world to what carries him, for the wind
		void Step(const Xf& a_now, float dt)
		{
			if (!ok || dt <= 0) return;
			const V3 shift = a_now.t - _was.t;
			if (dt > 0.25f || Len(shift) > 200) Reset();
			const Q  in = Inv(a_now.r);
			const V3 down = Rot(in, { 0, 0, -1 }) - V3{ 0, 0, -1 };
			for (auto& m : _masses) {
				const V3 v = (shift + Rot(a_now.r, m.at) - Rot(_was.r, m.at)) * (1 / dt);
				if (_first < 2) {
					V3 a = _first == 0 ? (v - m.speed) * (1 / dt) : V3{};
					if (const float l = Len(a); l > 2500) a = a * (2500 / l);
					m.push = Lerp(m.push, a, 1 - std::exp(-dt * 28));
				}
				if (_first < 2) m.speed = v;
				V3 wind = Rot(in, m.speed);
				if (const float l = Len(wind); l > 600) wind = wind * (600 / l);
				m.force = Rot(in, m.push) * -tune.gain + down * 500.0f - wind * tune.air;
			}
			if (_first > 0) --_first;
			_was = a_now;
			for (float left = std::min(dt, 0.1f); left > 1e-6f;) {
				const float h = std::min(left, 1 / 240.0f);
				left -= h;
				for (auto& m : _masses) m.sum = m.force;
				for (auto& j : _joins) {
					const V3 f = (_masses[j.b].d - _masses[j.a].d) * (tune.join * j.w);
					_masses[j.a].sum = _masses[j.a].sum + f, _masses[j.b].sum = _masses[j.b].sum - f;
				}
				for (auto& m : _masses) {
					const float w = tune.stiff + (tune.loose - tune.stiff) * m.free;
					m.v = (m.v + (m.sum - m.d * (w * w)) * h) * std::exp(-2 * tune.damp * w * h);
					m.d = m.d + m.v * h;
					// Never into him: it knocks against his back and stays there.
					if (const float q = Dot(m.d, m.out); q < -m.room) {
						m.d = m.d - m.out * (q + m.room);
						if (const float s = Dot(m.v, m.out); s < 0) m.v = m.v - m.out * (s * 1.15f);
					}
				}
			}
		}
		// How far point i of the cloth is from where it lies; in the rest pose's directions.
		V3 Off(int i) const
		{
			V3 o;
			for (int q = 0; q < kNear; ++q) {
				const V3&   d = _masses[_pull[i].mass[q]].d;
				const float l = Len(d);
				o = o + d * (_pull[i].w[q] * (l > 0.01f ? tune.most * std::tanh(l / tune.most) / l : 1.0f));
			}
			const float in = Dot(o, _pull[i].out) + _pull[i].room;  // nor any point of it
			return in < 0 ? o - _pull[i].out * in : o;
		}

	private:
		static constexpr int kMasses = 40, kNear = 6;
		struct Mass
		{
			V3    at, out, d, v, speed, push, force, sum;
			float free = 0, room = 0;
		};
		struct Join { int a, b; float w; };
		struct Pulls { int mass[kNear]{}; float w[kNear]{}; V3 out; float room = 0; };
		std::vector<Mass>  _masses;
		std::vector<Join>  _joins;
		std::vector<Pulls> _pull;
		Xf                 _was;
		int                _first = 2;
	};
}
