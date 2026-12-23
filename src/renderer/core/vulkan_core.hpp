/**
 * @file vulkan_core.hpp
 * @author Xein
 * @date 29 Nov 2026
 */

#pragma once

#include "renderer/compute/async_compute.hpp"
#include "renderer/core/vulkan_common.hpp"

#include <algorithm>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <renderdoc/renderdoc_app.h>
#include <span>
#include <string_view>
#include <vector>

namespace renderer {

enum class RayTracingMode : uint8_t;

enum class NsightMode : uint8_t {
	none,
	graphics_capture,
	gpu_trace
};

struct DeviceScore {
	int total = 0;
	int device_type = 0;
	int memory = 0;
	int limits = 0;
	int features = 0;
	int extensions = 0;
	int vulkan_support = 0;
	int queue_support = 0;

	int graphics_idx = -1;
	int compute_idx = -1;
	int transfer_idx = -1;

	std::vector<std::string> missing_extensions;

	[[nodiscard]]
	auto toString() const noexcept -> std::string;
};

class VulkanCore {
public:
	VulkanCore(
	    std::span<const char* const> required_instance_extensions, std::span<const char* const> required_device_extensions = {}
	) noexcept;
	~VulkanCore() = default;

	VulkanCore(const VulkanCore&) = delete;
	auto operator=(const VulkanCore&) -> VulkanCore& = delete;

	[[nodiscard]]
	auto getInstance() const noexcept -> const vk::raii::Instance& {
		return m_instance;
	}

	[[nodiscard]]
	auto getDevice() const noexcept -> const vk::raii::Device& {
		return m_device;
	}

	[[nodiscard]]
	auto getPhysicalDevice() const noexcept -> const vk::raii::PhysicalDevice& {
		return m_physical_device;
	}

	[[nodiscard]]
	auto getAllocator() const noexcept -> const vma::raii::Allocator& {
		return *m_allocator;
	}

	[[nodiscard]]
	auto getGraphicsQueueFamilyIndex() const noexcept -> uint32_t {
		return m_graphics_queue_family_index;
	}

	[[nodiscard]]
	auto getComputeQueueFamilyIndex() const noexcept -> uint32_t {
		return m_compute_queue_family_index;
	}

	[[nodiscard]]
	auto getTransferQueueFamilyIndex() const noexcept -> uint32_t {
		return m_transfer_queue_family_index;
	}

	[[nodiscard]]
	auto getGraphicsQueue() const noexcept -> vk::Queue {
		return m_graphics_queue;
	}

	[[nodiscard]]
	auto getComputeQueue() const noexcept -> vk::Queue {
		return m_compute_queue;
	}

	[[nodiscard]]
	auto getTransferQueue() const noexcept -> vk::Queue {
		return m_transfer_queue;
	}

	[[nodiscard]]
	auto getRenderDocAPI() const noexcept -> const RENDERDOC_API_1_6_0* {
		return rdoc_api;
	}

	[[nodiscard]]
	auto isRayTracingSupported() const noexcept -> bool {
		return m_ray_tracing_supported;
	}

	[[nodiscard]]
	auto rayTracingReason() const noexcept -> std::string_view {
		return m_ray_tracing_reason;
	}

	[[nodiscard]]
	auto rayTracingStartupMode() const noexcept -> RayTracingMode {
		return m_ray_tracing_startup_mode;
	}

	[[nodiscard]]
	auto isMeshShaderSupported() const noexcept -> bool {
		return m_mesh_shader_supported;
	}

	[[nodiscard]]
	auto isFragmentShadingRateSupported() const noexcept -> bool {
		return m_fragment_shading_rate_supported;
	}

	/// TOAST_PIPELINE_STATS=1 on a validation build with VK_KHR_pipeline_executable_properties: every pipeline logs its
	[[nodiscard]]
	auto isPipelineStatsEnabled() const noexcept -> bool {
		return m_pipeline_stats_enabled;
	}

	[[nodiscard]]
	auto dlssExtensionsEnabled() const noexcept -> bool {
		return m_dlss_extensions_enabled;
	}

	[[nodiscard]]
	auto dlssReason() const noexcept -> std::string_view {
		return m_dlss_reason;
	}

	[[nodiscard]]
	auto isDepthClampSupported() const noexcept -> bool {
		return m_depth_clamp_supported;
	}

	[[nodiscard]]
	auto isDualSourceBlendSupported() const noexcept -> bool {
		return m_dual_source_blend_supported;
	}

	[[nodiscard]]
	auto meshMultiviewViews() const noexcept -> uint32_t {
		return m_mesh_multiview_views;
	}

	[[nodiscard]]
	auto getBufferAddress(vk::Buffer buffer) const -> vk::DeviceAddress {
		vk::BufferDeviceAddressInfo info {};
		info.buffer = buffer;
		return m_device.getBufferAddress(info);
	}

	[[nodiscard]]
	auto getScratchAllocationSize(vk::DeviceSize needed) const noexcept -> vk::DeviceSize {
		return needed + std::max(m_as_scratch_alignment, 1u);
	}

	[[nodiscard]]
	auto getAlignedScratchAddress(vk::Buffer buffer) const -> vk::DeviceAddress {
		const auto alignment = static_cast<vk::DeviceAddress>(std::max(m_as_scratch_alignment, 1u));
		return (getBufferAddress(buffer) + alignment - 1) & ~(alignment - 1);
	}

	[[nodiscard]]
	auto isMemoryBudgetSupported() const noexcept -> bool {
		return m_memory_budget_supported;
	}

	[[nodiscard]]
	auto isUnusedAttachmentsSupported() const noexcept -> bool {
		return m_unused_attachments_supported;
	}

	[[nodiscard]]
	auto isFrameBoundarySupported() const noexcept -> bool {
		return m_frame_boundary_supported;
	}

	[[nodiscard]]
	auto isTextureSharingSupported() const noexcept -> bool {
		return m_texture_sharing_supported;
	}

	[[nodiscard]]
	auto getNsightMode() const noexcept -> NsightMode {
		return m_nsight_mode;
	}

#if defined(_WIN32) && defined(TOAST_DEV_TOOLS)
	void activateNsightGpuTraceIfNeeded() const;
#endif

	[[nodiscard]]
	auto validationEnabled() const noexcept -> bool {
		return m_validation_enabled;
	}

	[[nodiscard]]
	auto debugUtilsEnabled() const noexcept -> bool {
		return m_debug_utils_enabled;
	}

	[[nodiscard]]
	auto supportsSamplerAnisotropy() const noexcept -> bool {
		return m_sampler_anisotropy_supported;
	}

	[[nodiscard]]
	auto maxSamplerAnisotropy() const noexcept -> float {
		return m_max_sampler_anisotropy;
	}

	[[nodiscard]]
	auto getPipelineCache() const noexcept -> const vk::raii::PipelineCache& {
		return m_pipeline_cache;
	}

	void loadPipelineCache() const;

	void savePipelineCache() const;

	void updateTracyMemory() const;

	[[nodiscard]]
	auto asyncCompute() const noexcept -> AsyncCompute& {
		return *m_async_compute;
	}

	[[nodiscard]]
	auto transferSubmitMutex() const noexcept -> std::mutex& {
		return m_transfer_submit_mutex;
	}

	void reportDeviceLost(std::string_view where) const noexcept;

	[[nodiscard]]
	static auto checkpointMarker(char kind, std::string_view name, std::string_view detail = {}) -> const char*;

	static void checkpoint(vk::CommandBuffer cmd, const char* marker) noexcept;

	// TODO UI system should submit on the render thread
	[[nodiscard]]
	auto graphicsSubmitMutex() const noexcept -> std::mutex& {
		return m_graphics_submit_mutex;
	}

private:
	void createInstance(std::span<const char* const> required_instance_extensions, bool validate_ray_query);
	void pickPhysicalDevice(std::span<const char* const> required_device_extensions);
	void createLogicalDeviceAndAllocator(std::span<const char* const> required_device_extensions);

	[[nodiscard]]
	auto calculateDeviceScore(const vk::PhysicalDevice& device, std::span<const char* const> required_device_extensions)
	    -> DeviceScore;

	[[nodiscard]]
	auto checkValidationLayerSupport() -> bool;

	[[nodiscard]]
	static auto checkInstanceExtensionSupport(std::string_view extension) -> bool;

#if defined(_WIN32)
	void initializeNsightActivity();
#endif

	vk::raii::Context m_context;
	vk::raii::Instance m_instance = nullptr;
	vk::raii::DebugUtilsMessengerEXT m_debug_messenger = nullptr;    ///< Set when validation is on, in any build

	vk::raii::PhysicalDevice m_physical_device = nullptr;
	vk::raii::Device m_device = nullptr;
	vk::raii::PipelineCache m_pipeline_cache = nullptr;
	std::unique_ptr<AsyncCompute> m_async_compute;

	std::optional<vma::raii::Allocator> m_allocator;

	uint32_t m_graphics_queue_family_index = std::numeric_limits<uint32_t>::max();
	uint32_t m_compute_queue_family_index = std::numeric_limits<uint32_t>::max();
	uint32_t m_transfer_queue_family_index = std::numeric_limits<uint32_t>::max();

	uint32_t m_transfer_queue_index = 0;

	vk::Queue m_graphics_queue = nullptr;
	vk::Queue m_compute_queue = nullptr;
	vk::Queue m_transfer_queue = nullptr;

	float m_max_sampler_anisotropy = 1.0f;

	uint32_t m_as_scratch_alignment = 0;

	mutable std::mutex m_graphics_submit_mutex;
	mutable std::mutex m_transfer_submit_mutex;

	RENDERDOC_API_1_6_0* rdoc_api = nullptr;

	mutable NsightMode m_nsight_mode = NsightMode::none;
	mutable bool m_nsight_gputrace_activated = false;

	bool m_frame_boundary_supported = false;
	bool m_memory_budget_supported = false;
	bool m_device_fault_supported = false;
	bool m_checkpoints_enabled = false;
	bool m_diagnostics_config_enabled = false;
	bool m_pageable_memory_supported = false;
	bool m_unused_attachments_supported = false;

	bool m_texture_sharing_supported = false;

	bool m_ray_tracing_supported = false;
	RayTracingMode m_ray_tracing_startup_mode {};
	bool m_mesh_shader_supported = false;
	bool m_fragment_shading_rate_supported = false;
	bool m_pipeline_stats_enabled = false;
	std::string_view m_ray_tracing_reason = "not probed";

	uint32_t m_mesh_multiview_views = 0;

	bool m_dlss_extensions_enabled = false;
	std::string m_dlss_reason = "not probed";

	bool m_depth_clamp_supported = false;
	bool m_dual_source_blend_supported = false;
	bool m_sampler_anisotropy_supported = false;

	bool m_validation_enabled = false;
	bool m_debug_utils_enabled = false;
};
}
