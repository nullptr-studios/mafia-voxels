/**
 * @file gpu.hpp
 * @author Xein
 * @date 29 Nov 2026
 */

#pragma once

#include "renderer/frame_info.hpp"

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <toast/events/event.hpp>
#include <toast/types.hpp>
#include <toast/uid.hpp>
#include <vector>
#include <vk_mem_alloc.h>
#include <vulkan/vulkan.hpp>

namespace renderer {

enum class Target : u8 {
	scene_color,
	depth,
	opaque_depth,
	scene_normal,
	scene_indirect,
	scene_motion,
	ambient_specular,
};

enum class DefaultTexture : u8 {
	white,
	black,
	normal,
	cube,
	shadow_map,
};

struct ShaderBlob {
	std::vector<u32> spirv;
	std::string reflection_json;
	u64 hash = 0;
};

}

namespace event {

struct ShaderRecompiled : public Event<ShaderRecompiled> {
	toast::UID uid;

	explicit ShaderRecompiled(toast::UID uid) : uid(uid) { }
};

}

namespace renderer {

class VOXEL_API IGpu {
public:
	virtual ~IGpu() = default;

	// the device

	[[nodiscard]]
	virtual auto instance() const noexcept -> vk::Instance = 0;
	[[nodiscard]]
	virtual auto physicalDevice() const noexcept -> vk::PhysicalDevice = 0;
	[[nodiscard]]
	virtual auto device() const noexcept -> vk::Device = 0;
	[[nodiscard]]
	virtual auto allocator() const noexcept -> VmaAllocator = 0;
	[[nodiscard]]
	virtual auto graphicsQueue() const noexcept -> vk::Queue = 0;
	[[nodiscard]]
	virtual auto graphicsSubmitMutex() const noexcept -> std::mutex& = 0;
	[[nodiscard]]
	virtual auto graphicsQueueFamily() const noexcept -> u32 = 0;
	[[nodiscard]]
	virtual auto computeQueueFamily() const noexcept -> u32 = 0;
	[[nodiscard]]
	virtual auto pipelineCache() const noexcept -> vk::PipelineCache = 0;
	[[nodiscard]]
	virtual auto rayTracingSupported() const noexcept -> bool = 0;
	[[nodiscard]]
	virtual auto meshShadersSupported() const noexcept -> bool = 0;
	[[nodiscard]]
	virtual auto fragmentShadingRateSupported() const noexcept -> bool = 0;
	[[nodiscard]]
	virtual auto dualSourceBlendSupported() const noexcept -> bool = 0;

	// frames

	[[nodiscard]]
	virtual auto frame() const noexcept -> FrameInfo = 0;

	[[nodiscard]]
	virtual auto framesInFlight() const noexcept -> u32 = 0;
	[[nodiscard]]
	virtual auto frameIndex() const noexcept -> u32 = 0;
	[[nodiscard]]
	virtual auto descriptorPool() const noexcept -> vk::DescriptorPool = 0;

	[[nodiscard]]
	virtual auto frameUniformBuffer(u32 frame_index) const noexcept -> vk::Buffer = 0;
	[[nodiscard]]
	virtual auto frameUniformSize() const noexcept -> u64 = 0;

	// targets

	[[nodiscard]]
	virtual auto sceneColorFormat() const noexcept -> vk::Format = 0;
	[[nodiscard]]
	virtual auto depthFormat() const noexcept -> vk::Format = 0;
	[[nodiscard]]
	virtual auto outputFormat() const noexcept -> vk::Format = 0;
	[[nodiscard]]
	virtual auto renderExtent() const noexcept -> vk::Extent2D = 0;
	[[nodiscard]]
	virtual auto outputExtent() const noexcept -> vk::Extent2D = 0;
	[[nodiscard]]
	virtual auto view(Target target) const noexcept -> vk::ImageView = 0;
	[[nodiscard]]
	virtual auto format(Target target) const noexcept -> vk::Format = 0;
	[[nodiscard]]
	virtual auto image(Target target) const noexcept -> vk::Image = 0;

	// shared resources

	[[nodiscard]]
	virtual auto defaultTexture(DefaultTexture which) const noexcept -> vk::ImageView = 0;
	[[nodiscard]]
	virtual auto defaultSampler() const noexcept -> vk::Sampler = 0;

	virtual void queueUpload(std::function<void(vk::CommandBuffer)> fn) = 0;

	// shaders

	[[nodiscard]]
	virtual auto shader(std::string_view uri) -> std::shared_ptr<const ShaderBlob> = 0;
};

[[nodiscard]]
VOXEL_API auto gpu() noexcept -> IGpu*;

struct GameViewTexture {
	vk::ImageView view;
	vk::Extent2D extent;
	std::shared_ptr<const void> keepalive;
};

[[nodiscard]]
VOXEL_API auto findGameViewTexture(std::string_view name) -> std::optional<GameViewTexture>;

}
