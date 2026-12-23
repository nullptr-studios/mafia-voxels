/**
 * @file debris.hpp
 * @author Xein
 * @date 8 Dec 2026
 */

#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <span>
#include <toast/types.hpp>

namespace voxel {

inline constexpr f32 k_max_debris_speed = 40.0f;

struct DebrisSpawn {
	glm::vec3 position {};
	glm::quat rotation {1.0f, 0.0f, 0.0f, 0.0f};
	glm::vec3 velocity {};
	glm::vec3 angular_velocity {};
	u8 mask = 0;
	u8 material = 0;
	u32 albedo_roughness = 0;
	u8 metallic = 0;
	u8 reflectivity = 0;
	bool glass = false;
	u8 alpha = 255;
	u8 ior = 0;
	f32 emissive = 0.0f;
	f32 scale = 1.0f;
	f32 mass = 0.0f;
};

struct DebrisPush {
	glm::vec3 point {};
	f32 radius = 0.0f;
	f32 pressure = 0.0f;
	f32 falloff = 0.0f;
	f32 max_speed = 0.0f;
	f32 duration = 0.0f;
};

struct DebrisParams {
	glm::vec3 gravity {0.0f, -9.81f, 0.0f};
	f32 lifetime = 12.0f;
	f32 lifetime_jitter = 0.3f;
	f32 restitution = 0.3f;
	f32 friction = 0.5f;
	f32 max_spin = 20.0f;
	u32 max_particles = 16384;
};

namespace debris {

VOXEL_API void setParams(const DebrisParams& params);
VOXEL_API void spawn(std::span<const DebrisSpawn> spawns);
VOXEL_API void push(std::span<const DebrisPush> pushes);
VOXEL_API void step(u32 steps, f64 fixed_delta);
VOXEL_API void setDisplayAlpha(f32 alpha, f64 fixed_delta);
VOXEL_API void clear();

}

}
