/**
 * @file light.hpp
 * @author Xein
 * @date 22 Jun 2026
 */

#pragma once
#include "renderer/fwd.hpp"

#include <algorithm>
#include <toast/world/node_3d.hpp>

namespace renderer {

enum class LightType : uint8_t {
	none,
	point,
	directional,
	spot,
	ambient,
};

enum class LightShape : uint8_t {
	point,
	sphere,
	capsule,
	disc,
	rect,
};

enum class LightShadowMode : uint8_t {
	shadow_map,
	marched,
	sampled,
};

class [[ToastNode, Hidden, Icon("PointLight")]] VOXEL_API Light : public toast::Node3D {
public:
	Light() = default;

	[[nodiscard]]
	auto lightType() const -> LightType {
		return m_light_type;
	}

	[[nodiscard]]
	auto color() const -> const glm::vec3& {
		return m_light_color;
	}

	[[nodiscard]]
	auto intensity() const -> float {
		return m_intensity;
	}

	[[nodiscard]]
	auto castsShadows() const -> bool {
		return m_cast_shadows;
	}

	[[nodiscard]]
	auto shadowResolutionScale() const -> float {
		return m_shadow_resolution_scale;
	}

	[[nodiscard]]
	auto shadowDistance() const -> float {
		return m_shadow_distance;
	}

	[[nodiscard]]
	auto cullDistance() const -> float {
		return m_cull_distance;
	}

	[[nodiscard]]
	auto shape() const -> LightShape {
		return m_shape;
	}

	[[nodiscard]]
	auto sourceRadius() const -> float {
		return m_source_radius;
	}

	[[nodiscard]]
	auto sourceLength() const -> float {
		return m_source_length;
	}

	[[nodiscard]]
	auto sourceWidth() const -> float {
		return m_source_width;
	}

	[[nodiscard]]
	auto shadowMode() const -> LightShadowMode {
		return m_shadow_mode;
	}

	void setSourceRadius(float radius) { m_source_radius = std::max(radius, 0.0f); }

	void setSourceLength(float length) { m_source_length = std::max(length, 0.0f); }

	void setSourceWidth(float width) { m_source_width = std::max(width, 0.0f); }

protected:
	void setLightType(LightType type) { m_light_type = type; }

private:
	void init();
	void end();
	void destroy();

	[[Reflect, Color]]
	glm::vec3 m_light_color = glm::vec3(1.0f, 1.0f, 1.0f);

	[[Reflect, Unit("lm")]]
	float m_intensity = 1.0f;

	[[Reflect, Name("Cast Shadows"), Group("Optimization")]]
	bool m_cast_shadows = true;

	[[Reflect, Name("Shadow Resolution Scale"), Range(0.1, 1.0), Group("Optimization")]]
	float m_shadow_resolution_scale = 1.0f;

	[[Reflect, Name("Shadow Distance"), Unit("m"), Group("Optimization")]]
	float m_shadow_distance = 60.0f;

	[[Reflect, Name("Cull Distance"), Unit("m"), Group("Optimization")]]
	float m_cull_distance = 0.0f;

	[[Reflect, Name("Shape"), Enum("Point", "Sphere", "Capsule", "Disc", "Rect"), Group("Area")]]
	LightShape m_shape = LightShape::point;

	[[Reflect, Name("Source Radius"), Unit("m"), Range(0.0, 10.0), Group("Area")]]
	float m_source_radius = 0.1f;

	[[Reflect, Name("Source Length"), Unit("m"), Range(0.0, 20.0), Group("Area")]]
	float m_source_length = 0.5f;

	[[Reflect, Name("Source Width"), Unit("m"), Range(0.0, 20.0), Group("Area")]]
	float m_source_width = 0.5f;

	[[Reflect, Name("Voxel Shadows"), Enum("Shadow Map", "Marched", "Sampled"), Group("Area")]]
	LightShadowMode m_shadow_mode = LightShadowMode::shadow_map;

	// not Reflect on purpose so applyFields cannot clobber it
	LightType m_light_type = LightType::none;

	bool m_registered_proxy = false;
};
}
