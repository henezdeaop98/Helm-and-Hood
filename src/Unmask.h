#pragma once
// A rigid mask under a hood; no game types. One hand takes it off his face and hangs it on the belt, then both let the hood down.
#include "Helm.h"
#include "Lower.h"

namespace fx
{
	struct Unmask
	{
		static constexpr float kReach = 0.58f, kOff = 0.86f, kFront = 1.22f, kRound = 1.66f, kSide = 2.02f, kHooked = 2.30f, kEnd = 2.85f;

		const Shell& shell;
		Hung         hung;
		bool         right = true;

		Xf Helmet(float t, const Frames& f, const Xf& a_hung) const
		{
			if (t <= kReach) return f.head;
			if (t >= kHooked) return f.pelvis * a_hung;
			const float s = right ? 1.0f : -1.0f;
			const V3    out = hung.out;
			const float wide = 16 * Smooth((-out.y - 0.35f) / 0.5f);
			const Doff::Key k[]{
				{ kReach, f.head },
				{ kOff, f.head * Xf{ { 0.5f * s, 8, -1.5f }, AxisAngle({ 1, 0, 0 }, Rad(-5)) } },
				{ kFront, f.chest * Xf{ { 8 * s, 19, 100 }, AxisAngle({ 0, 0, 1 }, Rad(-28) * s) * AxisAngle({ 1, 0, 0 }, Rad(-14)) } },
				{ kRound, Mix(f.chest * Xf{ { 27 * s, 13, 86 }, AxisAngle({ 0, 0, 1 }, Rad(-65) * s) * AxisAngle({ 1, 0, 0 }, Rad(-10)) }, f.pelvis * Xf{ V3{ wide * s, 6, 8 } + out * 12, {} } * a_hung, 0.45f) },
				{ kSide, f.pelvis * Xf{ out * 6 + V3{ wide * 0.45f * s, 1, 3 }, {} } * a_hung },
				{ kHooked, f.pelvis * a_hung },
			};
			return Doff::Path(k, static_cast<int>(std::size(k)), t);
		}
		Pose Stance(float t) const
		{
			Pose        p;
			const float s = right ? 1.0f : -1.0f, front = Doff::Bump(t, kReach, kFront, kFront, kSide), side = Doff::Bump(t, kFront, kSide, kHooked, kEnd);
			p.weight = Smooth(t / 0.30f) * Smooth((kEnd - t) / 0.40f), p.follow = Doff::Bump(t, kFront, kRound, kHooked, kEnd);
			p.pitch = Rad(3) * front + Rad(2) * side, p.twist = Rad(15) * side * s, p.roll = Rad(5) * side * s;
			p.headPitch = Rad(9) * Doff::Bump(t, 0, kReach * 0.9f, kReach, kFront) + Rad(17) * front + Rad(20) * side;
			p.headYaw = (Rad(8) * front + Rad(28) * side) * s;
			const float carry = Smooth(t / (kReach - 0.05f)) * (1 - Smooth((t - kHooked - 0.05f) / (kEnd - kHooked - 0.10f)));
			p.rightArm = right ? carry : 0.0f, p.leftArm = right ? 0.0f : carry;
			return p;
		}
		// Where a palm lies on it a_about radians from its front, low down.
		V3 Grip(float a_about, float a_off) const
		{
			const V3 n{ std::sin(a_about), std::cos(a_about), 0 };
			float    d = 0;
			for (const V3& p : shell.v)
				if (std::abs(p.z + 1.5f) < 4) d = std::max(d, Dot(p, n));
			return n * ((d > 0 ? d : 9.0f) + a_off) + V3{ 0, 0, -1.5f };
		}
		void Hands(float t, const Xf& a_mask, const Frames& f, Pose& p) const
		{
			const float open = 5 * (1 - Smooth((t - 0.15f) / (kReach - 0.20f))), away = Smooth((t - kHooked) / 0.30f) * 6, s = right ? 1.0f : -1.0f;
			const V3    ahead = Rot(Inv(f.pelvis.r) * a_mask.r, { 0, 1, 0 });
			const float faces = std::atan2(ahead.x * s, ahead.y), out = std::abs(std::atan2(hung.out.x, hung.out.y));
			const float slid = Smooth((t - kFront + 0.10f) / (kSide - kFront)), over = kCheek + (std::clamp(out - (faces < -1.0f ? faces + 2 * kPi : faces), 0.0f, kPi / 2) - kCheek) * slid;
			const float up = 1 - Smooth((t - kReach) / (kFront - kReach));
			V3          pole = Lerp({ 0.75f, -0.55f, -0.75f }, { 0.75f, 0.0f, -0.8f }, up);
			pole = Lerp(pole, Doff::kHipElbow, Smooth((t - kFront + 0.15f) / (kRound - kFront))), pole.x *= s, pole = Rot(f.chest.r, pole);
			const V3 at = a_mask.t + Rot(a_mask.r, Grip(over * s, Doff::kPalm + open + away + 1.5f * std::sin(kPi * slid)));
			const V3 palm = Rot(a_mask.r, V3{ -std::sin(over * s), -std::cos(over * s), 0 }), S = f.shoulder[right];
			(right ? p.right : p.left) = at, (right ? p.rightPalm : p.leftPalm) = palm, (right ? p.rightElbow : p.leftElbow) = pole;
			(right ? p.rightFingers : p.leftFingers) = Unit(at - (S + Unit(Unit(pole) + Unit(at - S) * Doff::kAhead) * 19));
			(right ? p.rightFist : p.leftFist) = 0.06f + 0.30f * Smooth((t - 0.25f) / (kReach - 0.25f)) * (1 - away / 6);
			p.flat = true, p.on = 0;
		}
		// A mask is thin: pressed in like a helmet it would be gone.
		static float Press(const Shell& s, float a_press) { return std::min(a_press, 0.22f * (s.hi.y - s.lo.y)); }
		static inline float kCheek = Rad(48);
	};

	// The mask, then the hood. Putting it all on again is the same backwards.
	struct Reveal
	{
		static constexpr float kLead = Unmask::kHooked + 0.06f, kOver = 0.56f;  // the hood's part begins; the hand has changed over
		Unmask mask;
		Lower  hood;
		float  End() const { return kLead + hood.End(); }

		Pose Stance(float t) const
		{
			Pose a = mask.Stance(t);
			if (t <= kLead) return a;
			Pose        b = hood.Stance(t - kLead);
			const float s = Smooth((t - kLead) / kOver);
			a = mask.Stance(kLead);
			if (s >= 1) return b;
			const auto mix = [&](float x, float y) { return x + (y - x) * s; };
			b.weight = mix(a.weight, b.weight), b.follow = mix(a.follow, b.follow), b.pitch = mix(a.pitch, b.pitch), b.twist = mix(a.twist, b.twist), b.roll = mix(a.roll, b.roll);
			b.headPitch = mix(a.headPitch, b.headPitch), b.headYaw = mix(a.headYaw, b.headYaw);
			(mask.right ? b.rightArm : b.leftArm) = 1;
			return b;
		}
		void Hands(float t, const Xf& a_mask, const Frames& f, Pose& p) const
		{
			if (t <= kLead) return mask.Hands(t, a_mask, f, p);
			hood.Hands(t - kLead, f, p);
			const float s = Smooth((t - kLead) / kOver);
			if (s >= 1) return;
			Pose q;
			mask.Hands(t, a_mask, f, q);
			const bool r = mask.right;
			const auto mix = [&](V3 Pose::*m, bool unit) { p.*m = Lerp(q.*m, p.*m, s); if (unit) p.*m = Unit(p.*m); };
			mix(r ? &Pose::right : &Pose::left, false), mix(r ? &Pose::rightPalm : &Pose::leftPalm, true), mix(r ? &Pose::rightElbow : &Pose::leftElbow, false);
			auto&    at = r ? p.right : p.left;
			at = at + Rot(f.chest.r, V3{ r ? 8.0f : -8.0f, 9, 0 }) * std::sin(kPi * s);  // round his side, not through it
			const V3 S = f.shoulder[r], pole = r ? p.rightElbow : p.leftElbow;
			(r ? p.rightFingers : p.leftFingers) = Unit(at - (S + Unit(Unit(pole) + Unit(at - S) * 0.5f) * 19));
			auto& fist = r ? p.rightFist : p.leftFist;
			fist = (r ? q.rightFist : q.leftFist) * (1 - s) + fist * s;
		}
	};
}
