/**
 * @file skeletal_node.hpp
 * @author dario
 * @date 9 Nov 2026
 */

#pragma once
#include "clip_playback.hpp"
#include "renderer/assets/animation.hpp"
#include "renderer/fwd.hpp"

#include <span>
#include <string>
#include <toast/assets/assets.hpp>
#include <toast/world/node_3d.hpp>
#include <unordered_map>
#include <vector>

namespace renderer {

class [[ToastNode, Icon("Bone")]] VOXEL_API SkeletalNode : public toast::Node3D {
public:
	SkeletalNode() = default;

	[[Reflect]]
	auto play(std::string_view clip_name) -> bool;

	[[Reflect]]
	auto crossfade(std::string_view clip_name, float seconds) -> bool;

	[[Reflect]]
	void stop();

	[[Reflect]]
	auto playLayer(std::string_view clip_name, std::string_view bone_name, bool loop, float fade_seconds) -> bool;

	[[Reflect]]
	void stopLayer(float fade_seconds);

	[[Reflect]]
	auto setBoneRotation(std::string_view bone_name, const glm::quat& rotation) -> bool;

	[[Reflect]]
	void pause(bool value) {
		m_playback.paused = value;
	}

	[[nodiscard, Reflect]]
	auto isPlaying() const noexcept -> bool {
		return m_playback.playing;
	}

	[[nodiscard, Reflect]]
	auto isPaused() const noexcept -> bool {
		return m_playback.paused;
	}

	[[nodiscard, Reflect]]
	auto clipName() const -> std::string {
		return m_playback.clip != nullptr ? m_playback.clip->name : std::string {};
	}

	[[nodiscard, Reflect]]
	auto clipTime() const noexcept -> float {
		return m_playback.time;
	}

	[[nodiscard, Reflect]]
	auto clipDuration() const noexcept -> float {
		return m_playback.clip != nullptr ? m_playback.clip->duration : 0.0f;
	}

	[[Reflect]]
	void seek(float seconds) noexcept {
		m_playback.time = seconds;
	}

	signals::Signal<std::string_view> clip_finished;

	[[nodiscard]]
	auto time() const noexcept -> float {
		return m_playback.time;
	}

	void time(float seconds) noexcept { m_playback.time = seconds; }

	[[nodiscard, Reflect]]
	auto boneIndex(std::string_view bone_name) -> int32_t;

	[[nodiscard]]
	auto boneCount() const noexcept -> int32_t {
		return static_cast<int32_t>(m_model.size());
	}

	[[nodiscard]]
	auto boneName(int32_t bone) const -> std::string_view;

	[[nodiscard]]
	auto boneModelTransform(int32_t bone) const -> const glm::mat4&;

	[[nodiscard]]
	auto boneWorldTransform(int32_t bone) -> glm::mat4;

	[[nodiscard]]
	auto boneParents() const noexcept -> std::span<const int32_t> {
		return m_parents;
	}

	[[nodiscard]]
	auto skeleton() -> const Skeleton*;

	[[nodiscard]]
	auto skinBones(const Skin& skin) -> std::span<const int32_t>;

	void tick();

	void drawBones();

	[[nodiscard]]
	auto alwaysDrawsBones() const noexcept -> bool {
		return m_draw_bones;
	}

private:
	void init();
	void destroy();
	void begin();
	void updateInspectorMessages() override;
	auto inspectorOptions(std::string_view field_name) -> std::vector<std::string> override;
	void onReflectedFieldChanged(std::string_view field_name) override;

	auto bindSkeleton() -> const Skeleton*;
	void bindTracks(const Skeleton& skeleton);
	void computeModel(const Skeleton& skeleton);
	auto advanceLayer(float delta) -> bool;
	void composePose(const Skeleton& skeleton);
	void applyNodeTracks();
	void applyAttachments(const Skeleton& skeleton);
	auto resolveNode(const std::string& name) -> toast::Node3D*;

	[[Reflect, Name("Skeleton")]]
	assets::Handle<Skeleton> m_skeleton;

	[[Reflect, Name("Clips")]]
	std::vector<assets::Handle<Animation>> m_clips;

	[[Reflect, Name("Autoplay"), Options]]
	std::string m_autoplay;

	[[Reflect, Name("Loop")]]
	bool m_loop = true;

	[[Reflect, Unit("x"), Range(0.0, 10.0)]]
	float m_speed = 1.0f;

	[[Reflect, Name("Draw Bones"), Group("Debug")]]
	bool m_draw_bones = false;

	struct Layer {
		ClipPlayback playback;
		std::vector<int32_t> track_to_bone;
		int32_t bone = -1;
		bool loop = false;
		float weight = 0.0f;
		float target_weight = 0.0f;
		float fade_rate = 0.0f;
	};

	ClipPlayback m_playback;
	Layer m_layer;

	assets::Handle<Skeleton> m_bound_asset;
	const Skeleton* m_bound = nullptr;
	std::vector<BonePose> m_local;
	std::vector<BonePose> m_pose;
	std::vector<BonePose> m_fade_from;
	float m_fade_time = 0.0f;
	float m_fade_duration = 0.0f;
	std::vector<glm::mat4> m_model;
	std::vector<glm::quat> m_bone_rotations;
	bool m_pose_dirty = false;
	std::vector<int32_t> m_parents;

	std::vector<int32_t> m_track_to_bone;
	const AnimationClip* m_track_clip = nullptr;

	std::unordered_map<const Skin*, std::vector<int32_t>> m_skin_bones;
	std::unordered_map<std::string, toast::Box<toast::Node3D>> m_node_cache;
};

}
