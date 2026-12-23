/**
 * @file clip_playback.hpp
 * @author dario
 * @date 9 Nov 2026
 */

#pragma once
#include "renderer/assets/animation.hpp"
#include "renderer/fwd.hpp"

#include <algorithm>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace renderer {

struct ClipPlayback {
	assets::Handle<Animation> asset;
	const AnimationClip* clip = nullptr;
	float time = 0.0f;
	bool playing = false;
	bool paused = false;

	void start(const assets::Handle<Animation>& new_asset) {
		asset = new_asset;
		clip = asset.hasValue() ? &asset->clip() : nullptr;
		time = 0.0f;
		playing = clip != nullptr;
		paused = false;
	}

	void dropIfRemoved(std::span<const assets::Handle<Animation>> clips) {
		if (!asset.hasValue() ||
		    std::ranges::any_of(clips, [&](const auto& candidate) { return candidate.hasValue() && &*candidate == &*asset; })) {
			return;
		}
		stop();
		asset = {};
		clip = nullptr;
	}

	void stop() {
		playing = false;
		time = 0.0f;
	}

	auto advance(float delta, float speed, bool loop) -> bool {
		if (!playing || paused || clip == nullptr) {
			return false;
		}
		time += delta * speed;
		if (clip->duration > 0.0f && time >= clip->duration) {
			if (loop) {
				time = clip->wrap(time);
			} else {
				time = clip->duration;
				playing = false;
			}
		}
		return true;
	}
};

VOXEL_API auto resolveClip(std::span<const assets::Handle<Animation>> clips, std::string_view clip_name, std::string_view owner)
    -> const assets::Handle<Animation>*;

VOXEL_API auto clipNames(std::span<const assets::Handle<Animation>> clips) -> std::vector<std::string>;

}
