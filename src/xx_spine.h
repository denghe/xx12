#pragma once
// spine version switcher
#include "xx_spine38.h"
#include "xx_list.h"    // List
#include "xx_frame.h"   // Frame

// some spine utils

namespace xx {

	struct SpineEventData {
		std::string name;
		int32_t intValue{};
		float floatValue{};
	};

	// Bake an event-free clip into one row of the currently bound atlas.
	// Sample i at i / fps, leaving the player on the last pose. Offset is the
	// skeleton origin relative to the tile center; keep source pages alive until flush.
	void SpineToFrames(std::span<Frame> frames, SpinePlayer& player, spine::Animation& clip,
		float fps, Shared<Texture> const& atlas, UVRect firstTile, XY offset);

	// Frame.spineEventIndex indexes outEventDatas; currently only .skel files are supported.
	void SpineToFrames(
		List<Frame>& outFrames
		, List<SpineEventData>& outEventDatas
		, spine::SkeletonData* sd_
		, spine::Animation* a_
		, XY size_
		, XY offset_
		, XY drawScale_
		, float frameDelta_
		, float timeBegin_ = 0.f
		, float timeEnd_ = 0.f
	);

	void LoadSpineToFrames(
		std::string filePrefix
		, std::string animName
		, List<Frame>& outFrames
		, List<SpineEventData>& outEventDatas
		, XY drawScale_
		, float frameDelta_
		, float timeBegin_ = 0.f
		, float timeEnd_ = 0.f
	);

}
