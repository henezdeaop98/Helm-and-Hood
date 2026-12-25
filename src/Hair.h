#pragma once
// What on his head is hair and such, whatever its maker called it, and seeing to it that it's there once his head is bare.
#include "Mesh.h"

namespace hair
{
	using namespace mesh;
	using Type = RE::BGSHeadPart::HeadPartType;

	inline RE::NiAVObject* Face()
	{
		auto* face = RE::PlayerCharacter::GetSingleton()->GetFaceNodeSkinned();
		return reinterpret_cast<RE::NiAVObject*>(face);
	}
	inline RE::BGSHeadPart* Part(Type a_type)
	{
		auto* base = RE::PlayerCharacter::GetSingleton()->GetActorBase();
		return base ? base->GetHeadPartByType(a_type) : nullptr;
	}
	inline std::optional<RE::BSShaderMaterial::Feature> Look(RE::BSGeometry* g)
	{
		const auto* shader = netimmerse_cast<RE::BSLightingShaderProperty*>(g->GetGeometryRuntimeData().shaderProperty.get());
		if (!shader || !shader->material) return std::nullopt;
		return shader->material->GetFeature();
	}
	// Hair, beard, brows, eyes: everything on his head but the head itself; and wigs. Nothing for cloth to lie on.
	inline bool Loose(RE::BSGeometry* g)
	{
		using F = RE::BSShaderMaterial::Feature;
		const auto look = Look(g);
		if (look == F::kHairTint) return true;
		const auto* face = Face();
		bool        on = false;
		for (const RE::NiAVObject* up = g->parent; up && !on; up = up->parent) on = up == face;
		if (!face || !on) return false;
		const auto* head = Part(Type::kFace);
		return look != F::kFaceGen && !(head && head->formEditorID == g->name);
	}

	// A wig is worn like a helmet, but it's hair.
	inline bool Wig(RE::TESObjectARMO* a_worn)
	{
		const auto says = [](const char* a_text) {
			std::string s(a_text ? a_text : "");
			std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			const auto has = [&](std::string_view w, auto a_not) {
				for (auto k = s.find(w); k != s.npos; k = s.find(w, k + 1))
					if (!k || !a_not(s[k - 1])) return true;
				return false;
			};
			return has("wig", [](char c) { return c >= 'a' && c <= 'z'; }) || has("hair", [](char c) { return c == 'c'; });  // no twigs, no chairs
		};
		if (says(a_worn->GetName())) return true;
		for (const auto* addon : a_worn->armorAddons) {
			if (addon && (says(addon->bipedModels[0].GetModel()) || says(addon->bipedModels[1].GetModel()))) return true;
		}
		const auto meshes = WornMeshes(a_worn);
		return !meshes.empty() && std::ranges::all_of(meshes, [](auto* g) { return Look(g) == RE::BSShaderMaterial::Feature::kHairTint; });
	}

	// Is his hair to be seen while he wears something on his head? Then somebody has fitted it to that.
	inline bool Out()
	{
		auto* face = Face();
		auto* top = Part(Type::kHair);
		auto* o = face && top ? face->GetObjectByName(top->formEditorID) : nullptr;
		if (!o || o->GetAppCulled()) return false;
		auto* g = o->AsGeometry();
		auto* skin = g ? netimmerse_cast<RE::BSDismemberSkinInstance*>(g->GetGeometryRuntimeData().skinInstance.get()) : nullptr;
		if (!skin) return true;
		auto& d = skin->GetRuntimeData();
		for (int k = 0; d.partitions && k < d.numPartitions; ++k) {
			const auto slot = d.partitions[k].slot >= 130 && d.partitions[k].slot < 160 ? d.partitions[k].slot - 100 : d.partitions[k].slot;
			if (!d.partitions[k].visible && (slot == 30 || slot == 31 || slot == 41)) return false;
		}
		return true;
	}

	struct Seen
	{
		int parts = 0, there = 0, hidden = 0;  // hidden: they were, until now
	};
	// Helmets hide hair, and the game or another mod can be late in showing it again.
	inline Seen Show()
	{
		using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
		Seen  s;
		auto* face = Face();
		auto* top = Part(Type::kHair);
		if (!face || !top) return s;
		for (const auto slot : { Slot::kHead, Slot::kHair, Slot::kLongHair }) {
			if (RE::PlayerCharacter::GetSingleton()->GetWornArmor(slot)) return s;  // that may have its reasons
		}
		const auto one = [&](const RE::BGSHeadPart& a_part) {
			if (!a_part.GetModel() || !*a_part.GetModel()) return;
			++s.parts;
			auto* o = face->GetObjectByName(a_part.formEditorID);
			if (!o) return;
			++s.there;
			bool was = false;
			if (o->GetAppCulled()) o->SetAppCulled(false), was = true;
			if (auto* g = o->AsGeometry()) {
				if (auto* skin = netimmerse_cast<RE::BSDismemberSkinInstance*>(g->GetGeometryRuntimeData().skinInstance.get())) {
					auto& d = skin->GetRuntimeData();
					for (int k = 0; d.partitions && k < d.numPartitions; ++k) {
						auto& p = d.partitions[k];
						const auto slot = p.slot >= 130 && p.slot < 160 ? p.slot - 100 : p.slot;
						if (!p.visible && (slot == 30 || slot == 31 || slot == 41)) p.visible = true, was = true;
					}
				}
			}
			s.hidden += was;
		};
		one(*top);
		for (const auto* extra : top->extraParts) {
			if (extra) one(*extra);
		}
		// Under another name, then; there's hair all the same.
		if (!s.there) RE::BSVisit::TraverseScenegraphGeometries(face, [&](RE::BSGeometry* g) { return !g->GetAppCulled() && Look(g) == RE::BSShaderMaterial::Feature::kHairTint ? ++s.there, Go::kStop : Go::kContinue; });
		return s;
	}
}
