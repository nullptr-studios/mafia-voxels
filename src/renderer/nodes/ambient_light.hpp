/**
 * @file ambient_light.hpp
 * @author Xein
 * @date 22 Jun 2026
 */

#pragma once
#include "light.hpp"
#include "renderer/assets/environment_map.hpp"
#include "renderer/fwd.hpp"

namespace renderer {
class [[ToastNode, Icon("Environment")]] VOXEL_API AmbientLight : public Light {
public:
	AmbientLight() { setLightType(LightType::ambient); }

	~AmbientLight() override = default;

	[[nodiscard]]
	auto environmentMapUid() const noexcept -> toast::UID {
		return m_environment_map.uid();
	}

private:
	[[Reflect, Name("Environment Map")]]
	assets::Handle<EnvironmentMap> m_environment_map;
};
}
