/**
 * @file animation_player.hpp
 * @author dario
 * @date 30 Nov 2026
 */

#pragma once
#include "clip_playback.hpp"
#include "renderer/assets/animation.hpp"
#include "renderer/fwd.hpp"

#include <string>
#include <toast/assets/assets.hpp>
#include <toast/world/node_3d.hpp>
#include <unordered_map>

namespace renderer {

class [[ToastNode, Icon("Animation")]] VOXEL_API AnimationPlayer : public toast::Node3D {
public:
	AnimationPlayer() = default;

	[[Reflect]]
	auto play(std::string_view clip_name) -> bool;

	[[Reflect]]
	void stop();

	[[Reflect]]
	void pause(bool value) {
		m_playback.paused = value;
	}

	[[nodiscard]]
	auto isPlaying() const noexcept -> bool {
		return m_playback.playing;
	}

	[[nodiscard]]
	auto time() const noexcept -> float {
		return m_playback.time;
	}

	void time(float seconds) noexcept { m_playback.time = seconds; }

	void tick();

private:
	void begin();
	auto inspectorOptions(std::string_view field_name) -> std::vector<std::string> override;
	void onReflectedFieldChanged(std::string_view field_name) override;

	auto resolveNode(const std::string& name) -> toast::Node3D*;

	[[Reflect, Name("Clips")]]
	std::vector<assets::Handle<Animation>> m_clips;

	[[Reflect, Name("Autoplay"), Options]]
	std::string m_autoplay;

	[[Reflect, Name("Loop")]]
	bool m_loop = true;

	[[Reflect, Unit("x"), Range(0.0, 10.0)]]
	float m_speed = 1.0f;

	ClipPlayback m_playback;

	// cleared when the clip changes since name lookups are expensive
	std::unordered_map<std::string, toast::Box<toast::Node3D>> m_node_cache;
};

}
