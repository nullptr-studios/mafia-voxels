/**
 * @file voxel.hpp
 * @author Xein
 * @date 27 Sep 2026
 */

#pragma once

#include <toast/types.hpp>
#include <toast/world/node_3d.hpp>

namespace voxel {

class [[ToastNode, Hidden, Interface]] VOXEL_API Voxel : public toast::Node3D { };

}
