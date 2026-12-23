/**
 * @file point_light.hpp
 * @author Xein
 * @date 22 Jun 2026
 */

#pragma once
#include "light.hpp"
#include "renderer/fwd.hpp"

namespace renderer {
class [[ToastNode, Icon("PointLight")]] VOXEL_API PointLight : public Light {
public:
	PointLight() { setLightType(LightType::point); }

	~PointLight() override = default;

	[[nodiscard]]
	auto attenuation() const -> float {
		return m_attenuation;
	}

	void setAttenuation(float range) { m_attenuation = std::max(range, 0.0f); }

private:
	[[Reflect, Unit("m"), Range(0, 1000)]]
	float m_attenuation = 10.0f;
};
}
