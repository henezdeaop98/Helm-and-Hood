#pragma once
// The upper body, posed live (from NGS Skinning). Model space: +X right, +Y forward, +Z up, feet at 0.
#include "Vec.h"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace fx
{
	// What a move goes by, in the space of the whole body: the head bone, the chest (a place at rest to where it is now), the pelvis bone.
	struct Frames
	{
		Xf head, chest, pelvis;
		V3 shoulder[2]{};  // left, right
	};

	class Body;
	struct Pose
	{
		float weight = 0;               // 0 = the game's animation, 1 = ours
		float pitch = 0;                // spine, radians: + leans forward
		float twist = 0;                // + turns right
		float roll = 0;                 // + tips right
		V3    right{ 12, 24, 60 };      // what the right fist holds, and where the blade in it points (past the thumb)
		V3    blade{ -0.4f, 0.8f, 0.2f };
		V3    left{ -12, 24, 60 };
		V3    thumb{ 0.8f, 0.3f, 0.4f };  // the same for the left fist: the way past its thumb
		V3    rightElbow{ 0.75f, -0.45f, -0.75f }, leftElbow{ -0.75f, -0.45f, -0.75f };  // about where the elbows like to be
		V3    rightPalm, leftPalm, rightFingers, leftFingers;  // for a hand laid flat on something: which way palm and fingers face
		bool  flat = false;
		bool  firm = false;  // they hold it: palms and fingers lie exactly as asked, and the arms follow. rightArm and leftArm then count on their own, without weight
		float rightFist = 1, leftFist = 1;  // 0 = open hand, 1 = closed
		float headYaw = 0, headPitch = 0;
		// Carrying: places given on him at rest that go wherever his chest does, and how far they count instead of the two above;
		// what's left of the game's own arms; how much of its sway the back gives up.
		V3    rightOn, leftOn;
		float on = 0, rightArm = 1, leftArm = 1, still = 0.85f;
		std::function<void(const Body&, Pose&)> aim;  // asked for the hands once back and head are in place
		float follow = 0;  // how far the back goes along with the hips, however they lean: 1 while he's busy at his belt
		float dt = 1 / 60.0f;  // since the last pose: no elbow swings faster than an arm can
		float knee = 0, depth = 35;  // 0 on his feet (the game's own legs) to 1 down on the right knee; how far the hips are lowered then
	};
	// Deep down he sits back on his heel: how far behind his feet's middle the hips are.
	inline float SitBack(float a_drop) { return std::clamp((a_drop - 35) * 0.5f, 0.0f, 5.0f); }

	// How the arms lay a moment ago, so that they never jump from one comfortable way to another.
	struct Habit
	{
		struct
		{
			Q     hand;
			float swing = 0;
			bool  known = false;
			V3    bend;      // for a hand laid flat: which way the elbow went, and how far the forearm was turned
			float need = 0;
			Q     lay[3], seen[3];  // upper arm, forearm and hand, as the chest sees them: laid there, and with the game's own mixed in
			bool  shown = false;
			bool  laid = false;
			Q     apart[8];  // from the game's arm to ours, bone by bone, while the two are mixed
			bool  mixed = false;
		} arm[2];
	};

	struct Skeleton
	{
		std::vector<int> parent;
		std::vector<Xf>  rest;
		int  spine[3]{ -1, -1, -1 }, neck = -1, head = -1, weapon = -1, com = -1, pelvis = -1;
		struct Arm
		{
			int clavicle = -1, upper = -1, fore = -1, hand = -1;
			int upperTwist[2]{ -1, -1 }, foreTwist[2]{ -1, -1 };  // the skin hangs on these; optional
			int finger[5][3];
		} right, left;
		struct Leg
		{
			int thigh = -1, calf = -1, foot = -1, toe = -1;
		} rightLeg, leftLeg;
		int  skirt[4][3];  // front, back, left, right; armour hangs on these; optional
		bool ok = false, legs = false;

		// Every bone that gets posed, by name.
		static std::vector<std::string> Names()
		{
			std::vector<std::string> r{ "NPC Spine [Spn0]", "NPC Spine1 [Spn1]", "NPC Spine2 [Spn2]", "NPC Neck [Neck]", "NPC Head [Head]", "WEAPON" };
			for (const char* n : { "NPC COM [COM ]", "NPC Pelvis [Pelv]", "NPC L Thigh [LThg]", "NPC L Calf [LClf]", "NPC L Foot [Lft ]", "NPC L Toe0 [LToe]", "NPC R Thigh [RThg]", "NPC R Calf [RClf]", "NPC R Foot [Rft ]", "NPC R Toe0 [RToe]" }) r.push_back(n);
			for (int k = 0; k < 4; ++k) {
				for (int j = 0; j < 3; ++j) r.push_back(Skirt(k, j));
			}
			for (const std::string c : { "L", "R" }) {
				for (const std::string n : { "Clavicle [#Clv]", "UpperArm [#Uar]", "Forearm [#Lar]", "Hand [#Hnd]", "UpperarmTwist1 [#Ut1]", "UpperarmTwist2 [#Ut2]", "ForearmTwist1 [#Lt1]", "ForearmTwist2 [#Lt2]" }) r.push_back(Side(c, n));
				for (int f = 0; f < 5; ++f) {
					for (int j = 0; j < 3; ++j) r.push_back(Finger(c, f, j));
				}
			}
			return r;
		}

		template <class Name>  // Name(i) -> const char*
		void Find(int count, Name name)
		{
			const auto at = [&](std::string_view n) {
				for (int i = 0; i < count; ++i) {
					if (const char* s = name(i); s && n == s) return i;
				}
				return -1;
			};
			spine[0] = at("NPC Spine [Spn0]"), spine[1] = at("NPC Spine1 [Spn1]"), spine[2] = at("NPC Spine2 [Spn2]");
			neck = at("NPC Neck [Neck]"), head = at("NPC Head [Head]"), weapon = at("WEAPON");
			if (weapon < 0) weapon = at("Weapon");
			ok = spine[0] >= 0 && spine[1] >= 0 && spine[2] >= 0 && neck >= 0 && head >= 0 && weapon >= 0;
			com = at("NPC COM [COM ]"), pelvis = at("NPC Pelvis [Pelv]");
			leftLeg = { at("NPC L Thigh [LThg]"), at("NPC L Calf [LClf]"), at("NPC L Foot [Lft ]"), at("NPC L Toe0 [LToe]") };
			rightLeg = { at("NPC R Thigh [RThg]"), at("NPC R Calf [RClf]"), at("NPC R Foot [Rft ]"), at("NPC R Toe0 [RToe]") };
			legs = com >= 0 && pelvis >= 0;
			for (const Leg* l : { &leftLeg, &rightLeg }) legs = legs && l->thigh >= 0 && l->calf >= 0 && l->foot >= 0;
			for (int k = 0; k < 4; ++k) {
				for (int j = 0; j < 3; ++j) skirt[k][j] = at(Skirt(k, j));
			}
			for (Arm* a : { &left, &right }) {
				const std::string c = a == &left ? "L" : "R";
				a->clavicle = at(Side(c, "Clavicle [#Clv]")), a->upper = at(Side(c, "UpperArm [#Uar]")), a->fore = at(Side(c, "Forearm [#Lar]")), a->hand = at(Side(c, "Hand [#Hnd]"));
				for (int k = 0; k < 2; ++k) {
					const std::string n = std::to_string(k + 1);
					a->upperTwist[k] = at(Side(c, "UpperarmTwist" + n + " [#Ut" + n + "]")), a->foreTwist[k] = at(Side(c, "ForearmTwist" + n + " [#Lt" + n + "]"));
				}
				for (int f = 0; f < 5; ++f) {
					for (int j = 0; j < 3; ++j) a->finger[f][j] = at(Finger(c, f, j));
				}
				ok = ok && a->clavicle >= 0 && a->upper >= 0 && a->fore >= 0 && a->hand >= 0;
			}
		}

	private:
		static std::string Side(const std::string& c, std::string n)
		{
			n.replace(n.find('#'), 1, c);
			return "NPC " + c + " " + n;
		}
		static std::string Skirt(int k, int j) { return std::string("Skirt") + "FBLR"[k] + "Bone0" + std::to_string(j + 1); }
		static std::string Finger(const std::string& c, int f, int j)
		{
			const auto id = std::to_string(f) + std::to_string(j);
			return "NPC " + c + " Finger" + id + " [" + c + "F" + id + "]";
		}
	};

	// Where a fist's grip lies in the hand bone, and which way a held handle points there (right hand).
	inline constexpr V3 kGrip{ 0.17f, -1.87f, 6.16f };

	class Body
	{
	public:
		Body(const Skeleton& a_s, std::vector<Xf>& a_local, Habit* a_habit = nullptr) : s(a_s), local(a_local), habit(a_habit) {}

		Xf Model(int i) const
		{
			Xf x = local[i];
			for (int p = s.parent[i]; p >= 0; p = s.parent[p]) x = local[p] * x;
			return x;
		}

		void Apply(Pose p)
		{
			if (p.weight <= 0.001f) return;
			const auto before = local;
			if (p.knee > 0 && s.legs) Kneel(p);

			// Whatever the game plays, looks at or leans to: it only has the legs and the hips. The back and the head start from standing
			// straight above the hips, turned half as far as they are, leaning a little with them; then lean and twist, a third at each vertebra.
			if (p.flat || p.aim) {
				const Q stand = Stand(p.follow);
				for (int b : s.spine) SetModelRotation(b, stand * Rest(b));
				for (int b : { s.neck, s.head }) local[b].r = s.rest[b].r;
			}
			const Q headWas = Model(s.head).r;
			if (!p.aim) for (int b : s.spine) local[b].r = Slerp(local[b].r, s.rest[b].r, p.still);
			const Q step = AxisAngle({ 0, 0, 1 }, -p.twist / 3) * AxisAngle({ 1, 0, 0 }, -p.pitch / 3) * AxisAngle({ 0, 1, 0 }, p.roll / 3);
			for (int b : s.spine) SetModelRotation(b, step * Model(b).r);
			const Q look = AxisAngle({ 0, 0, 1 }, -p.headYaw) * AxisAngle({ 1, 0, 0 }, -p.headPitch);
			const Q headTo = look * Slerp(headWas, Model(s.head).r, 0.2f);
			SetModelRotation(s.neck, Slerp(Model(s.neck).r, headTo * Inv(Model(s.head).r) * Model(s.neck).r, 0.45f));
			SetModelRotation(s.head, headTo);

			if (p.aim) p.aim(*this, p);
			V3 right = p.right, left = p.left, blade = Unit(p.blade), thumb = Unit(p.thumb);
			if (p.on > 0) {
				const Xf chest = Chest();
				const Q  turn = Slerp({}, chest.r, p.on);
				right = Lerp(right, chest.t + Rot(chest.r, p.rightOn), p.on), left = Lerp(left, chest.t + Rot(chest.r, p.leftOn), p.on);
				blade = Rot(turn, blade), thumb = Rot(turn, thumb);
			}
			const auto game = local;
			const Xf held{ kGrip, s.rest[s.weapon].r };
			const V3 along = Rot(held.r, { 0, 1, 0 });
			if (p.firm) {
				info[1] = Grasp(s.right, right, p.rightPalm, p.rightFingers, held.t, along, p.rightElbow, 1);
				info[0] = Grasp(s.left, left, p.leftPalm, p.leftFingers, { -held.t.x, held.t.y, held.t.z }, { -along.x, along.y, along.z }, p.leftElbow, -1);
			} else if (p.flat) {
				info[1] = Press(s.right, right, p.rightPalm, p.rightFingers, held.t, along, p.rightElbow, 1, p.dt);
				info[0] = Press(s.left, left, p.leftPalm, p.leftFingers, { -held.t.x, held.t.y, held.t.z }, { -along.x, along.y, along.z }, p.leftElbow, -1, p.dt);
			} else {
			info[1] = Hold(s.right, right, blade, held.t, along, p.rightElbow, 1);
			info[0] = Hold(s.left, left, thumb, { -held.t.x, held.t.y, held.t.z }, { -along.x, along.y, along.z }, p.leftElbow, 0);
			}
			local[s.weapon] = Inv(Model(s.parent[s.weapon])) * (Model(s.right.hand) * held);  // there may be helper nodes between
			Curl(s.right, p.rightFist, 1), Curl(s.left, p.leftFist, -1);
			for (const auto& [arm, part] : { std::pair{ &s.right, p.rightArm }, std::pair{ &s.left, p.leftArm } }) {
				const float w = p.flat && !p.firm ? part * p.weight : part;
				auto* mix = p.flat && habit ? &habit->arm[arm == &s.right] : nullptr;
				if (mix && (w >= 0.999f || w <= 0.001f)) mix->mixed = false;
				if (w >= 0.999f) continue;
				if (mix && w > 0.001f) {
					// The way from the game's arm to ours stays the same way round, even where the other becomes the shorter one.
					const int bone[8]{ arm->clavicle, arm->upper, arm->fore, arm->hand, arm->upperTwist[0], arm->upperTwist[1], arm->foreTwist[0], arm->foreTwist[1] };
					for (int k = 0; k < 8; ++k) {
						const int i = bone[k];
						if (i < 0) continue;
						Q q = Norm(Inv(game[i].r) * local[i].r);
						const Q& o = mix->apart[k];
						if (mix->mixed ? q.x * o.x + q.y * o.y + q.z * o.z + q.w * o.w < 0 : q.w < 0) q = { -q.x, -q.y, -q.z, -q.w };
						mix->apart[k] = q;
						const V3    v{ q.x, q.y, q.z };
						const float l = Len(v);
						local[i].r = l > 1e-5f ? Norm(game[i].r * AxisAngle(v * (1 / l), 2 * std::atan2(l, q.w) * w)) : game[i].r;
					}
					mix->mixed = true;
					for (const auto& f : arm->finger) for (int i : f) if (i >= 0) local[i].r = Slerp(game[i].r, local[i].r, w);
					if (arm == &s.right) local[s.weapon] = { Lerp(game[s.weapon].t, local[s.weapon].t, w), Slerp(game[s.weapon].r, local[s.weapon].r, w) };
					continue;
				}
				const auto back = [&](int i) { if (i >= 0) local[i].r = Slerp(game[i].r, local[i].r, w); };
				for (int i : { arm->clavicle, arm->upper, arm->fore, arm->hand, arm->upperTwist[0], arm->upperTwist[1], arm->foreTwist[0], arm->foreTwist[1] }) back(i);
				for (const auto& f : arm->finger) for (int i : f) back(i);
				if (arm == &s.right) local[s.weapon] = { Lerp(game[s.weapon].t, local[s.weapon].t, w), Slerp(game[s.weapon].r, local[s.weapon].r, w) };
			}

			if (p.weight < 0.999f) {
				const auto arms = local;
				for (std::size_t i = 0; i < local.size(); ++i) {
					local[i] = { Lerp(before[i].t, local[i].t, p.weight), Slerp(before[i].r, local[i].r, p.weight) };
				}
				if (p.flat) for (const auto* a : { &s.left, &s.right }) {
					for (int i : { a->clavicle, a->upper, a->fore, a->hand, a->upperTwist[0], a->upperTwist[1], a->foreTwist[0], a->foreTwist[1] }) if (i >= 0) local[i] = arms[i];
					for (const auto& f : a->finger) for (int i : f) if (i >= 0) local[i] = arms[i];
				}
			}
			if (!habit || !p.flat || p.firm) return;
			for (const auto* arm : { &s.left, &s.right }) {
				auto&   was = habit->arm[arm == &s.right];
				const Q to[3]{ Model(arm->upper).r, Model(arm->fore).r, Model(arm->hand).r };
				Slow(*arm, to, was.seen, was.shown, p.dt), was.shown = true;
			}
		}

		Frames Seen() const { return { Model(s.head), Chest(), Model(s.pelvis), { Model(s.left.upper).t, Model(s.right.upper).t } }; }

		// What turns a place on him at rest into where his chest takes it now.
		Xf Chest() const
		{
			Xf rest = s.rest[s.spine[2]];
			for (int p = s.parent[s.spine[2]]; p >= 0; p = s.parent[p]) rest = s.rest[p] * rest;
			return Model(s.spine[2]) * Inv(rest);
		}

		// For the tests, degrees and units; [0] left, [1] right.
		struct Info
		{
			float wrist = 0, turn = 0, socket = 0, miss = 0, swing = 0;
		} info[2];

	private:
		Q Rest(int i) const  // in the space of the whole body
		{
			Q q = s.rest[i].r;
			for (int p = s.parent[i]; p >= 0; p = s.parent[p]) q = s.rest[p].r * q;
			return q;
		}
		// How far the hips have turned from standing, for what's above them.
		Q Stand(float a_follow) const
		{
			if (s.pelvis < 0) return {};
			const Q     d = Norm(Model(s.pelvis).r * Inv(Rest(s.pelvis)));
			const float yaw = About(d, d.z);
			const Q     lean = Norm(d * Inv(AxisAngle({ 0, 0, 1 }, yaw)));
			const V3    v = lean.w < 0 ? V3{ -lean.x, -lean.y, -lean.z } : V3{ lean.x, lean.y, lean.z };
			return Slerp(AxisAngle(Unit(v, { 1, 0, 0 }), Give(2 * std::atan2(Len(v), std::abs(lean.w)), 0, Rad(14))) * AxisAngle({ 0, 0, 1 }, Give(yaw * 0.5f, 0, Rad(30))), d, a_follow);
		}
		// Down on the right knee, the left foot in front. The feet are put where they belong and the legs follow from that,
		// so it works at any height and whatever else plays.
		void Kneel(const Pose& p)
		{
			const float k = p.knee, on = Smooth(k / 0.2f);  // from the game's legs to ours in the first moment
			const auto  game = local;
			for (int i : { s.com, s.pelvis, s.leftLeg.thigh, s.leftLeg.calf, s.leftLeg.foot, s.leftLeg.toe, s.rightLeg.thigh, s.rightLeg.calf, s.rightLeg.foot, s.rightLeg.toe }) {
				if (i >= 0) local[i].r = s.rest[i].r;
			}
			local[s.com].t = s.rest[s.com].t;
			const Xf footL = Model(s.leftLeg.foot), footR = Model(s.rightLeg.foot);
			const float depth = std::clamp(p.depth, 28.0f, 46.0f);
			const V3 down{ 0, -SitBack(depth), -depth };
			// Where the feet are in the end: the right knee touches the ground, its foot lies behind on the toes.
			local[s.com].t = s.rest[s.com].t + down;
			const V3    hipL = Model(s.leftLeg.thigh).t, hipR = Model(s.rightLeg.thigh).t;
			const float la = Len(local[s.rightLeg.calf].t), lb = Len(local[s.rightLeg.foot].t), high = hipR.z - 5.0f;
			const V3    knee{ hipR.x + 2.0f, hipR.y + std::sqrt(std::max(0.0f, la * la - high * high)), 5.0f };
			const V3    toR{ hipR.x + 1.0f, knee.y - std::sqrt(lb * lb - 36.0f), 11.0f }, toL{ hipL.x - 4.5f, hipL.y + 17, footL.t.z };
			local[s.com].t = s.rest[s.com].t + down * k;
			const float stepL = Smooth(k / 0.65f), stepR = Smooth((k - 0.1f) / 0.9f);
			const V3    lift{ 0, 0, 5 };
			Leg(s.leftLeg, Lerp(footL.t, toL, stepL) + lift * std::sin(kPi * stepL), { -0.42f, 1, 0.35f }, AxisAngle({ 0, 0, 1 }, Rad(9) * stepL) * footL.r, 0);
			Leg(s.rightLeg, Lerp(footR.t, toR, stepR) + lift * (0.5f * std::sin(kPi * stepR)), { 0.10f, 1, 0.0f }, AxisAngle({ 1, 0, 0 }, Rad(-34) * stepR) * footR.r, Rad(34) * stepR);
			// What hangs from the belt goes along with the thighs.
			const auto  raised = [&](const Skeleton::Leg& l) { const V3 d = Unit(Model(l.calf).t - Model(l.thigh).t); return std::atan2(std::max(0.0f, d.y), std::max(0.05f, -d.z)); };
			const float left = raised(s.leftLeg), right = raised(s.rightLeg), by[4]{ std::max(left, right) * 0.80f, Rad(-14) * k, left * 0.55f, right * 0.55f };
			for (int q = 0; q < 4; ++q) {
				if (s.skirt[q][0] < 0) continue;
				for (int i : s.skirt[q]) {
					if (i >= 0) local[i].r = s.rest[i].r;
				}
				SetModelRotation(s.skirt[q][0], AxisAngle({ 1, 0, 0 }, by[q]) * Model(s.skirt[q][0]).r);
				// In front it lies over the thigh and hangs down past it.
				if (q == 0 && s.skirt[0][2] >= 0) SetModelRotation(s.skirt[0][2], AxisAngle({ 1, 0, 0 }, by[0] * -0.35f) * Model(s.skirt[0][2]).r);
			}
			if (on >= 1) return;
			for (std::size_t i = 0; i < local.size(); ++i) local[i] = { Lerp(game[i].t, local[i].t, on), Slerp(game[i].r, local[i].r, on) };
		}
		void Leg(const Skeleton::Leg& l, const V3& a_ankle, const V3& a_knee, const Q& a_foot, float a_toe)
		{
			const V3    H = Model(l.thigh).t, to = a_ankle - H, n = Unit(to), bend = Unit(a_knee - n * Dot(a_knee, n), { 0, 1, 0 });
			const float la = Len(local[l.calf].t), lb = Len(local[l.foot].t), d = std::clamp(Len(to), std::abs(la - lb) + 1.0f, (la + lb) * 0.998f);
			const float c = std::clamp((la * la + d * d - lb * lb) / (2 * la * d), -1.0f, 1.0f);
			const V3    knee = H + n * (la * c) + bend * (la * std::sqrt(1 - c * c)), x = Unit(Cross(n, bend));
			const auto  aim = [&](int i, int next, const V3& a_way) {  // from standing: along the leg, the knee's hinge about x
				const Xf    was = Model(i);
				const V3    z0 = Unit(Rot(was.r, local[next].t)), side = Unit(Cross(z0, Rot(i == l.thigh ? Q{} : bent, V3{ 0, 1, 0 })), { 1, 0, 0 });
				const Q     from = ToQ({ side, Cross(z0, side), z0 }), want = ToQ({ x, Cross(a_way, x), a_way });
				SetModelRotation(i, want * Inv(from) * was.r);
				return want * Inv(from);
			};
			bent = {};
			bent = aim(l.thigh, l.calf, Unit(knee - H));
			aim(l.calf, l.foot, Unit(H + n * d - knee));
			SetModelRotation(l.foot, a_foot);
			if (l.toe >= 0 && a_toe != 0) SetModelRotation(l.toe, AxisAngle({ 1, 0, 0 }, a_toe) * Model(l.toe).r);
		}
		Q bent;  // how far the thigh turned from standing

		void SetModelRotation(int i, const Q& a_r)
		{
			const int p = s.parent[i];
			local[i].r = Norm(p >= 0 ? Inv(Model(p).r) * a_r : a_r);
		}
		static float About(const Q& q, float a_part)  // the turn in q about the axis a_part belongs to
		{
			float t = 2.0f * std::atan2(a_part, q.w);
			return t > kPi ? t - 2 * kPi : t < -kPi ? t + 2 * kPi : t;
		}
		static float Past(float x, float limit, float scale)
		{
			const float d = std::max(0.0f, std::abs(x) - limit) / scale;
			return d * d;
		}

		// Puts the fist's grip on a_point with what it holds along a_axis. The hand may turn about that axis, the elbow
		// round the line from shoulder to wrist: both go where a real arm would be most comfortable.
		Info Hold(const Skeleton::Arm& a, const V3& a_point, const V3& a_axis, const V3& a_grip, const V3& a_along, const V3& a_pole, int a_which)
		{
			local[a.clavicle].r = s.rest[a.clavicle].r;
			const float la = Len(local[a.fore].t), lb = Len(local[a.hand].t);
			const float reach = la + lb;
			{  // The shoulder itself goes along: forward for a far reach, up for a high one.
				const V3    C = Model(a.clavicle).t, S = Model(a.upper).t, to = a_point - S;
				const float far_ = Smooth((Len(to) / (reach + 6) - 0.55f) / 0.45f), up = std::clamp(Unit(to).z + 0.35f, 0.0f, 1.2f);
				const V3    arm = S - C, shift = Unit(to) * (Len(arm) * 0.34f * far_) + V3{ 0, 0, Len(arm) * 0.30f * up };
				SetModelRotation(a.clavicle, FromTo(arm, arm + shift) * Model(a.clavicle).r);
			}
			const V3 S = Model(a.upper).t, low = Model(s.spine[0]).t, high = Model(s.neck).t;
			const Q  handRest = s.rest[a.hand].r, sleeve = Inv(s.rest[a.upper].r) * Inv(Model(s.parent[a.upper]).r);
			struct Try
			{
				V3    E, x, n;
				Q     fore, hand;
				float bent, turn, wrong, socket;
			};
			const auto attempt = [&](const V3& W, const V3& pole, float phi) {
				Try         t;
				const float d = std::clamp(Len(W - S), 0.30f * reach, 0.975f * reach);
				t.n = Unit(W - S);
				const V3    bend0 = Unit(pole - t.n * Dot(pole, t.n), { 0, 0, -1 }), bend = Rot(AxisAngle(t.n, phi), bend0);
				const float c = std::clamp((la * la + d * d - lb * lb) / (2 * la * d), -1.0f, 1.0f);
				t.E = S + t.n * (la * c) + bend * (la * std::sqrt(1 - c * c));
				t.x = Unit(Cross(t.n, bend));  // the elbow is a hinge about this
				const V3 f = Unit(S + t.n * d - t.E);
				t.fore = ToQ({ t.x, Cross(f, t.x), f });
				// From the hand at ease: turn the forearm, then bend the wrist, until what it holds points as asked. Neither goes
				// further than is comfortable, and near a flip both give way again, so that nothing jumps.
				const auto ease = [](float x, float limit) {
					const float m = std::abs(x), k = m < limit ? m : limit * (1 - Smooth((m - limit * 1.4f) / (kPi - limit * 1.4f)));
					return x < 0 ? -k : k;
				};
				const Q  calm = t.fore * handRest;
				const V3 n = Rot(calm, a_along), n1 = n - f * Dot(n, f), a1 = a_axis - f * Dot(a_axis, f);
				const float want = std::atan2(Dot(f, Cross(n1, a1)), Dot(n1, a1)) * Smooth(Len(a1) / 0.45f);
				t.turn = ease(want, Rad(75));
				const Q  h = AxisAngle(f, t.turn) * calm;
				const V3 now = Rot(h, a_along), over = Cross(now, a_axis);
				const float left = std::acos(std::clamp(Dot(now, a_axis), -1.0f, 1.0f));
				t.hand = AxisAngle(Unit(over, t.x), ease(left, Rad(38))) * h;
				t.bent = std::acos(std::clamp(Dot(Rot(t.hand, { 0, 0, 1 }), f), -1.0f, 1.0f));
				t.wrong = std::abs(want) + left;
				const V3 z = Unit(t.E - S);
				const Q  upper = sleeve * ToQ({ t.x, Cross(z, t.x), z });
				t.socket = About(upper, upper.z);
				return t;
			};
			auto*      was = habit ? &habit->arm[a_which] : nullptr;
			const bool known = was && was->known;
			const auto cost = [&](const Try& t, const V3& W, float phi) {
				const V3    body = high - low, mid = (t.E + W) * 0.5f;
				const auto  inside = [&](const V3& p, float r) {
					const V3 q = low + body * std::clamp(Dot(p - low, body) / Dot(body, body), 0.0f, 1.0f);
					return std::max(0.0f, r - Len(p - q)) / 5;
				};
				const float e = inside(t.E, 19), m = inside(mid, 16), high_ = std::max(0.0f, t.E.z - S.z + 3) / 7;
				const float moved = known ? (phi - was->swing) / Rad(16) : 0;
				return moved * moved + 0.5f * phi * phi / (Rad(45) * Rad(45)) + std::min(6.0f, Past(t.wrong, Rad(55), Rad(30))) + Past(t.bent, Rad(20), Rad(20)) + std::min(9.0f, Past(t.socket, Rad(55), Rad(18))) + e * e + m * m + high_ * high_;
			};
			Q     hand = known ? was->hand : FromTo(a_along, a_axis);
			float phi = 0;
			Try   t;
			for (int pass = 0; pass < 12; ++pass) {
				const V3 W = a_point - Rot(hand, a_grip);
				float    sum = 0, best = 1e9f, c[21];
				for (int k = 0; k < 21; ++k) {
					const float f = Rad((k - 10) * 9.0f);
					c[k] = cost(attempt(W, a_pole, f), W, f), best = std::min(best, c[k]);
				}
				float mean = 0;  // a weighted mean and not the best one, so that it never jumps
				for (int k = 0; k < 21; ++k) {
					const float w = std::exp(-2.0f * (c[k] - best));
					sum += w, mean += w * Rad((k - 10) * 9.0f);
				}
				phi = mean / sum;
				t = attempt(W, a_pole, phi);
				hand = pass < 4 ? t.hand : Slerp(hand, t.hand, 0.5f);
			}
			const V3 W = a_point - Rot(hand, a_grip);
			t = attempt(W, a_pole, phi);
			if (was) *was = { hand, phi, true };

			const V3 z = Unit(t.E - S);
			SetModelRotation(a.upper, ToQ({ t.x, Cross(z, t.x), z }));
			SetModelRotation(a.fore, t.fore);
			SetModelRotation(a.hand, t.hand);
			// Skin near the shoulder stays with the shoulder, skin near the wrist goes with the hand.
			const Q     turned = Inv(s.rest[a.upper].r) * local[a.upper].r;
			const float socket = About(turned, turned.z);
			const auto  twist = [&](int i, const V3& axis, float by) {
				if (i >= 0) local[i].r = Norm(AxisAngle(axis, by) * s.rest[i].r);
			};
			twist(a.upperTwist[0], { 0, 0, 1 }, socket * -0.70f), twist(a.upperTwist[1], { 1, 0, 0 }, socket * 0.45f);
			twist(a.foreTwist[0], { 0, 0, 1 }, t.turn * 0.40f), twist(a.foreTwist[1], { 0, 0, 1 }, t.turn * 0.75f);
			const float deg = 180 / kPi;
			return { t.bent * deg, t.turn * deg, socket * deg, Len(Model(a.hand).t + Rot(Model(a.hand).r, a_grip) - a_point), phi * deg };
		}

		// Exactly so far, and from there on ever less.
		static float Give(float x, float free, float more)
		{
			const float a = std::abs(x), k = a <= free ? a : free + more * std::tanh((a - free) / more);
			return x < 0 ? -k : k;
		}
		// A hand that holds something lies on it as it is told, and stays so; elbow, forearm and wrist follow from that.
		Info Grasp(const Skeleton::Arm& a, const V3& a_point, const V3& a_palm, const V3& a_fingers, const V3& a_grip, const V3& a_along, const V3& a_pole, float a_side)
		{
			local[a.clavicle].r = s.rest[a.clavicle].r;
			const float la = Len(local[a.fore].t), lb = Len(local[a.hand].t), reach = la + lb;
			{
				const V3    C = Model(a.clavicle).t, S = Model(a.upper).t, to = a_point - S, arm = S - C;
				const float far_ = Smooth((Len(to) / (reach + 6) - 0.55f) / 0.45f), up = std::clamp(Unit(to).z + 0.35f, 0.0f, 1.2f) * Smooth((Len(to) / reach - 0.35f) / 0.30f);  // not into a hand that's close already
				SetModelRotation(a.clavicle, FromTo(arm, arm + Unit(to) * (Len(arm) * 0.34f * far_) + V3{ 0, 0, Len(arm) * 0.30f * up }) * Model(a.clavicle).r);
			}
			const V3 S = Model(a.upper).t, palm = Unit(a_palm), fingers = Unit(a_fingers - palm * Dot(a_fingers, palm));
			const V3 side0 = Unit(Cross(a_along, { 0, 0, 1 }));
			const V3 thumb = Unit(Cross(fingers, palm)) * a_side, side = Unit(Cross(thumb, fingers));
			const Q  want = ToQ({ side, Cross(fingers, side), fingers }) * Inv(ToQ({ side0, Cross(V3{ 0, 0, 1 }, side0), { 0, 0, 1 } }));
			auto*    was = habit ? &habit->arm[a_side > 0] : nullptr;
			Q        hand = want, fore;
			V3       E, x;
			float    turn = 0, bent = 0, need = 0;
			for (int pass = 0; pass < 8; ++pass) {
				const V3    W = a_point - Rot(hand, a_grip), n = Unit(W - S), bend = Unit(a_pole - n * Dot(a_pole, n), { 0, 0, -1 });
				const float d = std::clamp(Len(W - S), 0.24f * reach, 0.985f * reach), c = std::clamp((la * la + d * d - lb * lb) / (2 * la * d), -1.0f, 1.0f);
				E = S + n * (la * c) + bend * (la * std::sqrt(1 - c * c)), x = Unit(Cross(n, bend));
				const V3 f = Unit(S + n * d - E);
				fore = ToQ({ x, Cross(f, x), f });
				// The forearm turns, then the wrist bends; what neither can do stays undone.
				const Q calm = fore * s.rest[a.hand].r, rel = Norm(want * Inv(calm));
				need = About(rel, Dot({ rel.x, rel.y, rel.z }, f));
				if (was && was->laid) {
					const float on = need + 2 * kPi * std::round((was->need - need) / (2 * kPi));
					if (std::abs(on) < Rad(230)) need = on;
				}
				const Q  bend_ = Norm(rel * Inv(AxisAngle(f, need)));
				const V3 v = bend_.w < 0 ? V3{ -bend_.x, -bend_.y, -bend_.z } : V3{ bend_.x, bend_.y, bend_.z };
				bent = Give(2 * std::atan2(Len(v), std::abs(bend_.w)), kWrist, Rad(20)), turn = Give(need, kTurn, Rad(25));
				const Q to = Norm(AxisAngle(Unit(v, x), bent) * AxisAngle(f, turn) * calm);
				hand = pass < 2 ? to : Slerp(hand, to, 0.6f);
			}
			const V3 z = Unit(E - S);
			SetModelRotation(a.upper, ToQ({ x, Cross(z, x), z }));
			SetModelRotation(a.fore, fore);
			SetModelRotation(a.hand, hand);
			if (was) was->need = need, was->laid = true;
			const Q     turned = Inv(s.rest[a.upper].r) * local[a.upper].r;
			const float socket = About(turned, turned.z);
			const auto  twist = [&](int i, const V3& axis, float by) {
				if (i >= 0) local[i].r = Norm(AxisAngle(axis, by) * s.rest[i].r);
			};
			twist(a.upperTwist[0], { 0, 0, 1 }, socket * -0.70f), twist(a.upperTwist[1], { 1, 0, 0 }, socket * 0.45f);
			twist(a.foreTwist[0], { 0, 0, 1 }, turn * 0.40f), twist(a.foreTwist[1], { 0, 0, 1 }, turn * 0.75f);
			const float deg = 180 / kPi;
			return { bent * deg, need * deg, socket * deg, Len(Model(a.hand).t + Rot(Model(a.hand).r, a_grip) - a_point), 0 };
		}

		// Whatever is asked of it, no part of an arm turns faster than an arm can. Asked for the impossible, a hand
		// comes off its place for a moment; it never flips over.
		void Slow(const Skeleton::Arm& a, const Q (&a_to)[3], Q (&a_was)[3], bool a_known, float a_dt)
		{
			const Q     chest = Model(s.spine[2]).r;
			const int   part[3]{ a.upper, a.fore, a.hand };
			const float most = kFast * std::clamp(a_dt, 0.002f, 0.1f);
			for (int k = 0; k < 3; ++k) {
				Q now = Norm(Inv(chest) * a_to[k]);
				if (a_known) {
					const Q&    from = a_was[k];
					const float by = 2 * std::acos(std::min(1.0f, std::abs(from.x * now.x + from.y * now.y + from.z * now.z + from.w * now.w)));
					if (by > most) now = Norm(Slerp(from, now, most / by));
				}
				a_was[k] = now;
				SetModelRotation(part[k], chest * now);
			}
		}

		// A palm flat on something. Everything follows directly from where it is, so a small change never makes a big one.
		Info Press(const Skeleton::Arm& a, const V3& a_point, const V3& a_palm, const V3& a_fingers, const V3& a_grip, const V3& a_along, const V3& a_pole, float a_side, float a_dt)
		{
			local[a.clavicle].r = s.rest[a.clavicle].r;
			const float la = Len(local[a.fore].t), lb = Len(local[a.hand].t), reach = la + lb;
			{
				const V3    C = Model(a.clavicle).t, S = Model(a.upper).t, to = a_point - S, arm = S - C;
				const float far_ = Smooth((Len(to) / (reach + 6) - 0.55f) / 0.45f), up = std::clamp(Unit(to).z + 0.35f, 0.0f, 1.2f);
				SetModelRotation(a.clavicle, FromTo(arm, arm + Unit(to) * (Len(arm) * 0.34f * far_) + V3{ 0, 0, Len(arm) * 0.30f * up }) * Model(a.clavicle).r);
			}
			const V3 S = Model(a.upper).t, palm = Unit(a_palm);
			const Q  handRest = s.rest[a.hand].r;
			const V3 side0 = Unit(Cross(a_along, { 0, 0, 1 }));
			const Q  own = Inv(ToQ({ side0, Cross(V3{ 0, 0, 1 }, side0), { 0, 0, 1 } }));
			const auto flat = [&](const V3& v) { return v - palm * Dot(v, palm); };
			Q     hand, fore;
			V3    E, x, W = a_point - Unit(a_fingers) * a_grip.z;
			float turn = 0, bent = 0, turned_ = 0;
			auto*       was = habit ? &habit->arm[a_side > 0] : nullptr;
			const bool  known = was && was->laid;
			const float swing = kSwing * std::clamp(a_dt, 0.002f, 0.1f);
			V3          way;
			for (int pass = 0; pass < 14; ++pass) {
				const V3    n = Unit(W - S), like = Unit(a_pole - n * Dot(a_pole, n), { 0, 0, -1 });
				V3          bend = like;
				if (known) {  // round from where it was, no faster than an elbow goes
					const V3    from = Unit(was->bend - n * Dot(was->bend, n), like);
					const float by = std::atan2(Dot(n, Cross(from, like)), Dot(from, like));
					bend = Rot(AxisAngle(n, std::clamp(by, -swing, swing)), from);
				}
				way = bend;
				const float d = std::clamp(Len(W - S), 0.24f * reach, 0.985f * reach), c = std::clamp((la * la + d * d - lb * lb) / (2 * la * d), -1.0f, 1.0f);
				E = S + n * (la * c) + bend * (la * std::sqrt(1 - c * c)), x = Unit(Cross(n, bend));
				const V3 f = Unit(S + n * d - E);
				fore = ToQ({ x, Cross(f, x), f });
				// The fingers go on where the forearm points, along the surface; the wrist gives up to about 50 degrees for it.
				const V3    want = Unit(flat(f) + flat(Unit(a_fingers)) * 0.6f, f);
				const float off = std::acos(std::clamp(Dot(f, want), -1.0f, 1.0f)), most = Rad(50) * std::tanh(off / Rad(50));
				const V3    fingers = Rot(AxisAngle(Unit(Cross(f, want), x), most), f), thumb = Unit(Cross(fingers, palm)) * a_side;
				const V3    side = Unit(Cross(thumb, fingers));
				hand = ToQ({ side, Cross(fingers, side), fingers }) * own;
				// What the forearm would have to turn for that; more than it can stays undone.
				const Q     on_ = FromTo(f, fingers), calm = on_ * fore * handRest, rel = Norm(hand * Inv(calm));
				float       need = About(rel, Dot({ rel.x, rel.y, rel.z }, fingers));
				if (known) {  // past the back of the hand it's the same way round as before, not the other
					const float on = need + 2 * kPi * std::round((was->need - need) / (2 * kPi));
					if (std::abs(on) < Rad(230)) need = on;
				}
				turned_ = need;
				turn = Rad(100) * std::tanh(need / Rad(100)), bent = most;
				hand = Norm(AxisAngle(fingers, turn) * calm);
				const V3 to = a_point - Rot(hand, a_grip);
				W = pass < 2 ? to : Lerp(W, to, 0.6f);
			}
			const V3 z = Unit(E - S);
			SetModelRotation(a.upper, ToQ({ x, Cross(z, x), z }));
			SetModelRotation(a.fore, fore);
			SetModelRotation(a.hand, hand);
			if (was) {
				const Q to[3]{ Model(a.upper).r, fore, hand };
				Slow(a, to, was->lay, known, a_dt);
				was->bend = way, was->need = turned_, was->laid = true;
			}
			const Q     turned = Inv(s.rest[a.upper].r) * local[a.upper].r;
			const float socket = About(turned, turned.z);
			const auto  twist = [&](int i, const V3& axis, float by) {
				if (i >= 0) local[i].r = Norm(AxisAngle(axis, by) * s.rest[i].r);
			};
			twist(a.upperTwist[0], { 0, 0, 1 }, socket * -0.70f), twist(a.upperTwist[1], { 1, 0, 0 }, socket * 0.45f);
			twist(a.foreTwist[0], { 0, 0, 1 }, turn * 0.40f), twist(a.foreTwist[1], { 0, 0, 1 }, turn * 0.75f);
			const float deg = 180 / kPi;
			return { bent * deg, turn * deg, socket * deg, Len(Model(a.hand).t + Rot(Model(a.hand).r, a_grip) - a_point), 0 };
		}

		void Curl(const Skeleton::Arm& a, float a_fist, float a_side)
		{
			//                          at the knuckles, middle, tip (degrees): open but relaxed, then closed round a handle
			constexpr float kOpen[3]{ 6, 8, 5 }, kClosed[3]{ 52, 78, 50 };
			for (int f = 0; f < 5; ++f) {
				for (int j = 0; j < 3; ++j) {
					const int i = a.finger[f][j];
					if (i < 0) continue;
					Q q;
					if (f == 0) {  // the thumb lies across the fingers
						q = j == 0 ? AxisAngle({ 0, 1, 0 }, Rad(-16 * a_fist * a_side)) * AxisAngle({ 1, 0, 0 }, Rad(26 * a_fist)) : AxisAngle({ 1, 0, 0 }, Rad((j == 1 ? 24 : 36) * a_fist));
					} else {
						q = AxisAngle({ 1, 0, 0 }, Rad(kOpen[j] + (kClosed[j] + (j == 0 ? 4.0f * f : 0.0f) - kOpen[j]) * a_fist));
					}
					local[i].r = Norm(q * s.rest[i].r);
				}
			}
		}

		static inline float kWrist = Rad(58), kTurn = Rad(85);
		static inline float kSwing = Rad(700), kFast = Rad(1000);  // a second

		const Skeleton&  s;
		std::vector<Xf>& local;
		Habit*           habit;
	};
}
