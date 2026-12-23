/**
 * @file passes.hpp
 * @author Xein
 * @date 29 Nov 2026
 */

#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <string_view>
#include <toast/types.hpp>
#include <vector>
#include <vulkan/vulkan.hpp>

namespace renderer {

enum class RenderStage : u8 {
	view,
	gbuffer,
	world,
	overlay,
};

class VOXEL_API IRenderPass {
public:
	virtual ~IRenderPass() = default;

	[[nodiscard]]
	virtual auto stage() const -> RenderStage {
		return RenderStage::world;
	}

	virtual void update(u32 frame_index, f32 dt) { }

	virtual void finishPrepare() { }

	virtual void recordPre(vk::CommandBuffer cmd, u32 frame_index, u32 image_index) { }

	virtual void record(vk::CommandBuffer cmd, u32 frame_index, u32 image_index) = 0;

	[[nodiscard]]
	virtual auto name() const -> std::string_view {
		return "Pass";
	}

	void setEnabled(bool enabled) noexcept { m_enabled.store(enabled, std::memory_order_relaxed); }

	[[nodiscard]]
	auto isEnabled() const noexcept -> bool {
		return m_enabled.load(std::memory_order_relaxed);
	}

private:
	std::atomic_bool m_enabled {true};
};

class VOXEL_API IPostProcessPass {
public:
	virtual ~IPostProcessPass() = default;

	virtual auto record(vk::CommandBuffer cmd, u32 frame_index, vk::ImageView source_view) -> vk::ImageView = 0;

	virtual void onResize(vk::Extent2D extent) { }

	virtual void setGlassSources(vk::ImageView backdrop, vk::ImageView mask) { }

	[[nodiscard]]
	virtual auto atOutputResolution() const -> bool {
		return false;
	}

	[[nodiscard]]
	virtual auto name() const -> std::string_view {
		return "PostProcess";
	}

	void setEnabled(bool enabled) noexcept { m_enabled.store(enabled, std::memory_order_relaxed); }

	[[nodiscard]]
	auto isEnabled() const noexcept -> bool {
		return m_enabled.load(std::memory_order_relaxed);
	}

private:
	std::atomic_bool m_enabled {true};
};

class VOXEL_API IComputePass {
public:
	virtual ~IComputePass() = default;

	virtual void update(u32 frame_index, f32 dt) { }

	virtual void dispatch(vk::CommandBuffer cmd, u32 frame_index) = 0;

	[[nodiscard]]
	virtual auto name() const -> std::string_view {
		return "Compute";
	}
};

struct PassHandle {
	u64 id = 0;

	[[nodiscard]]
	explicit operator bool() const noexcept {
		return id != 0;
	}

	constexpr auto operator<=>(const PassHandle&) const = default;
};

VOXEL_API auto addPass(std::unique_ptr<IRenderPass> pass, i32 order = 0) -> PassHandle;
VOXEL_API auto addPass(std::unique_ptr<IPostProcessPass> pass, i32 order = 0) -> PassHandle;
VOXEL_API auto addPass(std::unique_ptr<IComputePass> pass, i32 order = 0) -> PassHandle;

VOXEL_API void removePass(PassHandle handle);

struct PassInfo {
	std::string name;
	std::string kind;
	bool enabled = true;
	i32 order = 0;
};

[[nodiscard]]
VOXEL_API auto listPasses() -> std::vector<PassInfo>;

VOXEL_API auto setPassEnabled(std::string_view name, bool enabled) -> bool;

/**
 * @brief Tells whether a pass can't draw correctly through an orthographic camera.
 *
 * The renderer skips a listed pass for every frame whose active camera is
 * orthographic, so it never runs on a view it can't handle.
 *
 * Skipped passes:
 * - `SSR`: its screen-space march turns depth into distance with `1 / clip.w`
 *   and aims reflections from the eye position, and both are constant or wrong
 *   when every ray runs parallel.
 * - `Traced specular`: the same screen-space march, plus view vectors built
 *   from the eye position.
 *
 * Passes that reconstruct world position through the inverse view-projection
 * (SSAO, traced shadows, radiance clipmap, TAA, motion blur) need no change,
 * and the voxel, glass, volumetric, cluster-lighting and environment passes
 * read the camera's forward vector and orthographic flag instead.
 *
 * @param pass_name  The name the pass reports from `name()`.
 * @return true when the pass must not run with an orthographic camera.
 */
VOXEL_API auto orthographicUnsupported(std::string_view pass_name) -> bool;

}
