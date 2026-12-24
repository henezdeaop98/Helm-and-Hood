#pragma once
#include "Helm.h"

namespace PoseHook
{
	// The pose is put on the skeleton's nodes after the game has animated them. Where that happens in the
	// frame differs with the setup, so it is checked at three points and only redone if it was overwritten.
	enum class Point { kAnimation, kUpdate, kCamera };
	void Install(void (*a_after)(), void (*a_frame)());  // a_after: called whenever the hands have moved; a_frame: once a frame, when he's done moving
	void Apply(Point a_point);
	void Set(const fx::Pose& a_pose);
	bool Ready();  // his skeleton is there and has all we need
	bool Where(fx::Frames& a_out, RE::NiTransform& a_root, float& a_head);  // as he stands now, seen from his root; a_head: the head bone's own size
	std::map<std::string, fx::Xf> Rest(bool a_whole = false);  // every bone we know, standing at rest, seen from the pelvis, or from between his feet
	std::map<std::string, RE::NiPointer<RE::NiAVObject>> Nodes();  // the bones themselves
}
