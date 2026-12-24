#include "Rig.h"

#include "Mesh.h"
#include "PoseHook.h"

using namespace fx;

using namespace mesh;

bool Rig::Worn(const RE::TESForm* a_helmet) { return !WornMeshes(a_helmet).empty(); }

bool Rig::Adopt(const std::vector<RE::BSGeometry*>& a_meshes, bool a_copy)
{
	node.reset(RE::NiNode::Create(0));
	if (!node) return false;
	node->name = "NGSHelmet";
	std::vector<V3> points;
	for (auto* from : a_meshes) {
		auto* worn = SkinOf(from);
		if (!worn || from->GetAppCulled()) continue;
		const int head = HeadOf(*worn);
		if (head < 0) {
			logger::warn("'{}' doesn't hang on the head", from->name.c_str());
			continue;
		}
		RE::NiPointer<RE::BSGeometry> g(from);
		if (a_copy) {
			const RE::NiPointer<RE::NiObject> copy(from->Clone());
			g.reset(copy ? copy->AsGeometry() : nullptr);
			if (!g) continue;
			auto& d = g->GetGeometryRuntimeData();
			auto& o = from->GetGeometryRuntimeData();
			// Some kinds of mesh share the skin with their copy, some don't. Ours has to be ours.
			if (!d.skinInstance || d.skinInstance == o.skinInstance) d.skinInstance.reset(OwnSkin(*worn));
			if (!d.skinInstance || !d.skinInstance->bones || !d.skinInstance->boneWorldTransforms) {
				logger::error("'{}': the copy has no skin of its own", from->name.c_str());
				continue;
			}
			if (d.shaderProperty && d.shaderProperty == o.shaderProperty) {
				if (auto* own = d.shaderProperty->Clone()) {
					d.shaderProperty.reset(static_cast<RE::BSShaderProperty*>(own));
					d.shaderProperty->SetupGeometry(g.get()), d.shaderProperty->FinishSetupGeometry(g.get());
				}
			}
		}
		g->controllers.reset(), g->collisionObject.reset();
		auto*       skin = g->GetGeometryRuntimeData().skinInstance.get();
		const auto  n = skin->skinData->GetBoneCount();
		const auto& onHead = skin->skinData->GetBoneDataSkinToBone(static_cast<std::uint32_t>(head));
		// Each of its bones stays where it was when the mesh was made, so the helmet keeps exactly its shape.
		for (std::uint32_t k = 0; k < n; ++k) {
			auto* bone = RE::NiNode::Create(0);
			bone->name = "NGSHelmetBone";
			bone->local = static_cast<int>(k) == head ? RE::NiTransform{} : onHead * skin->skinData->GetBoneDataSkinToBone(k).Invert();
			node->AttachChild(bone, true);
			skin->bones[k] = bone, skin->boneWorldTransforms[k] = &bone->world;
		}
		skin->rootParent = node.get();
		if (const Verts v(*skin); v.data) {
			for (std::uint32_t k = 0; k < v.count; ++k) points.push_back(V(onHead * v.At(k)));
		}
		if (Settings::Get().debugLog) logger::info("'{}': bound {}, radius {:.0f}, {:.0f} units from the head", from->name.c_str(), g->GetFlags().any(RE::NiAVObject::Flag::kFixedBound) ? "FIXED" : "free", g->worldBound.radius, WorldOf(*worn, 0) && a_copy ? g->worldBound.center.GetDistance(WorldOf(*worn, 0)->translate) : 0.0f);
		// The game's own idea of where a skinned mesh is doesn't hold for this one: we say so ourselves, in Place.
		g->GetFlags().set(RE::NiAVObject::Flag::kAlwaysDraw, RE::NiAVObject::Flag::kFixedBound);
		if (g->parent) g->parent->DetachChild(g.get());
		g->local = {};
		node->AttachChild(g.get(), true);
		meshes.push_back(g);
	}
	node->GetFlags().set(RE::NiAVObject::Flag::kAlwaysDraw, RE::NiAVObject::Flag::kFixedBound);
	if (meshes.empty() || points.empty()) {
		logger::warn("no helmet mesh to work with: {} of {} meshes, {} points", meshes.size(), a_meshes.size(), points.size());
		return false;
	}
	shell = std::make_shared<const Shell>(std::move(points));
	if (Settings::Get().debugLog) {
		logger::info("helmet: {} meshes, {} points, from {:.0f} {:.0f} {:.0f} to {:.0f} {:.0f} {:.0f}, held at {:.1f} / {:.1f}", meshes.size(), shell->v.size(), shell->lo.x, shell->lo.y, shell->lo.z, shell->hi.x, shell->hi.y,
			shell->hi.z, shell->right, shell->left);
	}
	return true;
}

std::unique_ptr<Rig> Rig::FromWorn(RE::TESObjectARMO* a_helmet, bool a_mask)
{
	auto found = WornMeshes(a_helmet);
	if (a_mask) std::erase_if(found, [](auto* g) { return Sort(g) != What::kMask; });
	if (a_mask && found.empty()) return nullptr;
	auto rig = std::make_unique<Rig>();
	return rig->Adopt(found, true) ? std::move(rig) : nullptr;
}

std::unique_ptr<Rig> Rig::FromFile(RE::TESObjectARMO* a_helmet, bool a_mask)
{
	std::vector<RE::NiPointer<RE::NiObject>> kept;
	auto                                     found = FromModel(a_helmet, kept);
	if (a_mask) std::erase_if(found, [](auto* g) { return Sort(g) != What::kMask; });
	if (a_mask && found.empty()) return nullptr;
	auto rig = std::make_unique<Rig>();
	return rig->Adopt(found, false) ? std::move(rig) : nullptr;
}

void Rig::Attach(RE::NiNode* a_root)
{
	if (!node || !a_root) return;
	Detach();
	for (auto& g : meshes) {
		if (auto& shader = g->GetGeometryRuntimeData().shaderProperty) shader->fadeNode = a_root->AsFadeNode();
	}
	a_root->AttachChild(node.get(), true);
}

void Rig::Detach()
{
	if (node && node->parent) node->parent->DetachChild(node.get());
}

void Rig::Place(const RE::NiTransform& a_world)
{
	if (!node || !node->parent) return;
	node->local = node->parent->world.Invert() * a_world;
	RE::NiUpdateData d{};
	d.flags.set(RE::NiUpdateData::Flag::kDirty);
	node->Update(d);
	// Drawn only if this is in view. Some room to spare, as he may have moved on by the time it's asked.
	RE::NiBound b;
	b.center = a_world * P(shell->middle), b.radius = Len(shell->hi - shell->lo) * 0.5f * a_world.scale + 12;
	node->worldBound = b;
	for (auto& g : meshes) g->worldBound = b;
}

std::vector<V3> Waist(const RE::TESForm* a_helmet)
{
	std::vector<V3> points;
	auto*           body = RE::PlayerCharacter::GetSingleton()->Get3D(false);
	const auto      rest = PoseHook::Rest();
	if (!body || rest.empty()) return points;
	const auto worn = WornMeshes(a_helmet);
	int        used = 0;
	RE::BSVisit::TraverseScenegraphGeometries(body, [&](RE::BSGeometry* g) {
		const auto name = Low(g);
		for (const auto skip : { "cloak"sv, "cape"sv, "virtual"sv, "collision"sv, "ground"sv, "hair"sv, "tail"sv }) {
			if (name.find(skip) != name.npos) return Go::kContinue;
		}
		const auto* skin = SkinOf(g);
		if (!skin || g->GetAppCulled() || std::ranges::find(worn, g) != worn.end() || (g->parent && (g->parent->name == "NGSHelmet" || g->parent->name == "NGSHood"))) return Go::kContinue;
		const Verts v(*skin);
		const auto  n = skin->skinData->GetBoneCount();
		if (!v.data || n > 255) return Go::kContinue;
		std::vector<std::optional<RE::NiTransform>> at(n);
		for (std::uint32_t k = 0; k < n; ++k) {
			if (!skin->bones || !skin->bones[k] || skin->bones[k]->name.empty()) continue;
			const std::string bone = skin->bones[k]->name.c_str();
			if (bone.find("Arm") != bone.npos || bone.find("Hand") != bone.npos || bone.find("Finger") != bone.npos || bone.find("arm") != bone.npos) continue;
			if (const auto r = rest.find(bone); r != rest.end()) at[k] = ToNi(r->second) * skin->skinData->GetBoneDataSkinToBone(k);
		}
		if (std::ranges::none_of(at, [](const auto& x) { return x.has_value(); })) return Go::kContinue;
		++used;
		for (std::uint32_t k = 0; k < v.count; ++k) {
			V3    p;
			float sum = 0;
			for (int q = 0; q < 4; ++q) {
				const float w = v.Weight(k, q);
				if (const auto b = v.Bone(k, q); w > 0 && b < n && at[b]) p = p + V(*at[b] * v.At(k)) * w, sum += w;
			}
			if (sum > 0.6f && std::abs(p.z / sum) < 40) points.push_back(p * (1 / sum));
		}
		return Go::kContinue;
	});
	if (Settings::Get().debugLog) logger::info("round the hips: {} points of {} meshes", points.size(), used);
	return points;
}
