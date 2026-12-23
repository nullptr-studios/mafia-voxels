#include "node_handles.hpp"

#include "renderer/nodes/light.hpp"
#include "renderer/nodes/light_gizmo.hpp"
#include "voxel/nodes/voxel_volume.hpp"
#include "voxel/voxel_constants.hpp"

#include <algorithm>
#include <cmath>
#include <toast/debug/node_handles.hpp>

namespace renderer {

namespace {

using toast::gizmo::SizeDrag;
using toast::gizmo::SizeHandle;

auto snapped(f32 value, f32 snap) -> f32 {
	return snap > 0.0001F ? std::round(value / snap) * snap : value;
}

auto handleOf(GizmoHandle handle) -> i8 {
	return static_cast<i8>(handle);
}

class LightHandles final : public toast::gizmo::INodeHandles {
public:
	auto collect(toast::Node& node, std::array<SizeHandle, toast::gizmo::k_max_size_handles>& out) -> u32 override {
		const auto [entries, count] = light_gizmo::handles(static_cast<Light&>(node));
		for (u32 i = 0; i < count; ++i) {
			out[i] = {handleOf(entries[i].handle), entries[i].local};
		}
		return count;
	}

	auto begin(toast::Node& node, i8 handle) -> glm::vec3 override {
		glm::vec3 start {0.0F};
		start[toast::gizmo::sizeAxis(handle)] =
		    light_gizmo::handleDistance(static_cast<Light&>(node), static_cast<GizmoHandle>(handle));
		return start;
	}

	void drag(toast::Node& node, i8 handle, const SizeDrag& step) override {
		const f32 growth = snapped(step.delta * toast::gizmo::sizeSign(handle), step.snap);
		light_gizmo::applyHandleDistance(
		    static_cast<Light&>(node), static_cast<GizmoHandle>(handle), step.start[toast::gizmo::sizeAxis(handle)] + growth
		);
	}

	auto field(toast::Node& node, i8 handle) -> const char* override {
		return light_gizmo::handleField(static_cast<Light&>(node), static_cast<GizmoHandle>(handle));
	}
};

class VolumeHandles final : public toast::gizmo::INodeHandles {
public:
	auto collect(toast::Node& node, std::array<SizeHandle, toast::gizmo::k_max_size_handles>& out) -> u32 override {
		const glm::vec3 half = glm::vec3(static_cast<voxel::VoxelVolume&>(node).sizeVoxels()) * voxel::k_voxel_size * 0.5F;
		u32 count = 0;
		for (const i8 handle :
		     {toast::gizmo::size_neg_x,
		      toast::gizmo::size_pos_x,
		      toast::gizmo::size_neg_y,
		      toast::gizmo::size_pos_y,
		      toast::gizmo::size_neg_z,
		      toast::gizmo::size_pos_z}) {
			glm::vec3 local = half;
			local[toast::gizmo::sizeAxis(handle)] += toast::gizmo::sizeSign(handle) * half[toast::gizmo::sizeAxis(handle)];
			out[count++] = {handle, local};
		}
		return count;
	}

	auto pivot(toast::Node& node) -> std::optional<glm::vec3> override {
		return glm::vec3(static_cast<voxel::VoxelVolume&>(node).sizeVoxels()) * voxel::k_voxel_size * 0.5F;
	}

	auto begin(toast::Node& node, i8 /*handle*/) -> glm::vec3 override {
		return glm::vec3(static_cast<voxel::VoxelVolume&>(node).sizeVoxels());
	}

	void drag(toast::Node& node, i8 handle, const SizeDrag& step) override {
		auto& volume = static_cast<voxel::VoxelVolume&>(node);
		const int axis = toast::gizmo::sizeAxis(handle);
		const f32 sign = toast::gizmo::sizeSign(handle);

		const auto start = static_cast<i32>(step.start[axis]);
		i32 voxels = 1;
		if (step.snap > 0.0001F) {
			voxels = std::max<i32>(1, static_cast<i32>(std::lround(step.snap / voxel::k_voxel_size)));
		}
		const auto grown =
		    static_cast<i32>(std::lround(step.delta * sign / (voxel::k_voxel_size * static_cast<f32>(voxels)))) * voxels;
		const i32 next = std::max(start + grown, 1);

		glm::ivec3 size = volume.sizeVoxels();
		size[axis] = next;
		volume.setSizeVoxels(size);

		glm::vec3 shift {0.0F};
		if (sign < 0.0F) {
			shift[axis] = -static_cast<f32>(next - start) * voxel::k_voxel_size;
		}
		volume.position = step.start_position + step.start_rotation * shift;
		volume.syncTransform();
	}

	auto field(toast::Node& /*node*/, i8 /*handle*/) -> const char* override { return "size"; }
};

}

void registerNodeHandles() {
	toast::gizmo::registerNodeHandles<Light>(std::make_unique<LightHandles>());
	toast::gizmo::registerNodeHandles<voxel::VoxelVolume>(std::make_unique<VolumeHandles>());
}

}
