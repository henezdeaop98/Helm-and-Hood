#pragma once
// Reading and copying the game's skinned meshes.
#include "Convert.h"
#include "Settings.h"

namespace mesh
{
	using Go = RE::BSVisit::BSVisitControl;
	inline constexpr const char* kHead = "NPC Head [Head]";

	inline std::string Low(const RE::NiAVObject* o)
	{
		std::string n(o && !o->name.empty() ? o->name.c_str() : "");
		std::ranges::transform(n, n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return n;
	}
	inline RE::NiSkinInstance* SkinOf(RE::BSGeometry* g)
	{
		auto* s = g->GetGeometryRuntimeData().skinInstance.get();
		return s && s->skinData && s->skinPartition && s->skinData->GetBoneCount() ? s : nullptr;
	}
	inline const RE::NiTransform* WorldOf(const RE::NiSkinInstance& s, std::uint32_t k)
	{
		if (s.bones && s.bones[k]) return &s.bones[k]->world;
		return s.boneWorldTransforms ? s.boneWorldTransforms[k] : nullptr;  // some bones have no node of their own at run time
	}
	// The head among a mesh's bones: by name, else whichever is where the head is.
	inline int HeadOf(const RE::NiSkinInstance& s)
	{
		const int n = static_cast<int>(s.skinData->GetBoneCount());
		for (int k = 0; k < n; ++k) {
			if (s.bones && s.bones[k] && s.bones[k]->name == kHead) return k;
		}
		auto* body = RE::PlayerCharacter::GetSingleton()->Get3D(false);
		auto* head = body ? body->GetObjectByName(kHead) : nullptr;
		int   best = -1;
		float d = 3;
		for (int k = 0; head && k < n; ++k) {
			const auto* w = WorldOf(s, k);
			if (!w) continue;
			if (w == &head->world) return k;
			if (const float e = w->translate.GetDistance(head->world.translate); e < d) d = e, best = k;
		}
		return best;
	}
	struct Verts
	{
		const std::uint8_t* data = nullptr;
		std::uint32_t       stride = 0, skin = 0, count = 0;
		explicit Verts(const RE::NiSkinInstance& s)
		{
			auto* part = s.skinPartition.get();
			auto* first = part->partitions.data();
			if (!first || !first->buffData || !first->buffData->rawVertexData) return;
			const auto d = first->buffData->vertexDesc;
			stride = static_cast<std::uint32_t>(std::bit_cast<std::uint64_t>(d) & 0xF) * 4;
			if (stride < 24 || !d.HasFlag(RE::BSGraphics::Vertex::VF_SKINNED)) return;
			skin = d.GetAttributeOffset(RE::BSGraphics::Vertex::VA_SKINNING);
			data = first->buffData->rawVertexData, count = part->vertexCount;
		}
		RE::NiPoint3 At(std::uint32_t k) const
		{
			float p[3];
			std::memcpy(p, data + std::size_t(k) * stride, 12);
			return { p[0], p[1], p[2] };
		}
		float Weight(std::uint32_t k, int q) const  // half floats, never negative or special here
		{
			std::uint16_t h;
			std::memcpy(&h, data + std::size_t(k) * stride + skin + 2 * q, 2);
			const int e = (h >> 10) & 31, m = h & 1023;
			return e ? std::ldexp(1.0f + m / 1024.0f, e - 15) : std::ldexp(m / 1024.0f, -14);
		}
		std::uint8_t Bone(std::uint32_t k, int q) const { return data[std::size_t(k) * stride + skin + 8 + q]; }
	};
	// Something soft, a rigid mask, or a small thing on the face (the shade round the eyes under a cowl) that just goes away.
	enum class What { kSoft, kMask, kVeil };
	inline What Sort(RE::BSGeometry* g)
	{
		const auto* s = SkinOf(g);
		const int   head = s ? HeadOf(*s) : -1;
		if (head < 0) return What::kSoft;
		const Verts v(*s);
		if (!v.data || !v.count || g->AsDynamicTriShape()) return What::kSoft;
		const auto& on = s->skinData->GetBoneDataSkinToBone(static_cast<std::uint32_t>(head));
		float       lo = 1e9f, hi = -1e9f;
		for (std::uint32_t k = 0; k < v.count; ++k) {
			float all = 0, here = 0;
			for (int q = 0; q < 4; ++q) {
				const float w = v.Weight(k, q);
				all += w;
				if (v.Bone(k, q) == head) here += w;
			}
			if (here < 0.98f * all) return What::kSoft;
			const float z = (on * v.At(k)).z;
			lo = std::min(lo, z), hi = std::max(hi, z);
		}
		return hi - lo > 13 ? What::kMask : What::kVeil;
	}
	// As NiSkinInstance::CreateClone does; the game adds the matrices when it first draws it.
	inline RE::NiSkinInstance* OwnSkin(const RE::NiSkinInstance& a_from)
	{
		const std::size_t n = a_from.skinData->GetBoneCount();
		auto*             skin = RE::NiSkinInstance::Create();
		if (!skin) return nullptr;
		skin->skinData = a_from.skinData, skin->skinPartition = a_from.skinPartition, skin->rootParent = a_from.rootParent;
		skin->bones = static_cast<RE::NiAVObject**>(RE::malloc(n * sizeof(void*)));
		skin->boneWorldTransforms = static_cast<const RE::NiTransform**>(RE::malloc(n * sizeof(void*)));
		std::fill_n(skin->bones, n, nullptr), std::fill_n(skin->boneWorldTransforms, n, nullptr);
		return skin;
	}

	inline std::vector<RE::BSGeometry*> WornMeshes(const RE::TESForm* a_helmet)
	{
		std::vector<RE::BSGeometry*> found;
		const auto&                  biped = RE::PlayerCharacter::GetSingleton()->GetBiped(false);
		if (!biped || !a_helmet) return found;
		for (const auto& o : biped->objects) {
			if (o.item != a_helmet || !o.partClone) continue;
			RE::BSVisit::TraverseScenegraphGeometries(o.partClone.get(), [&](RE::BSGeometry* g) {
				if (std::ranges::find(found, g) == found.end()) found.push_back(g);
				return Go::kContinue;
			});
		}
		return found;
	}

	inline void Retexture(RE::BSGeometry* g, RE::BGSTextureSet* a_set)
	{
		auto* shader = netimmerse_cast<RE::BSLightingShaderProperty*>(g->GetGeometryRuntimeData().shaderProperty.get());
		auto* old = shader ? static_cast<RE::BSLightingShaderMaterialBase*>(shader->material) : nullptr;
		if (!old || !a_set) return;
		auto* own = static_cast<RE::BSLightingShaderMaterialBase*>(old->Create());
		if (!own) return;
		own->CopyMembers(old);
		own->ClearTextures();
		own->OnLoadTextureSet(0, a_set);
		shader->SetMaterial(own, true);
		shader->SetupGeometry(g), shader->FinishSetupGeometry(g);
		own->~BSLightingShaderMaterialBase();
		RE::free(own);
	}

	// The meshes of a piece of armour, straight from its file. a_kept holds on to them.
	inline std::vector<RE::BSGeometry*> FromModel(RE::TESObjectARMO* a_helmet, std::vector<RE::NiPointer<RE::NiObject>>& kept)
	{
		auto*                                    player = RE::PlayerCharacter::GetSingleton();
		const auto*                              base = player->GetActorBase();
		const auto                               sex = base && base->GetSex() == RE::SEX::kFemale ? RE::SEXES::kFemale : RE::SEXES::kMale;
		std::vector<RE::BSGeometry*>             found;
		for (auto* addon : a_helmet->armorAddons) {
			if (!addon || !addon->IsValidRace(player->GetRace())) continue;
			const auto* swap = &addon->bipedModels[sex];
			if (!swap->GetModel() || !*swap->GetModel()) swap = &addon->bipedModels[RE::SEXES::kMale];
			RE::NiPointer<RE::NiNode>               model;
			const RE::BSModelDB::DBTraits::ArgsType args{};
			if (!swap->GetModel() || !*swap->GetModel() || RE::BSModelDB::Demand(swap->GetModel(), model, args) != RE::BSResource::ErrorCode::kNone || !model) continue;
			kept.emplace_back(model->Clone());
			auto* copy = kept.back() ? kept.back()->AsNode() : nullptr;
			if (!copy) continue;
			RE::BSVisit::TraverseScenegraphGeometries(copy, [&](RE::BSGeometry* g) {
				for (std::uint32_t i = 0; swap->alternateTextures && i < swap->numAlternateTextures; ++i) {
					if (const auto& t = swap->alternateTextures[i]; t.name3D == g->name) Retexture(g, t.textureSet);
				}
				found.push_back(g);
				return Go::kContinue;
			});
			if (Settings::Get().debugLog) logger::info("helmet read from {}", swap->GetModel());
		}
		return found;
	}
}
