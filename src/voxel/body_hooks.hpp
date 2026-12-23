/**
 * @file body_hooks.hpp
 * @author Xein
 * @date 7 Dec 2026
 * @api VOXEL_API
 */

#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string_view>
#include <toast/types.hpp>

namespace voxel {

class VoxelNode;

using BodyHandle = u64;
using ShapeHandle = u64;

struct IBodyHooks {
	static constexpr std::string_view service_name = "voxel.body_hooks";

	virtual ~IBodyHooks() = default;

	virtual void registerNode(VoxelNode& node) = 0;
	virtual void unregisterNode(VoxelNode& node) = 0;

	virtual void addForce(BodyHandle body, glm::vec3 force, glm::vec3 offset) = 0;
	virtual void setLayers(BodyHandle body, u32 included, u32 excluded) = 0;
	virtual void sleep(BodyHandle body) = 0;
	virtual void wake(BodyHandle body) = 0;
	virtual void setTransform(BodyHandle body, glm::vec3 position, glm::quat rotation) = 0;
	virtual void setBodyEnabled(BodyHandle body, bool enabled) = 0;
	virtual void setShapeEnabled(ShapeHandle shape, bool enabled) = 0;

	virtual void drawBounds(const VoxelNode& node, glm::vec4 color, bool fill) = 0;
};

}
