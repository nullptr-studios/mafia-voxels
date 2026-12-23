/**
 * @file voxel_trace_scene.hpp
 * @author Xein
 * @date 08 Dec 2026
 */

#pragma once

#include "renderer/core/vulkan_common.hpp"
#include "renderer/raytracing/ray_tracing_scene.hpp"
#include "renderer/voxel/voxel_gpu_storage.hpp"

#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace renderer {
class VulkanCore;
class VoxelBlasCache;

class VoxelTraceScene {
public:
	struct Volume {
		VoxelInstanceGpu instance;
		glm::vec4 bounds {0.0f};
		bool glass = false;
		glm::uvec3 voxel_dims {0};
	};

	static constexpr uint32_t k_max_volumes = 4096;
	static constexpr uint32_t k_grid_dim = 32;
	static constexpr uint32_t k_max_cells_per_volume = 64;
	static constexpr uint32_t k_max_entries = 131072;
	static constexpr uint32_t k_header_words = 16;
	static constexpr uint32_t k_grid_words =
	    k_header_words + (2 * k_grid_dim * k_grid_dim * k_grid_dim) + k_max_entries + (2 * k_max_volumes);

	static constexpr uint8_t k_mask_volume = 0x02;
	static constexpr uint8_t k_mask_glass = 0x04;

	VoxelTraceScene(const VulkanCore& core, uint32_t frames_in_flight);

	void update(uint32_t frame_index, std::vector<Volume>& volumes, glm::vec3 camera_position, float cell_size);

	auto prepareRayQueryInstances(uint32_t frame_index, const VoxelBlasCache* bricks, const VoxelGpuStorage* storage) -> bool;

	void recordRayQueryInstances(vk::CommandBuffer cmd, RayTracingScene& scene);

	[[nodiscard]]
	auto volumeBuffer(uint32_t frame_index) const -> vk::Buffer {
		return *m_frames[frame_index].volumes;
	}

	[[nodiscard]]
	auto boundsBuffer(uint32_t frame_index) const -> vk::Buffer {
		return *m_frames[frame_index].bounds;
	}

	[[nodiscard]]
	auto gridBuffer(uint32_t frame_index) const -> vk::Buffer {
		return *m_frames[frame_index].grid;
	}

	[[nodiscard]]
	auto brickBaseBuffer(uint32_t frame_index) const -> vk::Buffer {
		return *m_frames[frame_index].brick_bases;
	}

	[[nodiscard]]
	auto volumes() const noexcept -> std::span<const Volume> {
		return m_volumes;
	}

	[[nodiscard]]
	auto volumeCount() const noexcept -> uint32_t {
		return static_cast<uint32_t>(m_volumes.size());
	}

private:
	struct FrameResources {
		vma::raii::Buffer volumes = nullptr;
		vma::raii::Buffer bounds = nullptr;
		vma::raii::Buffer grid = nullptr;
		vma::raii::Buffer brick_bases = nullptr;
		std::optional<uint64_t> grid_signature;
	};

	void writeGrid(FrameResources& frame, glm::vec3 camera_position, float cell_size);
	void createUnitBox();

	const VulkanCore* m_core = nullptr;
	std::vector<FrameResources> m_frames;
	std::vector<Volume> m_volumes;
	std::vector<RayTracingScene::Instance> m_query_instances;
	std::vector<uint32_t> m_cell_counts;
	std::vector<uint32_t> m_cell_cursor;
	std::vector<uint32_t> m_far;
	std::vector<uint32_t> m_glass;
	std::vector<std::pair<glm::ivec3, glm::ivec3>> m_spans;
	std::vector<uint32_t> m_entries;

	std::optional<vma::raii::Buffer> m_box_aabb;
	std::optional<vma::raii::Buffer> m_box_storage;
	std::optional<vma::raii::Buffer> m_box_scratch;
	vk::raii::AccelerationStructureKHR m_box = nullptr;
	vk::DeviceAddress m_box_address = 0;
	bool m_box_built = false;
};

}
