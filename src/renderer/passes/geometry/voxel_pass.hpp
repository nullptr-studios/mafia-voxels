/**
 * @file voxel_pass.hpp
 * @author dario
 * @date 13/09/2026
 */

#pragma once

#include "renderer/core/descriptor_cache.hpp"
#include "renderer/core/prepare_job.hpp"
#include "renderer/passes.hpp"
#include "renderer/resources/hiz_pyramid.hpp"
#include "renderer/resources/post_process_target.hpp"
#include "renderer/resources/scene_descriptor_set.hpp"
#include "renderer/shaders/shader_layout.hpp"
#include "renderer/shaders/vulkan_pipeline.hpp"
#include "renderer/voxel/voxel_gpu_storage.hpp"

#include <array>
#include <chrono>
#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace renderer {
class VulkanCore;
class VoxelGpuStorage;
struct VoxelInstanceGpu;

class VoxelPass : public IRenderPass {
public:
	VoxelPass(const VulkanCore& core, vk::Format scene_format, vk::Format depth_format, vk::Extent2D extent);

	[[nodiscard]]
	auto stage() const -> RenderStage override {
		return RenderStage::gbuffer;
	}

	void update(uint32_t frame_index, float dt) override;
	void finishPrepare() override;

	[[nodiscard]]
	auto prepare(uint32_t frame_index) -> bool;

	void recordCellCull(vk::CommandBuffer cmd, uint32_t frame_index, vk::Extent2D scene_extent);

	void record(vk::CommandBuffer cmd, uint32_t frame_index, uint32_t image_index) override;

	[[nodiscard]]
	auto occlusionActive() const -> bool {
		return m_occlusion_active;
	}

	void recordOcclusion(vk::CommandBuffer cmd, uint32_t frame_index, vk::Extent2D scene_extent);

	void recordLate(vk::CommandBuffer cmd, uint32_t frame_index);

	[[nodiscard]]
	auto nearQuadDepthPass() const -> bool {
		return m_near_voxels > 0.0f && !m_mesh_shading;
	}

	void recordQuadDepth(vk::CommandBuffer cmd, uint32_t frame_index, bool late);

	void recordLighting(vk::CommandBuffer cmd, uint32_t frame_index, vk::Extent2D viewport);

	[[nodiscard]]
	auto giGatherActive() const noexcept -> bool {
		return m_gi_gather;
	}

	[[nodiscard]]
	auto giGatherPacked() const noexcept -> bool {
		return m_gi_gather && m_denoise_active;
	}

	void recordGiGather(vk::CommandBuffer cmd, uint32_t frame_index, vk::Extent2D viewport);

	[[nodiscard]]
	auto ambientRaysActive() const noexcept -> bool {
		return m_ambient_rays;
	}

	void recordAmbientTrace(vk::CommandBuffer cmd, uint32_t frame_index);

	void recordAmbient(vk::CommandBuffer cmd, uint32_t frame_index);

	void recordMarched(vk::CommandBuffer cmd, uint32_t frame_index);

	struct GlassDraw {
		float distance_squared = 0.0f;
		uint32_t instance = 0;
		uint32_t brick = 0;
		bool inside = false;
	};

	[[nodiscard]]
	auto glassScreenBounds() const -> std::optional<glm::vec4> {
		return m_glass_screen_bounds;
	}

	[[nodiscard]]
	auto glassDraws() const -> std::span<const GlassDraw> {
		return m_glass_count > 0 ? std::span<const GlassDraw>(m_glass_draws) : std::span<const GlassDraw> {};
	}

	void recordGlass(vk::CommandBuffer cmd, uint32_t frame_index, uint32_t first, uint32_t count);

	void recordGlassSurfaces(vk::CommandBuffer cmd, uint32_t frame_index);

	void recordGlassNearest(vk::CommandBuffer cmd, uint32_t frame_index);

	void setBackdropDepthValid(bool valid) noexcept { m_backdrop_depth_valid = valid; }

	void setNearestGlassValid(bool valid) noexcept { m_nearest_glass_valid = valid; }

	[[nodiscard]]
	auto denoiseActive() const -> bool {
		return m_denoise_active;
	}

	[[nodiscard]]
	auto spatialActive() const -> bool {
		return m_spatial_active;
	}

	void recordSpatial(vk::CommandBuffer cmd, uint32_t frame_index, vk::Extent2D viewport);

	void recordDenoiseTemporal(vk::CommandBuffer cmd, uint32_t frame_index);

	void recordDenoiseComposite(vk::CommandBuffer cmd, uint32_t frame_index);

	[[nodiscard]]
	auto marchedCompositeActive() const noexcept -> bool {
		return !m_denoise_active && (m_marched_lights || m_ambient_rays);
	}

	void recordMarchedComposite(vk::CommandBuffer cmd, uint32_t frame_index);

	void onTargetsRecreated();

	[[nodiscard]]
	auto name() const -> std::string_view override {
		return "Voxels";
	}

	static constexpr uint32_t k_max_instances = 4096;

	static constexpr uint32_t k_max_glass_bricks = 65536;

private:
	std::chrono::steady_clock::time_point m_last_limit_warning;

	struct PushConstants {
		uint32_t instance_index = 0;
		uint32_t bucket = 0;
		uint32_t mode = 0;
		uint32_t quad_capacity = 0;
		uint32_t hiz_levels = 0;
		uint32_t hiz_width = 0;
		uint32_t hiz_height = 0;
		uint32_t pad = 0;
	};

	static constexpr uint32_t k_draw_volume = 0;
	static constexpr uint32_t k_draw_cells = 1;

	struct CellCullPush {
		glm::mat4 view_projection {1.0f};
		glm::vec4 camera_near {0.0f};
		uint32_t total_cells = 0;
		uint32_t instance_count = 0;
		uint32_t phase = 0;
		uint32_t quad_capacity = 0;
		float near_voxels = 0.0f;
		uint32_t hiz_levels = 0;
		uint32_t hiz_width = 0;
		uint32_t hiz_height = 0;
	};

	struct HizView {
		glm::mat4 view_projection {1.0f};
	};

	static constexpr uint32_t k_cell_bucket_count = 17;
	static constexpr uint32_t k_late_list = k_cell_bucket_count;
	static constexpr uint32_t k_cell_draw_count = k_cell_bucket_count + 1;
	static constexpr uint32_t k_near_list = k_cell_draw_count;
	static constexpr uint32_t k_near_band_count = 4;
	static constexpr uint32_t k_retest_list = k_near_list + k_near_band_count;
	static constexpr uint32_t k_late_near_list = k_retest_list + 1;
	static constexpr uint32_t k_cell_list_count = k_late_near_list + 1;
	static constexpr uint32_t k_cell_offsets_word = k_cell_draw_count * 4;
	static constexpr uint32_t k_cell_cursors_word = k_cell_offsets_word + k_cell_list_count;
	static constexpr uint32_t k_near_dispatch_word = k_cell_cursors_word + k_cell_list_count;
	static constexpr uint32_t k_retest_dispatch_word = k_near_dispatch_word + 3;
	static constexpr uint32_t k_late_mesh_dispatch_word = k_retest_dispatch_word + 3;
	static constexpr uint32_t k_quad_draw_word = k_late_mesh_dispatch_word + 3;
	static constexpr uint32_t k_late_quad_draw_word = k_quad_draw_word + 4;
	static constexpr uint32_t k_near_task_word = k_late_quad_draw_word + 4;
	static constexpr uint32_t k_late_task_word = k_near_task_word + 3;
	static constexpr uint32_t k_occlusion_stats_word = k_late_task_word + 3;
	static constexpr uint32_t k_cell_args_words = k_occlusion_stats_word + 2;
	static constexpr uint32_t k_min_quad_capacity = 65536;
	static constexpr uint32_t k_max_coarse_dim = 1024;
	static constexpr uint32_t k_min_cell_capacity = 4096;

	struct CellBuffers {
		std::optional<vma::raii::Buffer> cells;
		std::optional<vma::raii::Buffer> classes;
		std::optional<vma::raii::Buffer> args;
		uint32_t capacity = 0;
		std::optional<vma::raii::Buffer> quads;
		uint32_t quad_capacity = 0;
		std::optional<vma::raii::Buffer> readback;
		bool measured = false;
		std::optional<vma::raii::Buffer> hiz_view;
	};

	struct LightingPushConstants {
		glm::mat4 inverse_view_projection {1.0f};
		glm::vec4 viewport {0.0f};
		glm::uvec4 lighting {0u};
		glm::uvec4 reuse {0u};
	};

	void createCells(const VulkanCore& core);
	void ensureCellCapacity(uint32_t frame_index, uint32_t cells);
	void ensureQuadCapacity(uint32_t frame_index, uint32_t quads);
	void afterCullWrites(vk::CommandBuffer cmd, uint32_t frame_index, sync::BarrierBatch& barriers);
	void recordNearQuads(vk::CommandBuffer cmd, uint32_t frame_index, bool late, bool depth_only);
	void recordReadback(vk::CommandBuffer cmd, uint32_t frame_index, sync::BarrierBatch& barriers);
	void updateOcclusionMode(uint32_t retest_cells, uint32_t listed_cells);
	void writeCellDescriptors(uint32_t frame_index);
	void writeHizDescriptors();
	void recordCellDraws(vk::CommandBuffer cmd, uint32_t frame_index);
	void bindMarched(vk::CommandBuffer cmd, uint32_t frame_index, const VulkanPipeline& pipeline);

	enum class Cull : uint8_t {
		back,
		front,
	};

	enum class Depth : uint8_t {
		conservative,
		exact,
	};

	struct Draw {
		uint32_t instance = 0;
		Cull cull = Cull::back;
		Depth depth = Depth::conservative;
	};

	void createInstanceBuffers(const VulkanCore& core);
	void createDescriptors(const VulkanCore& core, const ShaderReflection& reflection);
	void createLighting(const VulkanCore& core, vk::Format scene_format, vk::Extent2D extent);
	void createGlass(const VulkanCore& core, vk::Format scene_format, vk::Format depth_format, vk::Extent2D extent);
	enum class GlassStage : uint8_t {
		blend,
		surface,
		nearest
	};
	void recordGlassBricks(vk::CommandBuffer cmd, uint32_t frame_index, GlassStage stage, uint32_t first, uint32_t count);
	void prepareGlass(
	    uint32_t frame_index, const VoxelGpuStorage& storage, std::span<const VoxelInstanceGpu> instances, bool glass_ready
	);
	auto prepareInstances(uint32_t frame_index, bool glass_ready) -> bool;
	void clearInstances();
	[[nodiscard]]
	auto glassReady() const -> bool;

	void bindStorage(uint32_t frame_index, const std::shared_ptr<const VoxelGpuStorage>& storage);

	const VulkanCore* m_core = nullptr;
	ShaderLayout m_shader_layout;

	std::array<std::array<VulkanPipeline, 2>, 2> m_pipelines;

	SceneDescriptorSets m_scene_sets;

	std::vector<vk::raii::DescriptorSet> m_storage_sets;

	std::vector<vma::raii::Buffer> m_instance_buffers;
	VoxelBufferTable m_voxel_buffers;

	DescriptorCache<std::shared_ptr<const VoxelGpuStorage>> m_bound_storage;

	std::vector<Draw> m_draws;

	ShaderLayout m_cell_layout;
	VulkanPipeline m_cell_pipeline;
	VulkanPipeline m_mesh_pipeline;
	VulkanPipeline m_quad_pipeline;
	VulkanPipeline m_quad_depth_pipeline;
	VulkanPipeline m_mesh_quad_pipeline;
	PFN_vkCmdDrawMeshTasksIndirectEXT m_draw_mesh_tasks_indirect = nullptr;
	bool m_mesh_shading = false;
	std::vector<vk::raii::DescriptorSet> m_cell_sets;
	std::vector<CellBuffers> m_cell_buffers;

	bool m_cells_active = false;
	bool m_occlusion_active = false;

	enum class OcclusionMode : uint8_t {
		engaged,
		idle,
	};
	OcclusionMode m_occlusion_mode = OcclusionMode::engaged;
	uint32_t m_occlusion_low_frames = 0;
	uint32_t m_occlusion_idle_frames = 0;
	uint64_t m_frame_count = 0;
	uint64_t m_pyramid_frame = 0;
	uint32_t m_total_cells = 0;
	CellCullPush m_cull_push;
	HiZPyramid m_hiz;
	float m_near_voxels = 0.0f;

	ShaderLayout m_lighting_layout;
	VulkanPipeline m_lighting_pipeline;
	SceneDescriptorSets m_lighting_scene_sets;

	vk::raii::Sampler m_point_sampler = nullptr;
	std::vector<vk::raii::DescriptorSet> m_gbuffer_sets;

	std::vector<vk::raii::DescriptorSet> m_lighting_storage_sets;
	std::vector<vma::raii::Buffer> m_instance_bounds;
	std::vector<vma::raii::Buffer> m_ambient_grids;
	std::vector<std::pair<uint32_t, uint32_t>> m_grid_pairs;
	std::vector<uint32_t> m_grid_global;
	std::vector<uint32_t> m_grid_starts;
	std::vector<uint32_t> m_grid_last;
	std::vector<uint32_t> m_grid_indices;
	std::vector<uint64_t> m_grid_signatures;
	std::vector<VoxelInstanceGpu> m_instance_scratch;
	std::vector<glm::vec4> m_bounds_scratch;
	uint32_t m_shadow_instance_count = 0;

	DescriptorCache<std::array<vk::ImageView, 13>> m_bound_gbuffer;
	auto updateGbufferSet(uint32_t frame_index) -> bool;
	VulkanPipeline m_gi_gather_pipeline;
	bool m_gi_gather = false;
	bool m_gi_clipmap = false;
	VulkanPipeline m_spatial_pipeline;
	VulkanPipeline m_spatial_opaque_pipeline;
	VulkanPipeline m_marched_pipeline;
	VulkanPipeline m_ambient_pipeline;
	VulkanPipeline m_ambient_trace_pipeline;
	VulkanPipeline m_marched_composite_pipeline;
	bool m_spatial_active = false;
	bool m_scene_glass = false;
	bool m_backdrop_depth_valid = false;
	bool m_nearest_glass_valid = false;
	vk::raii::Sampler m_backdrop_sampler = nullptr;
	vk::raii::Sampler m_backdrop_depth_sampler = nullptr;
	DescriptorCache<std::array<vk::ImageView, 6>> m_bound_backdrop;
	LightingPushConstants m_lighting_push;

	std::vector<vma::raii::Buffer> m_fresh_regions;
	uint64_t m_region_generation = 0;

	struct DenoisePush {
		glm::mat4 inverse_view_projection {1.0f};
		glm::mat4 previous_view_projection {1.0f};
		glm::vec4 params {0.0f};
		glm::vec4 viewport {0.0f};
	};

	static constexpr vk::Format k_denoise_history_format = vk::Format::eR16G16B16A16Sfloat;
	static constexpr vk::Format k_denoise_luma_format = vk::Format::eR16G16Sfloat;
	static constexpr size_t k_denoise_bindings = 12;

	void writeFreshRegions(uint32_t frame_index, const VoxelGpuStorage& storage);
	void writeAmbientGrid(uint32_t frame_index, std::span<const glm::vec4> bounds);
	void createDenoise(const VulkanCore& core, vk::Format scene_format, vk::Extent2D extent);
	void createDenoiseTargets(vk::Extent2D extent);
	void bindDenoise(vk::CommandBuffer cmd, uint32_t frame_index, const VulkanPipeline& pipeline, float term);

	ShaderLayout m_denoise_layout;
	VulkanPipeline m_denoise_temporal_pipeline;
	VulkanPipeline m_denoise_composite_pipeline;
	vk::raii::Sampler m_linear_sampler = nullptr;
	std::vector<vk::raii::DescriptorSet> m_denoise_sets;
	DescriptorCache<std::array<vk::ImageView, k_denoise_bindings>> m_denoise_bound;
	std::array<std::array<PostProcessTarget, 2>, 2> m_denoise_history;
	PostProcessTarget m_denoise_luma;
	uint32_t m_denoise_parity = 0;
	bool m_denoise_valid = false;
	bool m_denoise_frame_valid = false;
	uint64_t m_denoise_sequence = 0;
	bool m_marched_lights = false;
	bool m_ambient_rays = false;
	bool m_denoise_active = false;

	struct GlassPush {
		uint32_t first = 0;
		uint32_t lit_surfaces = 0;
		uint32_t depth_test = 0;
		float reflection_reach = 0.0f;
		float reflection_roughness = 0.0f;
		uint32_t reflection_steps = 0;
		float reflection_thickness = 0.0f;
		float sun_reach = 0.0f;
		uint32_t inside = 0;
		uint32_t reverse = 0;
		uint32_t count = 0;
		uint32_t nearest_valid = 0;
		uint32_t cost_view = 0;
	};

	enum GlassVariant : uint8_t {
		glass_variant_plain = 0,
		glass_variant_traced = 1,
		glass_variant_screen = 2,
		glass_variant_debug = 3,
		glass_variant_count = 4,
	};

	ShaderLayout m_glass_layout;
	std::array<std::array<VulkanPipeline, 2>, glass_variant_count> m_glass_pipelines;
	std::array<VulkanPipeline, 2> m_glass_surface_pipelines;
	std::array<VulkanPipeline, 2> m_glass_nearest_pipelines;
	VulkanPipeline m_glass_surface_copy_pipeline;
	std::array<VulkanPipeline, glass_variant_debug> m_glass_far_pipelines;
	SceneDescriptorSets m_glass_scene_sets;
	std::vector<vk::raii::DescriptorSet> m_glass_sets;
	std::vector<vma::raii::Buffer> m_glass_buffers;
	std::vector<GlassDraw> m_glass_draws;
	uint32_t m_glass_count = 0;
	std::chrono::steady_clock::time_point m_last_glass_warning;
	std::optional<uint64_t> m_glass_key;
	std::optional<glm::vec4> m_glass_screen_bounds;

	bool m_cells_fit = true;
	bool m_job_instanced = false;
	PrepareJob m_instance_job;
};

}
