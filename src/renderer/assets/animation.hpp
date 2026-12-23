/**
 * @file animation.hpp
 * @author dario
 * @date 30 Nov 2026
 */

#pragma once
#include "renderer/assets/skeleton.hpp"

#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <span>
#include <string>
#include <toast/assets/asset_type.hpp>
#include <toast/assets/core_types.hpp>
#include <unordered_map>
#include <vector>

namespace renderer {

namespace _detail {
inline constexpr uint32_t animation_format_version = 5;
}

enum class Interpolation : uint8_t {
	linear,
	step,
	cubic_spline,
};

enum class TrackTarget : uint8_t {
	translation,
	rotation,
	scale,
};

struct VOXEL_API AnimationTrack {
	std::string target_node;
	TrackTarget target = TrackTarget::translation;
	Interpolation interpolation = Interpolation::linear;

	std::vector<float> times;
	std::vector<glm::vec3> vec3_values;
	std::vector<glm::quat> quat_values;

	[[nodiscard]]
	auto keyframeCount() const -> size_t {
		return times.size();
	}

	[[nodiscard]]
	auto sampleVec3(float time) const -> glm::vec3;

	[[nodiscard]]
	auto sampleQuat(float time) const -> glm::quat;
};

struct NodePose {
	alignas(16) glm::quat rotation {1.0f, 0.0f, 0.0f, 0.0f};

	glm::vec3 translation {0.0f};
	// glm::vec3 scale {1.0f};	FUCK THE SCALE

	// uint8_t has_translation = false;
	// uint8_t has_rotation = false;

	float pad = 0.0f;
};

struct VOXEL_API AnimationClip {
	std::string name;
	float duration = 0.0f;
	std::vector<AnimationTrack> tracks;

	[[nodiscard]]
	auto sample(float time) const -> std::unordered_map<std::string, NodePose>;

	void sampleInto(float time, std::span<const int32_t> track_to_bone, std::span<BonePose> pose) const;

	[[nodiscard]]
	auto wrap(float time) const -> float {
		if (duration <= 0.0f) {
			return 0.0f;
		}
		const float wrapped = std::fmod(time, duration);
		return wrapped < 0.0f ? wrapped + duration : wrapped;
	}
};

class [[ToastAsset(
    Extension(".tanim"), Loader(raw), Name("Animation"), Icon("film"), Color("Purple"), Category("Visual"), Chip("ANIM"), ReadOnly
)]] VOXEL_API Animation : public assets::Asset {
public:
	static auto load(std::vector<u8> bytes) -> std::unique_ptr<Animation> { return std::make_unique<Animation>(bytes); }

	explicit Animation(std::span<const uint8_t> data);

	[[nodiscard]]
	auto type() const -> std::string_view override {
		return "animation";
	}

	[[nodiscard]]
	auto clip() const noexcept -> const AnimationClip& {
		return m_clip;
	}

	[[nodiscard]]
	static auto toBinary(const AnimationClip& clip) -> std::vector<uint8_t>;

private:
	AnimationClip m_clip;
};

}
