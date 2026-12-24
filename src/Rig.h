#pragma once
#include "Helm.h"

// The helmet itself, off the head: the very mesh and material he wore, on bones of its own. Seen from the head bone, like the worn one.
class Rig
{
public:
	~Rig() { Detach(); }
	static std::unique_ptr<Rig> FromWorn(RE::TESObjectARMO* a_helmet, bool a_mask = false);  // a copy of what's on his head now
	static std::unique_ptr<Rig> FromFile(RE::TESObjectARMO* a_helmet, bool a_mask = false);  // a_mask: only the rigid mask under a hood, if there is one. after loading a game, when there's nothing to copy
	static bool                 Worn(const RE::TESForm* a_helmet);      // its mesh is on him

	void Attach(RE::NiNode* a_root);  // again whenever he got a new body
	void Detach();
	bool On(const RE::NiAVObject* a_root) const { return node && a_root && node->parent == a_root; }
	void Place(const RE::NiTransform& a_world);

	std::shared_ptr<const fx::Shell> shell;

private:
	bool                                     Adopt(const std::vector<RE::BSGeometry*>& a_meshes, bool a_copy);
	RE::NiPointer<RE::NiNode>                node;
	std::vector<RE::NiPointer<RE::BSGeometry>> meshes;
};

// What he wears round the hips, standing at rest, seen from the pelvis.
std::vector<fx::V3> Waist(const RE::TESForm* a_helmet);
