/**
 * @file post_process_volume.hpp
 * @author dario
 * @date 19/08/2026
 */

#pragma once
#include "renderer/fwd.hpp"
#include "renderer/settings/post_process_params.hpp"
#include "renderer/settings/post_process_profile.hpp"

#include <toast/world/volume.hpp>

namespace renderer {

class [[ToastNode, Icon("WorldEnvironment")]] VOXEL_API PostProcessVolume : public toast::Volume {
public:
	PostProcessVolume() { blendDistance(1.0f); }

	~PostProcessVolume() override = default;

	[[nodiscard]]
	auto extents() const noexcept -> const glm::vec3& {
		return m_extents;
	}

	[[nodiscard]]
	auto isEnabled() const noexcept -> bool {
		return m_enabled;
	}

	[[nodiscard]]
	auto params() const -> const renderer::PostProcessParams&;

	[[Reflect]]
	auto setParam(std::string_view name, float value) -> bool;

	[[Reflect]]
	auto setParamColor(std::string_view name, glm::vec3 value) -> bool;

	[[Reflect]]
	auto setParamOption(std::string_view name, std::string_view option) -> bool;

	[[Reflect]]
	auto getParam(std::string_view name) const -> float;

	[[Reflect]]
	auto getParamColor(std::string_view name) const -> glm::vec3;

	[[Reflect]]
	auto hasParam(std::string_view name) const -> bool;

	[[Reflect]]
	void resetParams();

	[[nodiscard]]
	auto influenceAt(const glm::vec3& camera_position) const -> float;

	auto evaluateTarget(const toast::VolumeTarget& target, float weight = 1.0f) -> bool override;

	void resetAccumulators() override;

private:
	[[nodiscard]]
	auto closestPointOnBounds(glm::vec3 point) const -> glm::vec3 override;

	void init();
	void end();
	void destroy();

	[[Reflect, Name("Enabled")]]
	bool m_enabled = true;

	[[Reflect, Name("Extents"), Unit("m"), Group("Shape")]] alignas(16) glm::vec3 m_extents = glm::vec3(10.0f);

	[[Reflect, Name("Profile")]]
	assets::Handle<PostProcessProfile> m_profile;

	void syncParams() const;

	mutable renderer::PostProcessParams m_params;
	mutable const PostProcessProfile* m_synced_profile = nullptr;
	mutable uint32_t m_synced_version = 0;

	float m_influence = 0.0f;

	bool m_registered_proxy = false;
};

}
