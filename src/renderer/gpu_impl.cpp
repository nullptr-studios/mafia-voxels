#include "renderer/gpu_impl.hpp"

#include "renderer/core/vulkan_core.hpp"
#include "renderer/shaders/shader_cache.hpp"
#include "renderer/vulkan_renderer.hpp"

#include <cstring>
#include <toast/assets/assets.hpp>
#include <toast/log.hpp>

namespace renderer {

auto GpuImpl::instance() const noexcept -> vk::Instance {
	return *m_core.getInstance();
}

auto GpuImpl::physicalDevice() const noexcept -> vk::PhysicalDevice {
	return *m_core.getPhysicalDevice();
}

auto GpuImpl::device() const noexcept -> vk::Device {
	return *m_core.getDevice();
}

auto GpuImpl::allocator() const noexcept -> VmaAllocator {
	return static_cast<VmaAllocator>(*m_core.getAllocator());
}

auto GpuImpl::graphicsSubmitMutex() const noexcept -> std::mutex& {
	return m_core.graphicsSubmitMutex();
}

auto GpuImpl::graphicsQueue() const noexcept -> vk::Queue {
	return m_core.getGraphicsQueue();
}

auto GpuImpl::graphicsQueueFamily() const noexcept -> u32 {
	return m_core.getGraphicsQueueFamilyIndex();
}

auto GpuImpl::computeQueueFamily() const noexcept -> u32 {
	return m_core.getComputeQueueFamilyIndex();
}

auto GpuImpl::pipelineCache() const noexcept -> vk::PipelineCache {
	return *m_core.getPipelineCache();
}

auto GpuImpl::rayTracingSupported() const noexcept -> bool {
	return m_core.isRayTracingSupported();
}

auto GpuImpl::meshShadersSupported() const noexcept -> bool {
	return m_core.isMeshShaderSupported();
}

auto GpuImpl::fragmentShadingRateSupported() const noexcept -> bool {
	return m_core.isFragmentShadingRateSupported();
}

auto GpuImpl::dualSourceBlendSupported() const noexcept -> bool {
	return m_core.isDualSourceBlendSupported();
}

auto GpuImpl::frame() const noexcept -> FrameInfo {
	FrameInfo info;
	const RenderFrame* frame = m_renderer.renderingFrame();
	if (frame == nullptr) {
		return info;
	}
	const FrameUBO& data = frame->frame_data;
	info.valid = true;
	info.view = data.view;
	info.projection = data.projection;
	info.view_projection = data.view_projection;
	info.jittered_view_projection = data.jittered_view_projection;
	info.previous_view_projection = data.previous_view_projection;
	info.camera_position = data.camera_position;
	info.near_plane = frame->near_plane;
	info.time = data.time;
	info.render_mode = data.render_mode_pad.x;
	info.capture = frame->probe_capture_index >= 0 || frame->irradiance_capture_index >= 0;
	info.directional_light_count = std::min(data.directional_light_count_pad.x, k_max_directional_lights);
	for (u32 i = 0; i < info.directional_light_count; ++i) {
		info.marched_lights = info.marched_lights || data.directional_lights[i].direction.w > 0.0F;
	}
	for (const GpuLight& light : frame->lights) {
		info.marched_lights = info.marched_lights || light.shape.w > 0.5F;
		info.sampled_lights = info.sampled_lights || light.shape.w > 1.5F;
	}
	const vk::Extent2D extent = m_renderer.renderExtent();
	info.width = extent.width;
	info.height = extent.height;
	return info;
}

auto GpuImpl::framesInFlight() const noexcept -> u32 {
	return VulkanRenderer::k_frames_in_flight;
}

auto GpuImpl::frameIndex() const noexcept -> u32 {
	return m_renderer.currentFrameIndex();
}

auto GpuImpl::descriptorPool() const noexcept -> vk::DescriptorPool {
	return m_renderer.getDescriptorPoolHandle();
}

auto GpuImpl::frameUniformBuffer(u32 frame_index) const noexcept -> vk::Buffer {
	if (frame_index >= VulkanRenderer::k_frames_in_flight) {
		return {};
	}
	const auto* resources = m_renderer.getFrameUBORes(frame_index);
	return resources != nullptr && resources->gpu_buffer.has_value() ? **resources->gpu_buffer : vk::Buffer {};
}

auto GpuImpl::frameUniformSize() const noexcept -> u64 {
	return sizeof(FrameUBO);
}

auto GpuImpl::sceneColorFormat() const noexcept -> vk::Format {
	return m_renderer.getSceneColorFormat();
}

auto GpuImpl::depthFormat() const noexcept -> vk::Format {
	return m_renderer.getDepthFormat();
}

auto GpuImpl::outputFormat() const noexcept -> vk::Format {
	return m_renderer.getOutputTarget().getColorFormat();
}

auto GpuImpl::renderExtent() const noexcept -> vk::Extent2D {
	return m_renderer.renderExtent();
}

auto GpuImpl::outputExtent() const noexcept -> vk::Extent2D {
	return m_renderer.getOutputTarget().getExtent();
}

auto GpuImpl::view(Target target) const noexcept -> vk::ImageView {
	switch (target) {
		case Target::scene_color: return m_renderer.getSceneColorView();
		case Target::depth: return m_renderer.getDepthView();
		case Target::opaque_depth: return m_renderer.getOpaqueDepthView();
		case Target::scene_normal: return m_renderer.getSceneNormalView();
		case Target::scene_indirect: return m_renderer.getSceneIndirectView();
		case Target::scene_motion: return m_renderer.getSceneMotionView();
		case Target::ambient_specular: return m_renderer.getSceneAmbientSpecularView();
	}
	return {};
}

auto GpuImpl::format(Target target) const noexcept -> vk::Format {
	switch (target) {
		case Target::scene_color: return m_renderer.getSceneColorFormat();
		case Target::depth:
		case Target::opaque_depth: return m_renderer.getDepthFormat();
		case Target::scene_normal: return k_scene_normal_format;
		case Target::scene_indirect: return k_scene_indirect_format;
		case Target::scene_motion: return k_scene_motion_format;
		case Target::ambient_specular: return k_scene_ambient_specular_format;
	}
	return vk::Format::eUndefined;
}

auto GpuImpl::image(Target target) const noexcept -> vk::Image {
	switch (target) {
		case Target::scene_color: return m_renderer.getSceneColorImage();
		case Target::depth:
		case Target::opaque_depth: return m_renderer.getDepthImage();
		case Target::scene_normal: return m_renderer.getSceneNormalImage();
		case Target::scene_indirect: return m_renderer.getSceneIndirectImage();
		case Target::scene_motion: return m_renderer.getSceneMotionImage();
		case Target::ambient_specular: return m_renderer.getSceneAmbientSpecularImage();
	}
	return {};
}

auto GpuImpl::defaultTexture(DefaultTexture which) const noexcept -> vk::ImageView {
	switch (which) {
		case DefaultTexture::white: return m_renderer.getDefaultTextureView();
		case DefaultTexture::black: return m_renderer.getDefaultBlackTextureView();
		case DefaultTexture::normal: return m_renderer.getDefaultNormalTextureView();
		case DefaultTexture::cube: return m_renderer.getDefaultCubeView();
		case DefaultTexture::shadow_map: return m_renderer.getDefaultShadowMapView();
	}
	return {};
}

auto GpuImpl::defaultSampler() const noexcept -> vk::Sampler {
	return m_renderer.getDefaultSampler();
}

namespace {

class FunctionUpload final : public PendingResourceUpload {
public:
	explicit FunctionUpload(std::function<void(vk::CommandBuffer)> fn) : m_fn(std::move(fn)) { m_resource.markReady(); }

	auto resource() -> IVulkanResource* override { return &m_resource; }

	void build(const VulkanCore& /*core*/) override { }

	void record(vk::CommandBuffer cmd) override { m_fn(cmd); }

private:
	struct Resource final : IVulkanResource { };

	std::function<void(vk::CommandBuffer)> m_fn;
	Resource m_resource;
};

}

void GpuImpl::queueUpload(std::function<void(vk::CommandBuffer)> fn) {
	m_renderer.queueResourceUpload(std::make_unique<FunctionUpload>(std::move(fn)));
}

auto GpuImpl::shader(std::string_view uri) -> std::shared_ptr<const ShaderBlob> {
	const auto uid = assets::resolveURI(uri);
	if (!uid.has_value()) {
		return nullptr;
	}
	const auto entry = ShaderCache::get().acquire(*uid);
	if (!entry) {
		return nullptr;
	}
	auto blob = std::make_shared<ShaderBlob>();
	blob->spirv.resize(entry->spirv.size() / sizeof(u32));
	std::memcpy(blob->spirv.data(), entry->spirv.data(), blob->spirv.size() * sizeof(u32));
	blob->hash = entry->hash;
	blob->reflection_json = entry->reflection.toJson().dump();
	return blob;
}

}
