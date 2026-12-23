/**
 * @file gpu_impl.hpp
 * @author Xein
 * @date 30 Nov 2026
 */

#pragma once

#include "renderer/gpu.hpp"

namespace renderer {

class VulkanCore;
class VulkanRenderer;

class GpuImpl final : public IGpu {
public:
	GpuImpl(const VulkanCore& core, VulkanRenderer& renderer) : m_core(core), m_renderer(renderer) { }

	auto instance() const noexcept -> vk::Instance override;
	auto physicalDevice() const noexcept -> vk::PhysicalDevice override;
	auto device() const noexcept -> vk::Device override;
	auto allocator() const noexcept -> VmaAllocator override;
	auto graphicsQueue() const noexcept -> vk::Queue override;
	auto graphicsSubmitMutex() const noexcept -> std::mutex& override;
	auto graphicsQueueFamily() const noexcept -> u32 override;
	auto computeQueueFamily() const noexcept -> u32 override;
	auto pipelineCache() const noexcept -> vk::PipelineCache override;
	auto rayTracingSupported() const noexcept -> bool override;
	auto meshShadersSupported() const noexcept -> bool override;
	auto fragmentShadingRateSupported() const noexcept -> bool override;
	auto dualSourceBlendSupported() const noexcept -> bool override;

	auto frame() const noexcept -> FrameInfo override;
	auto framesInFlight() const noexcept -> u32 override;
	auto frameIndex() const noexcept -> u32 override;
	auto descriptorPool() const noexcept -> vk::DescriptorPool override;
	auto frameUniformBuffer(u32 frame_index) const noexcept -> vk::Buffer override;
	auto frameUniformSize() const noexcept -> u64 override;

	auto sceneColorFormat() const noexcept -> vk::Format override;
	auto depthFormat() const noexcept -> vk::Format override;
	auto outputFormat() const noexcept -> vk::Format override;
	auto renderExtent() const noexcept -> vk::Extent2D override;
	auto outputExtent() const noexcept -> vk::Extent2D override;
	auto view(Target target) const noexcept -> vk::ImageView override;
	auto format(Target target) const noexcept -> vk::Format override;
	auto image(Target target) const noexcept -> vk::Image override;

	auto defaultTexture(DefaultTexture which) const noexcept -> vk::ImageView override;
	auto defaultSampler() const noexcept -> vk::Sampler override;

	void queueUpload(std::function<void(vk::CommandBuffer)> fn) override;

	auto shader(std::string_view uri) -> std::shared_ptr<const ShaderBlob> override;

private:
	const VulkanCore& m_core;
	VulkanRenderer& m_renderer;
};

}
