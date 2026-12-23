#include "renderer/output/sdl_output_target.hpp"

#include <toast/log.hpp>
#include <toast/window/window.hpp>

namespace renderer {

auto SDLOutputTarget::getRequiredInstanceExtensions() -> std::vector<const char*> {
	return toast::window::vulkanInstanceExtensions();
}

auto SDLOutputTarget::getRequiredDeviceExtensions() -> std::vector<const char*> {
	return {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
}

auto SDLOutputTarget::queryExtent() -> vk::Extent2D {
	const auto size = toast::window::pixelSize();
	if (size.width == 0 || size.height == 0) {
		return {1080, 720};
	}
	return {size.width, size.height};
}

auto SDLOutputTarget::createSurface(const VulkanCore& core) -> vk::raii::SurfaceKHR {
	const u64 raw_surface = toast::window::createVulkanSurface(static_cast<VkInstance>(*core.getInstance()));
	if (raw_surface == 0) {
		TOAST_CRITICAL("Render", "Toast Engine Error: Failed to create the Vulkan surface of the window!");
	}

	TOAST_TRACE("Render", "Vulkan surface of the window created");
	return {core.getInstance(), reinterpret_cast<VkSurfaceKHR>(raw_surface)};
}

SDLOutputTarget::SDLOutputTarget(const VulkanCore& core, vk::Extent2D preferred_extent, bool prefer_hdr)
    : m_core(&core),
      m_surface(createSurface(core)) {
	m_swapchain.emplace(core, m_surface, preferred_extent, prefer_hdr);
}

auto SDLOutputTarget::isHdr() const -> bool {
	return m_swapchain->isHdr();
}

auto SDLOutputTarget::getExtent() const -> vk::Extent2D {
	return m_swapchain->getExtent();
}

auto SDLOutputTarget::getColorFormat() const -> vk::Format {
	return m_swapchain->getColorFormat();
}

auto SDLOutputTarget::getImageCount() const -> uint32_t {
	return m_swapchain->getImageCount();
}

auto SDLOutputTarget::getColorImage(uint32_t index) const -> const vk::Image& {
	return m_swapchain->getImage(index);
}

auto SDLOutputTarget::getColorAttachment(uint32_t index) const -> const vk::raii::ImageView& {
	return m_swapchain->getColorAttachment(index);
}

auto SDLOutputTarget::getSurface() const -> const vk::raii::SurfaceKHR& {
	return m_surface;
}

auto SDLOutputTarget::acquireNextImage(uint64_t timeout, vk::Semaphore image_available, vk::Fence in_flight_fence)
    -> vk::ResultValue<uint32_t> {
	return m_swapchain->acquireNextImage(timeout, image_available, in_flight_fence);
}

auto SDLOutputTarget::present(uint32_t image_index, vk::Semaphore render_finished) -> vk::Result {
	return m_swapchain->present(image_index, render_finished);
}

auto SDLOutputTarget::recordFinalize(vk::CommandBuffer command_buffer, uint32_t image_index) -> void {
	ZoneScoped;
	// VulkanRenderer records this image as sync::Usage::present afterwards
	sync::transition(
	    command_buffer,
	    m_swapchain->getImage(image_index),
	    colorSubresourceRange(),
	    sync::Usage::color_attachment,
	    sync::Usage::present
	);
}

auto SDLOutputTarget::recreate(vk::Extent2D extent) -> void {
	m_swapchain->recreate(extent);
}

auto SDLOutputTarget::isPresentable() const -> bool {
	try {
		const auto capabilities = m_core->getPhysicalDevice().getSurfaceCapabilitiesKHR(*m_surface);
		return capabilities.maxImageExtent.width > 0 && capabilities.maxImageExtent.height > 0 &&
		       capabilities.currentExtent.width > 0 && capabilities.currentExtent.height > 0;
	} catch (const vk::SystemError&) { return false; }
}

}
