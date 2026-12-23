/**
 * @file viewport.hpp
 * @author Xein
 * @date 7 Dec 2026
 */

#pragma once

#include <glm/glm.hpp>
#include <toast/types.hpp>
#include <vector>

namespace toast {
class INodeOwner;
class Node;
}

namespace renderer {
class Camera;
}

namespace renderer::viewport {

VOXEL_API void setOwner(const toast::INodeOwner* owner);

VOXEL_API void setSecondaryOwner(const toast::INodeOwner* owner, const glm::mat4& transform, const toast::Node* hidden);

[[nodiscard]]
VOXEL_API auto secondaryOwner() -> const toast::INodeOwner*;

VOXEL_API void setOutlined(std::vector<u64> rids);

[[nodiscard]]
VOXEL_API auto isOutlined(u64 rid) -> bool;

VOXEL_API void setGameView(bool game_view);

VOXEL_API void setDebugDrawEnabled(bool enabled);

VOXEL_API void setCameraOverride(Camera* camera);

[[nodiscard]]
VOXEL_API auto activeCamera() -> Camera*;

[[nodiscard]]
VOXEL_API auto size() -> glm::vec2;

}
