/**
 * @file voxel_blas_cache.hpp
 * @author Xein
 * @date 08 Dec 2026
 */

#pragma once

#include "renderer/core/vulkan_common.hpp"
#include "renderer/voxel/voxel_gpu_storage.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace renderer {
class VulkanCore;

class VoxelBlasCache {
public:
	static constexpr uint32_t k_unit_box_bricks = 8;
	static constexpr uint32_t k_pool_bricks = 1u << 22;
	static constexpr uint64_t k_evict_frames = 240;
	static constexpr uint32_t k_instance_bricks = 1u << 23;
	static constexpr uint32_t k_instance_glass = 1u << 22;

	struct Lookup {
		vk::DeviceAddress opaque = 0;
		vk::DeviceAddress glass = 0;
		uint32_t opaque_base = 0;
		uint32_t glass_base = 0;
	};

	struct Stats {
		uint32_t blases = 0;
		uint64_t bricks = 0;
		uint64_t bytes = 0;
		uint32_t builds = 0;
		uint32_t built_bricks = 0;
		uint32_t stale = 0;
		uint32_t waiting = 0;
		uint32_t pool_used = 0;
		uint32_t pool_full = 0;
	};

	VoxelBlasCache(const VulkanCore& core, uint32_t frames_in_flight);

	void update(
	    vk::CommandBuffer cmd, uint32_t frame_index, const VoxelGpuStorage& storage, std::span<const uint32_t> records,
	    uint32_t budget
	);
	void prepare(uint32_t frame_index, const VoxelGpuStorage& storage, std::span<const uint32_t> records, uint32_t budget);
	void record(vk::CommandBuffer cmd, uint32_t frame_index);

	[[nodiscard]]
	auto lookup(uint64_t node_rid) const -> const Lookup*;

	[[nodiscard]]
	auto poolBuffer() const -> vk::Buffer {
		return *m_pool;
	}

	[[nodiscard]]
	auto stats() const -> Stats;

private:
	struct Blas {
		vma::raii::Buffer storage = nullptr;
		vk::raii::AccelerationStructureKHR handle = nullptr;
		vk::DeviceAddress address = 0;
		uint32_t base = 0;
		uint32_t count = 0;
		vk::DeviceSize bytes = 0;
	};

	struct Entry {
		std::shared_ptr<const VoxelBrickList> built;
		std::optional<Blas> opaque;
		std::optional<Blas> glass;
		Lookup lookup;
		uint64_t checked = 0;
		bool usable = false;
		bool stale = false;
		uint64_t last_used = 0;
	};

	struct FrameResources {
		std::optional<vma::raii::Buffer> staging;
		vk::DeviceSize staging_size = 0;
		std::optional<vma::raii::Buffer> scratch;
		vk::DeviceSize scratch_size = 0;
		std::vector<Blas> retired;
	};

	struct Job {
		uint64_t node_rid = 0;
		std::shared_ptr<const VoxelBrickList> list;
		bool required = false;
		size_t dead = 0;
	};

	void retire(FrameResources& frame, Entry& entry);
	auto allocate(uint32_t count) -> std::optional<uint32_t>;
	void release(uint32_t base, uint32_t count);
	auto createBlas(uint32_t count, vk::DeviceSize& scratch_size) -> std::optional<Blas>;

	const VulkanCore* m_core = nullptr;
	std::vector<FrameResources> m_frames;
	std::unordered_map<uint64_t, Entry> m_entries;
	std::vector<Job> m_jobs;
	std::vector<vk::AccelerationStructureGeometryKHR> m_geometries;
	std::vector<vk::AccelerationStructureBuildGeometryInfoKHR> m_infos;
	std::vector<vk::AccelerationStructureBuildRangeInfoKHR> m_ranges;
	std::vector<vk::BufferCopy> m_copies;
	std::optional<uint32_t> m_pending_frame;

	vma::raii::Buffer m_pool = nullptr;
	std::map<uint32_t, uint32_t> m_free;
	uint32_t m_pool_used = 0;
	uint64_t m_frame = 0;

	mutable std::mutex m_stats_mutex;
	Stats m_stats;
};

}
