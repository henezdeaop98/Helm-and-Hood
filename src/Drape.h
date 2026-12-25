#pragma once
#include "Lower.h"
#include "Sway.h"

// The hood itself, let down: a copy of the very mesh he wears, folded as cloth against what else he wears (Hood.h, on a thread of its own)
// and drawn from buffers of our own.
class Drape
{
public:
	~Drape();
	static std::unique_ptr<Drape> FromWorn(RE::TESObjectARMO* a_hood);
	static std::unique_ptr<Drape> FromFile(RE::TESObjectARMO* a_hood);
	static bool                   Folds(RE::TESObjectARMO* a_hood);  // is it one we could fold?
	static bool                   Soft(RE::TESObjectARMO* a_hood);   // as worn now: is any of it cloth?

	void Fit(const RE::TESForm* a_hood);      // works out the fold for what he wears now
	bool Ready();    // it's done, and there's something to draw
	bool Failed() const { return failed; }

	void Attach(RE::NiNode* a_root);
	void Detach();
	bool Lies() const { return lies; }  // put in its place since it came onto this body
	bool On(const RE::NiAVObject* a_root) const { return node && a_root && node->parent == a_root; }
	void Place(float a_hood, float dt);  // as it lies at that moment of the fold, on him as he stands now; dt: since the last time

	std::shared_ptr<const fx::Folded> cloth;
	fx::Xf                            head;  // the head bone at rest

	static void Hide(const RE::TESForm* a_hood, bool a_hide);  // the worn one
	static void Tidy();                                       // frees what the game has stopped drawing

	struct Layer;

private:
	struct Work
	{
		fx::Folded                  cloth;
		fx::Sway                    sway;
		float                       ms = 0;
	};
	struct Point  // one drawn point
	{
		int          node = 0;
		float        uv[2]{};
		std::uint8_t color[4]{ 255, 255, 255, 255 };
		fx::V3       n, t, b;  // as modelled, seen from the frame of the surface there
	};
	struct Bone
	{
		std::string                   name;
		fx::Xf                        rest;
		RE::NiPointer<RE::NiAVObject> node;
		bool                          head = false;  // gives its hold up to the back as the hood comes down
	};
	struct Part  // one mesh of it
	{
		RE::NiPointer<RE::BSGeometry> source, geometry;
		std::shared_ptr<Layer>        layer;
		int                           from = 0, to = 0;  // its points as modelled
		std::vector<int>              mine;              // its points as drawn
	};
	static std::unique_ptr<Drape> From(std::vector<RE::BSGeometry*> a_meshes, std::unique_ptr<Drape> a_new, bool a_copy);
	bool Read(RE::BSGeometry* a_mesh, bool a_copy);
	bool Make();
	bool Make(Part& a_part);
	void Frames(const std::vector<fx::V3>& a_node, std::vector<std::array<fx::V3, 3>>& a_out) const;

	RE::NiPointer<RE::NiNode>     node;
	std::vector<Part>             parts;
	bool                          made = false;
	bool                          lies = false;
	std::vector<RE::NiPointer<RE::NiObject>> kept;  // what source belongs to
	std::vector<Bone>             bones;
	int                           back = -1;  // among the bones: the shoulders
	std::vector<fx::V3>           raw, rawN, rawT, rawB;  // as modelled, at rest
	std::vector<Point>            first;                  // of the mesh as modelled
	std::vector<float>            hold, holdNode;         // weights: point x bone, node x bone
	std::vector<fx::hood::Tri>    tri;
	std::vector<Point>            points;
	fx::Sway                      sway;
	std::future<std::shared_ptr<Work>> work;
	bool                          failed = false;
};
