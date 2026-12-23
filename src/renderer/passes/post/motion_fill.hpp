/**
 * @file motion_fill.hpp
 * @author dario
 * @date 22/11/2026
 */

#pragma once

#include "renderer/core/descriptor_cache.hpp"
#include "renderer/core/vulkan_common.hpp"
#include "renderer/fwd.hpp"
#include "renderer/shaders/shader_layout.hpp"
#include "renderer/shaders/vulkan_pipeline.hpp"

#include <array>
#include <glm/glm.hpp>
#include <optional>
#include <vector>

namespace renderer {
class VulkanCore;

class MotionFill {
public:
	MotionFill(const VulkanCore& core, vk::Extent2D render_extent);

	void onResize(vk::Extent2D render_extent);

	auto record(vk::CommandBuffer cmd, uint32_t frame_index, const glm::mat4& reprojection, bool ignore_written) -> bool;

	[[nodiscard]]
	auto motionView() const -> vk::ImageView {
		return m_motion.view.has_value() ? **m_motion.view : vk::ImageView {};
	}

	[[nodiscard]]
	auto reactiveView() const -> vk::ImageView {
		return m_reactive.view.has_value() ? **m_reactive.view : vk::ImageView {};
	}

	[[nodiscard]]
	auto motionImage() const -> vk::Image {
		return m_motion.state.image;
	}

	[[nodiscard]]
	auto reactiveImage() const -> vk::Image {
		return m_reactive.state.image;
	}

private:
	struct Push {
		glm::mat4 reprojection {1.0f};
		uint32_t width = 0;
		uint32_t height = 0;
		uint32_t ignore_written = 0;
		uint32_t padding = 0;
	};

	struct Target {
		std::optional<vma::raii::Image> image;
		std::optional<vk::raii::ImageView> view;
		mutable sync::ImageState state;
	};

	void createTarget(Target& target, vk::Format format, std::string_view debug_name) const;

	const VulkanCore* m_core = nullptr;
	vk::Extent2D m_extent {};

	ShaderLayout m_shader_layout;
	VulkanPipeline m_pipeline;
	vk::raii::Sampler m_point_sampler = nullptr;
	std::vector<vk::raii::DescriptorSet> m_descriptor_sets;
	DescriptorCache<std::array<vk::ImageView, 4>> m_bound_views;

	Target m_motion;
	Target m_reactive;
};

}
