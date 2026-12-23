/**
 * @file gi_clipmap_pass.hpp
 * @author dario
 * @date 10/11/2026
 */

#pragma once

#include "renderer/core/descriptor_cache.hpp"
#include "renderer/core/gpu_sync.hpp"
#include "renderer/core/prepare_job.hpp"
#include "renderer/core/vulkan_common.hpp"
#include "renderer/gpu_types.hpp"
#include "renderer/lighting/gi_clip_math.hpp"
#include "renderer/lighting/gi_dirty_boxes.hpp"
#include "renderer/passes.hpp"
#include "renderer/resources/post_process_target.hpp"
#include "renderer/resources/scene_descriptor_set.hpp"
#include "renderer/shaders/shader_layout.hpp"
#include "renderer/shaders/vulkan_pipeline.hpp"
#include "renderer/voxel/voxel_gpu_storage.hpp"

#include <array>
#include <glm/glm.hpp>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <vector>

namespace renderer {
class VulkanCore;
class VoxelGpuStorage;
struct RenderFrame;

class GiClipmapPass : public IPostProcessPass {
public:
	static constexpr uint32_t k_max_levels = 6;
	static constexpr uint32_t k_max_tail = 5;
	static constexpr uint32_t k_faces = 6;

	void beginPrepare(uint32_t frame_index);
	void finishPrepare();

#if defined(TOAST_DEV_TOOLS)
	struct Stats {
		uint32_t levels = 0;
		uint32_t edits = 0;
		uint32_t edit_boxes = 0;
		uint32_t body_boxes = 0;
		bool history_lost = false;
		std::array<uint32_t, k_max_levels> boxes {};
		std::array<uint64_t, k_max_levels> cells {};
		std::array<uint64_t, k_max_levels> largest {};
		std::array<uint64_t, k_max_levels> queued {};
		std::array<bool, k_max_levels> whole {};
	};

	[[nodiscard]]
	auto stats() const -> Stats;
#endif

	GiClipmapPass(const VulkanCore& core, vk::Format scene_format, vk::Extent2D extent);

	[[nodiscard]]
	auto name() const -> std::string_view override {
		return "Radiance clipmap";
	}

	auto record(vk::CommandBuffer cmd, uint32_t frame_index, vk::ImageView source_view) -> vk::ImageView override;

	void onResize(vk::Extent2D extent) override;

	[[nodiscard]]
	auto publishedFrame() const -> vk::Buffer {
		return m_published.has_value() ? **m_published : vk::Buffer {};
	}

	[[nodiscard]]
	auto radianceViews() const -> std::array<vk::ImageView, k_max_levels * k_faces>;

	[[nodiscard]]
	auto ambientViews() const -> std::array<vk::ImageView, k_max_levels * k_faces>;

	[[nodiscard]]
	auto opacityViews() const -> std::array<vk::ImageView, k_max_levels>;

	[[nodiscard]]
	auto radianceSampler() const -> vk::Sampler {
		return *m_linear_sampler;
	}

private:
	struct FrameData {
		glm::mat4 inverse_view_projection {1.0f};
		glm::vec4 camera {0.0f};
		std::array<glm::vec4, k_max_levels> levels {};
		glm::uvec4 size {0u};
	};

	struct Face {
		std::optional<vma::raii::Image> image;
		std::optional<vk::raii::ImageView> storage_view;
		std::optional<vk::raii::ImageView> sampled_view;
		std::vector<vk::raii::ImageView> mip_views;
		sync::ImageState state;
	};

	struct Level {
		std::optional<vma::raii::Image> material;
		std::optional<vk::raii::ImageView> material_view;
		sync::ImageState material_state;
		std::optional<vma::raii::Image> emission;
		std::optional<vk::raii::ImageView> emission_view;
		sync::ImageState emission_state;
		std::optional<vma::raii::Image> opacity;
		std::optional<vk::raii::ImageView> opacity_view;
		std::optional<vk::raii::ImageView> opacity_all_view;
		std::vector<vk::raii::ImageView> opacity_mip_views;
		sync::ImageState opacity_state;
		std::array<Face, k_faces> faces;
		std::array<Face, k_faces> ambient;
		glm::ivec3 origin {0};
		bool needs_full = true;
		std::vector<gi_clip::Box> moving;
		std::vector<gi_clip::Box> pending;
		std::vector<gi_clip::Box> sweep;
		bool resweep = false;
	};

	static constexpr int64_t k_fill_budget_cells = 16384;
	static constexpr int64_t k_sweep_budget_cells = 65536;
	static constexpr double k_fill_target_ns = 2.0e6;
	static constexpr int64_t k_near_moving_cells = 8192;
	static constexpr int64_t k_fill_sample_cells = 4096;

	auto createPipelines(const VulkanCore& core) -> bool;
	void createLevels(uint32_t resolution, uint32_t levels);
	void markFull();
	void updateFillBudget(uint32_t frame_index);
	void unpublish(vk::CommandBuffer cmd);
	void gatherBodies(const RenderFrame& frame);
	void queueDirtyBoxes(const RenderFrame& frame);
	auto gatherLightChanges(const RenderFrame& frame, std::vector<glm::vec3>& boxes) -> bool;
	auto recordDebug(vk::CommandBuffer cmd, uint32_t frame_index, vk::ImageView source_view, uint32_t level, uint32_t mode)
	    -> vk::ImageView;

	const VulkanCore* m_core = nullptr;
	vk::Format m_scene_format = vk::Format::eUndefined;
	vk::Extent2D m_extent {};

	ShaderLayout m_fill_layout;
	VulkanPipeline m_fill_pipeline;
	std::vector<vk::raii::DescriptorSet> m_fill_sets;
	std::vector<vk::raii::DescriptorSet> m_storage_sets;
	VoxelBufferTable m_voxel_buffers;
	DescriptorCache<std::shared_ptr<const VoxelGpuStorage>> m_storage_bound;

	ShaderLayout m_inject_layout;
	VulkanPipeline m_inject_pipeline;
	SceneDescriptorSets m_inject_scene_sets;
	std::vector<vk::raii::DescriptorSet> m_inject_sets;

	ShaderLayout m_bounce_layout;
	VulkanPipeline m_bounce_pipeline;
	SceneDescriptorSets m_bounce_scene_sets;
	std::vector<vk::raii::DescriptorSet> m_bounce_sets;
	VulkanPipeline m_bounce_list_pipeline;
	std::optional<vma::raii::Buffer> m_bounce_list;

	ShaderLayout m_down_layout;
	VulkanPipeline m_down_pipeline;
	std::vector<vk::raii::DescriptorSet> m_down_sets;
	VulkanPipeline m_mip_pipeline;
	std::vector<vk::raii::DescriptorSet> m_mip_sets;
	uint32_t m_tail = 0;
	uint32_t m_frame = 0;

	ShaderLayout m_debug_layout;
	VulkanPipeline m_debug_pipeline;
	PostProcessTarget m_debug_target;
	std::vector<vk::raii::DescriptorSet> m_debug_sets;
	DescriptorCache<std::array<vk::ImageView, 4>> m_debug_bound;

	vk::raii::Sampler m_point_sampler = nullptr;
	vk::raii::Sampler m_linear_sampler = nullptr;
	std::optional<vma::raii::Buffer> m_published;
	bool m_published_valid = false;
	std::optional<vma::raii::Image> m_dummy;
	std::optional<vk::raii::ImageView> m_dummy_view;
	std::vector<vma::raii::Buffer> m_frame_data;

	vk::raii::QueryPool m_fill_queries = nullptr;
	double m_ns_per_tick = 0.0;
	uint64_t m_tick_mask = 0;
	std::vector<int64_t> m_fill_query_cells;
	double m_fill_ns_per_cell = 0.0;
	double m_fill_scale = 1.0;

	std::array<Level, k_max_levels> m_levels;
	uint32_t m_resolution = 0;
	uint32_t m_level_count = 0;
	float m_cell = 0.0f;

	GiDirtyBoxes m_dirty_boxes;

	struct Body {
		glm::mat4 model {1.0f};
		glm::vec4 bounds {0.0f};
	};

	struct TrackedBody {
		Body filled;
		Body seen;
		uint32_t flying = 0;
		uint64_t gather = 0;
	};

	static constexpr size_t k_max_body_boxes = 256;
	static constexpr uint32_t k_flying_refill_frames = 8;
	std::unordered_map<uint64_t, TrackedBody> m_bodies;
	uint64_t m_body_gather = 0;
	std::vector<glm::vec3> m_body_boxes;
#if defined(TOAST_DEV_TOOLS)
	uint32_t m_queued_body_boxes = 0;
#endif

	static constexpr uint32_t k_relight_levels = 2;
	static constexpr size_t k_inject_lights = 64;
	static constexpr size_t k_max_light_boxes = 16;
	std::array<DirectionalLightData, k_max_directional_lights> m_last_suns {};
	uint32_t m_last_sun_count = 0;
	std::vector<GpuLight> m_last_lights;

	PrepareJob m_prepare_job;

#if defined(TOAST_DEV_TOOLS)
	mutable std::mutex m_stats_mutex;
	Stats m_stats;
#endif
};

}
