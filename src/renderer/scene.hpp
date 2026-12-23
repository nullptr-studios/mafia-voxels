/**
 * @file scene.hpp
 * @author Xein
 * @date 29 Nov 2026
 */

#pragma once

#include <glm/glm.hpp>
#include <optional>
#include <toast/types.hpp>

namespace toast {
class INodeOwner;
class Node;
class Node3D;
}

namespace renderer {

VOXEL_API void setPoseOverride(const toast::Node3D& node, const glm::mat4& world);
VOXEL_API void clearPoseOverride(const toast::Node3D& node);

[[nodiscard]]
VOXEL_API auto poseOverride(const toast::Node3D& node) -> std::optional<glm::mat4>;

VOXEL_API void setActiveCamera(const toast::INodeOwner& owner, toast::Node3D& camera);

VOXEL_API void clearActiveCamera(const toast::INodeOwner& owner, const toast::Node3D* only_if = nullptr);

[[nodiscard]]
VOXEL_API auto activeCamera(const toast::INodeOwner& owner) -> toast::Node3D*;

[[nodiscard]]
VOXEL_API auto drawnTransform(const toast::Node& node) -> std::optional<glm::mat4>;

[[nodiscard]]
VOXEL_API auto poseDelta(const toast::Node& node) -> glm::mat4;

}
