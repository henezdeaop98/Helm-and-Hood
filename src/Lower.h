#pragma once
// Letting a hood down by hand; no game types. The cloth leads (Hood.h, worked out beforehand and played back) and the hands go with its edge.
#include "Body.h"
#include "Hood.h"

namespace fx
{
	// The fold as it's played: every node of the cloth at rest pose, at even steps.
	struct Folded
	{
		static constexpr float kStep = 1 / 30.0f;
		std::vector<std::vector<V3>> at;
		int   hold[2]{ -1, -1 }, grip[2]{ -1, -1 };  // left, right: where the hands have the hood, and the cloth over his face
		float nod = 9;                              // how far he bows his head to it, degrees
		float face = 0;                             // how long that one takes, before the hood starts
		std::vector<char>  mouth;                   // nodes of the face cloth
		std::vector<float> free;                    // how much each may sway once down
		hood::Mesh         mesh;
		std::vector<int>   weld;
		std::vector<V3>    rest;
		static constexpr float kPull = 0.62f, kAfter = 0.50f;  // the face cloth comes down; the hands go on to the hood
		float Length() const { return at.empty() ? 0.0f : static_cast<float>(at.size() - 1) * kStep; }
		V3 Node(int i, float t) const
		{
			const float q = std::clamp(t / kStep, 0.0f, static_cast<float>(at.size() - 1));
			const auto  k = std::min(static_cast<std::size_t>(q), at.size() - 1), n = std::min(k + 1, at.size() - 1);
			return Lerp(at[k][i], at[n][i], q - static_cast<float>(k));
		}
		// The whole of it, or nothing if it's not a hood that can be let down. a_points, a_tris: what else he has on, head and all.
		static Folded Make(const std::vector<V3>& p, const std::vector<hood::Tri>& t, const V3& a_head, std::vector<V3> a_points, std::vector<hood::Tri> a_tris, const hood::Tune* a_tune = nullptr, int a_refine = -1)
		{
			using hood::Role;
			Folded     o;
			const V3   lo = a_head - V3{ 30, 30, 40 }, hi = a_head + V3{ 30, 30, 26 };
			hood::Mesh fine = hood::Fold::Finer(p, t, a_refine >= 0 ? a_refine : t.size() > 2500 ? 0 : 1);
			const auto parts = hood::Sort(fine, a_head);
			if (!parts.hood || !parts.open) return o;
			hood::Body body;
			body.Build(a_points, a_tris, lo, hi);
			const auto play = [&](hood::Fold& f, float a_long, const std::vector<V3>& a_other, const std::vector<char>& a_mine) {
				const auto keep = [&] {
					auto x = f.shown;
					for (std::size_t i = 0; i < x.size(); ++i)
						if (a_mine[i]) x[i] = a_other[i];
					o.at.push_back(std::move(x));
				};
				if (o.at.empty()) keep();
				for (float s = 0; s < a_long; s += kStep) f.Step(kStep / 2), f.Step(kStep / 2), keep();
			};
			std::vector<float> loose;
			std::vector<V3>    down;
			if (parts.face) {
				hood::Fold f;
				f.tune.pull = kPull, f.tune.settle = kAfter, f.tune.lift = 2.2f;
				if (a_tune) f.tune.crest = a_tune->crest, f.tune.over = a_tune->over, f.tune.drop = a_tune->drop;
				if (!f.Build(fine, parts.of, Role::kFace, a_head, body) || f.hold[0] < 0 || f.hold[1] < 0) return o;
				o.mouth.assign(f.x.size(), 0), o.nod = 5;
				for (std::size_t k = 0; k < fine.t.size(); ++k)
					if (parts.of[k] == Role::kFace)
						for (int i : fine.t[k]) o.mouth[f.toWeld[i]] = 1;
				play(f, f.Length(), {}, std::vector<char>(f.x.size(), 0));
				o.grip[0] = f.hold[0], o.grip[1] = f.hold[1], o.face = static_cast<float>(o.at.size() - 1) * kStep;
				loose = f.Free(12), down = o.at.back();
				// The hood comes to lie over it.
				const int base = static_cast<int>(a_points.size());
				a_points.insert(a_points.end(), down.begin(), down.end());
				for (std::size_t k = 0; k < fine.t.size(); ++k)
					if (parts.of[k] == Role::kFace) a_tris.push_back({ base + f.toWeld[fine.t[k][0]], base + f.toWeld[fine.t[k][1]], base + f.toWeld[fine.t[k][2]] });
				body.Build(a_points, a_tris, lo, hi);
			}
			hood::Fold f;
			if (a_tune) f.tune = *a_tune;
			if (!f.Build(fine, parts.of, Role::kCloth, a_head, body) || f.hold[0] < 0 || f.hold[1] < 0) return o.at.clear(), o;
			if (o.mouth.empty()) o.mouth.assign(f.x.size(), 0);
			play(f, f.Length(), down, o.mouth);
			o.hold[0] = f.hold[0], o.hold[1] = f.hold[1], o.free = f.Free(12), o.rest = f.rest;
			f.Judge(o.stretch, o.deep);
			for (std::size_t i = 0; i < o.free.size(); ++i) o.free[i] = o.mouth[i] ? 0.35f * std::min(1.0f, loose[i]) : std::min(1.0f, o.free[i]);
			o.pinned = f.pinned, o.outer = f.outer, o.body = std::move(body), o.weld = f.toWeld, o.mesh = std::move(fine);
			return o;
		}
		std::vector<char> pinned, outer;
		float             stretch = 1, deep = 0;
		hood::Body        body;  // what it lies on
	};

	// One letting down; pulling it up is the same backwards.
	struct Lower
	{
		static constexpr float kReach = 0.60f;  // the hands have the edge
		static constexpr float kLetGo = 0.78f;  // hood time at which they leave it
		static constexpr float kBare = 0.50f;   // hood time at which it's off the crown: hair shows, the game takes it off
		static constexpr float kHome = 1.15f;   // from letting go until the arms are down

		static constexpr float kDown = 0.62f;   // from letting go until the hands are low in front, where the game's own arms may have them back

		const Folded& cloth;
		Xf            headRest;  // the head bone at rest
		bool          both = true;

		float End() const { return kReach + cloth.face + std::max(cloth.Length() - cloth.face, kLetGo + kHome); }
		static float Hood(float t) { return std::max(0.0f, t - kReach); }  // where the cloth is, face cloth first
		bool         Bare(float t) const { return t - kReach - cloth.face >= kBare; }
		// How much what hung on the head hangs on the shoulders by now.
		static float Loose(float a_hood) { return Smooth((a_hood - 0.15f) / 0.75f); }
		static float Mouth(float a_hood) { return Smooth(a_hood / Folded::kPull); }  // the same for the face cloth

		static float Bump(float t, float a, float b, float c, float d) { return Smooth((t - a) / (b - a)) * (1 - Smooth((t - c) / (d - c))); }
		Pose Stance(float t) const
		{
			Pose        p;
			const float in = t;
			t -= cloth.face;
			const float h = t - kReach;
			p.weight = Smooth(in / 0.25f) * (1 - Smooth((h - kLetGo - kDown) / (kHome - kDown))), p.still = 0.35f;
			p.headPitch = Rad(cloth.nod) * Bump(t, 0.1f, kReach, kReach + 0.30f, kReach + 0.60f) - Rad(5) * Bump(h, 0.35f, 0.75f, 0.80f, 1.25f);
			p.pitch = Rad(4) * Bump(t, 0.1f, kReach, kReach + 0.3f, kReach + 0.7f);
			if (cloth.face > 0) p.headPitch -= Rad(6) * Bump(in, 0.2f, kReach, kReach + 0.45f, kReach + cloth.face);  // chin up
			const float arms = Smooth(in / (kReach - 0.05f)) * (1 - Smooth((h - kLetGo - kDown) / (kHome - kDown - 0.05f)));
			p.rightArm = arms, p.leftArm = both ? arms : 0.0f;
			return p;
		}
		void Hands(float t, const Frames& f, Pose& p) const
		{
			if (t >= kReach + cloth.face || cloth.face <= 0) return Edge(t - cloth.face, f, p);
			// First the cloth over his mouth: both hands at its upper edge, down to the neck, then on up to the hood.
			Edge(kReach, f, p);
			const float h = std::max(0.0f, t - kReach), down = std::min(h, Folded::kPull), on = Smooth((h - Folded::kPull) / (cloth.face - Folded::kPull)), k = Mouth(down);
			const float open = 6 * (1 - Smooth((t - 0.15f) / (kReach - 0.18f)));
			const Xf    head = f.head * Inv(headRest);
			const auto  now = [&](const V3& q) { return Lerp((head * Xf{ q, {} }).t, (f.chest * Xf{ q, {} }).t, k); };
			for (int side = 0; side < 2; ++side) {
				const float s = side ? 1.0f : -1.0f;
				const V3    q = cloth.Node(cloth.grip[side], down), out = Unit(V3{ s * 0.9f, 0.75f, -0.15f });
				V3          at = now(q + out * (kPalm + 0.6f + open)), palm = Unit(now(q) - now(q + out)), pole{ 0.8f * s, 0.1f, -0.8f };
				if (const float come = 1 - t / (kReach - 0.12f); come > 0) {
					const V3 end = (f.chest * Xf{ { 17 * s, 15, 82 }, {} }).t, over = (f.chest * Xf{ { 15 * s, 24, 104 }, {} }).t;
					const float u = Smooth(come);
					at = Lerp(Lerp(at, over, u), Lerp(over, end, u), u), palm = Unit(Lerp(palm, Unit(Rot(f.chest.r, V3{ -s, 0, -0.3f })), u), palm);
				}
				auto &point = side ? p.right : p.left, &face = side ? p.rightPalm : p.leftPalm, &fingers = side ? p.rightFingers : p.leftFingers, &elbow = side ? p.rightElbow : p.leftElbow;
				auto& fist = side ? p.rightFist : p.leftFist;
				const V3 clear = Rot(f.chest.r, V3{ 3 * s, 5, 0 }) * std::sin(on * kPi);
				point = Lerp(at, point, on) + clear, face = Unit(Lerp(palm, face, on), palm), elbow = Lerp(pole, elbow, on);
				const V3 S = f.shoulder[side];
				fingers = Unit(point - (S + Unit(Unit(elbow) + Unit(point - S) * 0.5f) * 19));
				fist = 0.10f + 0.45f * Bump(t, kReach - 0.2f, kReach, kReach + Folded::kPull - 0.03f, kReach + Folded::kPull + 0.12f) + 0.38f * Smooth((h - cloth.face + 0.15f) / 0.15f);
			}
		}
		void Edge(float t, const Frames& f, Pose& p) const  // t: as if there were no face cloth
		{
			const float h = std::clamp(t - kReach, 0.0f, kLetGo), k = Loose(h), back = Smooth((h - 0.25f) / 0.45f);
			const float open = 6 * (1 - Smooth((t - 0.15f) / (kReach - 0.18f))), away = 7 * Smooth((t - kReach - kLetGo) / 0.30f);
			const Xf    head = f.head * Inv(headRest);
			const auto  now = [&](const V3& q) { return Lerp((head * Xf{ q, {} }).t, (f.chest * Xf{ q, {} }).t, k); };
			for (int side = 0; side < 2; ++side) {
				const float s = side ? 1.0f : -1.0f;
				const V3    on = cloth.Node(cloth.hold[side], h + cloth.face), mid = headRest.t + V3{ 0, 0.5f, 4 };
				const V3    out = Unit(V3{ s * 0.9f, 0, 0 } + Unit(on - mid));             // off the cloth
				V3          at = now(on + out * (kPalm + open + away)), palm = Unit(now(on) - now(on + out));
				V3          pole = Lerp({ 0.95f * s, 0.25f, -0.35f }, { 0.85f * s, 0.75f, 0.35f }, back);  // up and forward once they're behind his head
				// Afterwards out past his ears and down in front of him; beforehand up the same way.
				const float gone = (t - kReach - kLetGo) / (kDown + 0.12f), come = 1 - t / (kReach - 0.12f), low = std::clamp(std::max(gone, come), 0.0f, 1.0f);
				if (low > 0) {
					const V3    by = (f.chest * Xf{ { kBy.x * s, kBy.y, kBy.z }, {} }).t, end = (f.chest * Xf{ { 17 * s, 15, 82 }, {} }).t;
					const float u = Smooth(low);
					const V3    over = gone > come ? by : Lerp(at, end, 0.5f);
					at = Lerp(Lerp(at, over, u), Lerp(over, end, u), u);
					palm = Unit(Lerp(palm, Unit(Rot(f.chest.r, V3{ -s, 0, -0.3f })), u), palm), pole = Lerp(pole, { kPole.x * s, kPole.y, kPole.z }, Smooth(low * kSoon));
				}
				const V3    S = f.shoulder[side], fingers = Unit(at - (S + Unit(Unit(pole) + Unit(at - S) * 0.5f) * 19));
				(side ? p.right : p.left) = at, (side ? p.rightPalm : p.leftPalm) = palm, (side ? p.rightFingers : p.leftFingers) = fingers;
				(side ? p.rightElbow : p.leftElbow) = pole;
				(side ? p.rightFist : p.leftFist) = 0.10f + 0.38f * Bump(t, kReach - 0.20f, kReach, kReach + kLetGo - 0.05f, kReach + kLetGo + 0.15f);
			}
			p.flat = true, p.on = 0;
		}
		static inline float kPalm = 1.2f, kSoon = 2.0f;
		static inline V3    kBy{ 34, 18, 140 }, kPole{ 0.7f, -0.2f, -1.0f };
	};
}
