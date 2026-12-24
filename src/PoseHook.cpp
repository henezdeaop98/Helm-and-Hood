#include "PoseHook.h"

#include "Convert.h"
#include "Settings.h"

#include <unordered_set>

namespace PoseHook
{
	namespace
	{
		struct Bone
		{
			RE::NiPointer<RE::NiAVObject> node;
			bool                          known = false, touched = false, ours = false;  // known: looked for by name; touched: ours to move
			RE::NiTransform               base, wrote;  // the game's, and what we put there
		};

		std::mutex        lock;
		fx::Pose          pose;
		fx::Habit         habit;  // how the arms lay when this pose was set
		fx::Habit         next;
		bool              fresh = false;  // a new pose since the last time it was applied
		RE::NiAVObject*   body = nullptr;
		std::vector<Bone> bones;
		fx::Skeleton      s;
		int               count[3]{};
		std::size_t       most = 0;  // bones left to the physics, at most
		std::vector<RE::BSFixedString>  names;     // of all the bones that animations move
		std::unordered_set<const char*> animated;  // the same: equal names share their text
		void (*after)() = nullptr;
		void (*frame)() = nullptr;

		bool Same(const RE::NiTransform& a, const RE::NiTransform& b)
		{
			return std::memcmp(&a.rotate, &b.rotate, sizeof(a.rotate)) == 0 && a.translate == b.translate;
		}

		// Every bone at rest, from the animation skeleton itself: whatever the game plays now must not matter.
		void ReadRest()
		{
			RE::BSTSmartPointer<RE::BSAnimationGraphManager> manager;
			if (!RE::PlayerCharacter::GetSingleton()->GetAnimationGraphManager(manager) || !manager || manager->graphs.empty() || !manager->graphs[0]) {
				return;
			}
			const auto& setup = manager->graphs[0]->characterInstance.setup;
			const auto* skeleton = setup ? setup->animationSkeleton.get() : nullptr;
			if (!skeleton) {
				return;
			}
			names.clear(), animated.clear();
			for (int i = 0; i < skeleton->bones.size(); ++i) {
				if (const char* name = skeleton->bones[i].name.c_str()) animated.insert(names.emplace_back(name).c_str());
			}
			int found = 0, wanted = 0;
			for (std::size_t b = 0; b < bones.size(); ++b) {
				if (!bones[b].known) continue;
				++wanted;
				for (int i = 0; i < skeleton->bones.size() && i < skeleton->referencePose.size(); ++i) {
					const char* name = skeleton->bones[i].name.c_str();
					if (name && _stricmp(bones[b].node->name.c_str(), name) == 0) {
						alignas(16) float q[4];
						_mm_store_ps(q, skeleton->referencePose[i].rotation.vec.quad);
						s.rest[b].r = fx::Norm({ q[0], q[1], q[2], q[3] });
						if (static_cast<int>(b) == s.com) {
							_mm_store_ps(q, skeleton->referencePose[i].translation.quad);
							s.rest[b].t = { q[0], q[1], q[2] };
						}
						++found;
						break;
					}
				}
			}
			logger::info("{} of {} bones known at rest", found, wanted);
		}

		// Hair, cloaks and such: physics (HDT-SMP) writes only where they are in the world. Working that out anew
		// from their parents, as an update does, would put them back to rest in every frame we pose him.
		struct Placed
		{
			RE::NiAVObject* node;
			RE::NiTransform world, before;
			bool            kept;  // put there by somebody else; if not, it hangs on such a one
		};
		bool Follows(const RE::NiAVObject* n)
		{
			const auto w = n->parent->world * n->local;
			if (w.translate.GetSquaredDistance(n->world.translate) > 0.1f * 0.1f) return false;
			for (int i = 0; i < 3; ++i) for (int k = 0; k < 3; ++k) if (std::abs(w.rotate.entry[i][k] - n->world.rotate.entry[i][k]) > 0.01f) return false;
			return true;
		}
		void Find(RE::NiAVObject* a_node, bool a_late, bool a_below, std::vector<Placed>& a_all)
		{
			auto* node = a_node->AsNode();
			if (!node) return;
			for (auto& child : node->GetChildren()) {
				if (!child) continue;
				// Just animated and not worked out yet, the animated ones don't follow either.
				const bool kept = child->AsNode() && !(a_late && animated.contains(child->name.c_str())) && !Follows(child.get());
				if (kept || a_below) a_all.push_back({ child.get(), child->world, child->previousWorld, kept });
				Find(child.get(), a_late, kept || a_below, a_all);
			}
		}

		// The bones we move and everything between them and the root, parents first.
		void Collect(RE::NiAVObject* a_root)
		{
			body = a_root;
			bones.clear();
			s = {};
			const auto add = [&](auto&& self, RE::NiAVObject* n) -> int {
				if (!n || n == a_root) {
					return -1;
				}
				for (std::size_t i = 0; i < bones.size(); ++i) {
					if (bones[i].node.get() == n) return static_cast<int>(i);
				}
				const int parent = self(self, n->parent);
				bones.push_back({ RE::NiPointer<RE::NiAVObject>(n) });
				s.parent.push_back(parent);
				s.rest.push_back(ToXf(n->local));
				return static_cast<int>(bones.size()) - 1;
			};
			const auto find = [&](const std::string& a_name) {
				if (auto* n = a_root->GetObjectByName(RE::BSFixedString(a_name.c_str()))) {
					auto& b = bones[add(add, n)];
					b.known = true;
					// Legs, hips and skirt stay the game's own.
					b.touched = std::ranges::none_of(std::array{ "Thigh"sv, "Calf"sv, "Foot"sv, "Toe"sv, "COM"sv, "Pelvis"sv, "Skirt"sv }, [&](auto x) { return a_name.find(x) != a_name.npos; });
				} else {
					logger::info("bone missing: {}", a_name);
				}
			};
			for (const auto& n : fx::Skeleton::Names()) find(n);
			s.Find(static_cast<int>(bones.size()), [&](int i) { return bones[i].node->name.c_str(); });
			if (s.ok) {
				ReadRest();
			}
			logger::info("player skeleton: {} bones in use, {}", bones.size(), s.ok && s.pelvis >= 0 ? "usable" : "NOT USABLE, poses are off");
		}
	}

	void Set(const fx::Pose& a_pose)
	{
		std::scoped_lock l(lock);
		if (a_pose.weight <= 0.001f && pose.weight > 0.001f) {
			if (Settings::Get().debugLog) logger::info("posed: {} after animation, {} after the update, {} at the camera; up to {} bones left to the physics", count[0], count[1], count[2], most);
			count[0] = count[1] = count[2] = 0, most = 0;
		}
		habit = a_pose.weight > 0.001f ? next : fx::Habit{};
		next = habit;
		pose = a_pose;
		fresh = true;
	}

	void Apply(Point a_point)
	{
		{
			std::scoped_lock l(lock);
			auto*            root = RE::PlayerCharacter::GetSingleton()->Get3D(false);
			const bool       on = pose.weight > 0.001f;
			if (!root) {
				bones.clear(), body = nullptr;
				return;
			}
			if (root != body) {
				if (!on) return;
				Collect(root);
			}
			if (!s.ok) {
				return;
			}
			bool intact = true, any = false;
			for (auto& b : bones) {
				if (!b.touched) continue;
				if (b.ours && Same(b.node->local, b.wrote)) {
					any = true;
				} else {
					b.base = b.node->local, b.ours = false, intact = false;
				}
			}
			if ((intact && !fresh) || (!on && !any)) {
				return;
			}
			fresh = false;
			++count[static_cast<int>(a_point)];
			std::vector<fx::Xf> local(bones.size());
			for (std::size_t i = 0; i < bones.size(); ++i) {
				local[i] = ToXf(bones[i].touched ? bones[i].base : bones[i].node->local);
			}
			if (on) {
				next = habit;  // the same start however often a frame is posed
				fx::Body(s, local, &next).Apply(pose);
			}
			const auto          top = bones[s.spine[0]].node;
			std::vector<Placed> placed;
			const bool          late = std::ranges::any_of(bones, [&](const Bone& b) { return b.touched && b.node->parent && !Follows(b.node.get()); });
			Find(top.get(), late, false, placed);
			for (std::size_t i = 0; i < bones.size(); ++i) {
				auto& b = bones[i];
				if (!b.touched) continue;
				b.node->local = on ? ToNi(local[i], b.base.scale) : b.base;
				if (on && static_cast<int>(i) != s.weapon) {
					b.node->local.translate = b.base.translate;
				}
				b.wrote = b.node->local, b.ours = on;
			}
			RE::NiUpdateData d{};
			d.flags.set(RE::NiUpdateData::Flag::kDirty);
			top->Update(d);
			std::size_t kept = 0;
			for (auto& p : placed) {  // parents first
				if (p.kept) p.node->world = p.world, p.node->previousWorld = p.before, ++kept;
				else p.node->world = p.node->parent->world * p.node->local;
			}
			most = std::max(most, kept);
		}
		if (after) {
			after();
		}
	}

	bool Ready()
	{
		std::scoped_lock l(lock);
		auto*            root = RE::PlayerCharacter::GetSingleton()->Get3D(false);
		if (root && root != body) Collect(root);
		return root && s.ok && s.pelvis >= 0;
	}

	bool Where(fx::Frames& a_out, RE::NiTransform& a_root, float& a_head)
	{
		if (!Ready()) return false;
		std::scoped_lock l(lock);
		a_root = body->world;
		const auto in = a_root.Invert();
		const auto now = [&](int i) { return ToXf(in * bones[i].node->world); };
		fx::Xf     rest = s.rest[s.spine[2]];
		for (int p = s.parent[s.spine[2]]; p >= 0; p = s.parent[p]) rest = s.rest[p] * rest;
		a_out = { now(s.head), now(s.spine[2]) * Inv(rest), now(s.pelvis) };
		a_head = bones[s.head].node->world.scale / std::max(0.01f, a_root.scale);
		return true;
	}

	std::map<std::string, fx::Xf> Rest(bool a_whole)
	{
		std::map<std::string, fx::Xf> all;
		if (!Ready()) return all;
		std::scoped_lock l(lock);
		const auto       model = [&](int i) {
			fx::Xf x = s.rest[i];
			for (int p = s.parent[i]; p >= 0; p = s.parent[p]) x = s.rest[p] * x;
			return x;
		};
		const fx::Xf in = a_whole ? fx::Xf{} : Inv(model(s.pelvis));
		for (std::size_t i = 0; i < bones.size(); ++i) all[bones[i].node->name.c_str()] = in * model(static_cast<int>(i));
		return all;
	}

	std::map<std::string, RE::NiPointer<RE::NiAVObject>> Nodes()
	{
		std::map<std::string, RE::NiPointer<RE::NiAVObject>> all;
		if (!Ready()) return all;
		std::scoped_lock l(lock);
		for (const auto& b : bones) all[b.node->name.c_str()] = b.node;
		return all;
	}

	namespace
	{
		struct AnimationHook
		{
			static void Thunk(RE::PlayerCharacter* a_player, float a_delta)
			{
				func(a_player, a_delta);
				Apply(Point::kAnimation);
			}
			static inline REL::Relocation<decltype(Thunk)> func;
		};
		struct CameraHook
		{
			static void Thunk(RE::ThirdPersonState* a_state, RE::BSTSmartPointer<RE::TESCameraState>& a_next)
			{
				Apply(Point::kCamera);
				if (frame) frame();
				func(a_state, a_next);
			}
			static inline REL::Relocation<decltype(Thunk)> func;
		};
		// On horseback and in first person other cameras are at work.
		template <int N>
		struct OtherCameraHook
		{
			static void Thunk(RE::TESCameraState* a_state, RE::BSTSmartPointer<RE::TESCameraState>& a_next)
			{
				if (frame) frame();
				func(a_state, a_next);
			}
			static inline REL::Relocation<decltype(Thunk)> func;
		};
	}

	void Install(void (*a_after)(), void (*a_frame)())
	{
		after = a_after, frame = a_frame;
		REL::Relocation<std::uintptr_t> player{ RE::VTABLE_PlayerCharacter[0] };
		AnimationHook::func = player.write_vfunc(0x7D, AnimationHook::Thunk);
		REL::Relocation<std::uintptr_t> camera{ RE::VTABLE_ThirdPersonState[0] };
		CameraHook::func = camera.write_vfunc(0x3, CameraHook::Thunk);
		REL::Relocation<std::uintptr_t> horse{ RE::VTABLE_HorseCameraState[0] };
		OtherCameraHook<0>::func = horse.write_vfunc(0x3, OtherCameraHook<0>::Thunk);
		REL::Relocation<std::uintptr_t> first{ RE::VTABLE_FirstPersonState[0] };
		OtherCameraHook<1>::func = first.write_vfunc(0x3, OtherCameraHook<1>::Thunk);
	}
}
