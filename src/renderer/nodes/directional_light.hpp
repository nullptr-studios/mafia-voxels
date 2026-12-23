/**
 * @file directional_light.hpp
 * @author Xein
 * @date 22 Jun 2026
 */

#pragma once
#include "light.hpp"
#include "renderer/fwd.hpp"

namespace renderer {
class [[ToastNode, Icon("DirectionalLight")]] VOXEL_API DirectionalLight : public Light {
public:
	DirectionalLight() { setLightType(LightType::directional); }

	~DirectionalLight() override = default;

	[[nodiscard]]
	auto angularDiameter() const -> float {
		return m_angular_diameter;
	}

private:
	[[Reflect, Name("Angular Diameter"), Unit("deg"), Range(0.0, 10.0), Group("Area")]]
	float m_angular_diameter = 0.53f;
};
}
