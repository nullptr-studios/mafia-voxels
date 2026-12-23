/**
 * @file perf_stats.hpp
 * @author Xein
 * @date 14 Dec 2026
 */

#pragma once

#if defined(TOAST_DEV_TOOLS)

#include "renderer/fwd.hpp"
#include "renderer/vulkan_renderer.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <voxel/procedural_pool.hpp>
#include <voxel/runtime_pool.hpp>

namespace renderer {

struct PerfProcessMemory {
	uint64_t working_set = 0;
	uint64_t peak_working_set = 0;
	uint64_t committed = 0;    // 0 where the OS has no such count
};

[[nodiscard]]
auto perfProcessMemory() -> PerfProcessMemory;

constexpr uint64_t k_perf_bytes_per_brick =
    voxel::k_brick_material_bytes + sizeof(voxel::BrickOccupancy) + (2 * sizeof(uint32_t));

constexpr auto perfRgba(int r, int g, int b, int a = 255) -> uint32_t {
	return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) | (static_cast<uint32_t>(b) << 16) |
	       (static_cast<uint32_t>(a) << 24);
}

class PerfStats {
public:
	static constexpr size_t k_history = 240;
	using History = std::array<float, k_history>;

	struct Sample {
		float render_fps = 0.0f;
		float game_fps = 0.0f;
		float tick_rate = 0.0f;
		float skipped_per_second = 0.0f;
		float repeated_ratio = 0.0f;
		float wait_ratio = 0.0f;

		float draw_ms = 0.0f;
		float upload_ms = 0.0f;
		float gpu_wait_ms = 0.0f;
		float acquire_ms = 0.0f;
		float record_ms = 0.0f;
		float submit_ms = 0.0f;
		float present_ms = 0.0f;
		float frame_wait_ms = 0.0f;
		float pacing_ms = 0.0f;

		float build_ms = 0.0f;
		float slot_wait_ms = 0.0f;

		float p99_interval_ms = 0.0f;
		float max_interval_ms = 0.0f;
	};

	struct Phase {
		const char* label;
		float ms;
		uint32_t color;
	};

	struct PassStats {
		std::string name;
		uint32_t depth = 0;
		std::chrono::steady_clock::time_point last_seen;

		double gpu_sum = 0.0;
		double cpu_sum = 0.0;
		double gpu_peak_acc = 0.0;
		uint32_t runs_sum = 0;
		uint32_t frames_run = 0;

		float gpu_avg = 0.0f;
		float gpu_peak = 0.0f;
		float cpu_avg = 0.0f;
		float runs = 0.0f;
		float presence = 0.0f;
		float baseline = -1.0f;

		[[nodiscard]]
		auto perFrame() const -> float {
			return gpu_avg * presence;
		}
	};

	struct Verdict {
		const char* label = "";
		bool bad = false;
		bool warn = false;
		std::string detail;
	};

	void update(float frame_ms);

	void setBaseline();
	void clearBaseline();

	[[nodiscard]]
	auto heaviestPass(bool by_gpu) const -> const PassStats*;
	[[nodiscard]]
	auto phases() const -> std::array<Phase, 9>;
	[[nodiscard]]
	auto renderVerdict(bool has_gpu) const -> Verdict;
	[[nodiscard]]
	auto gameVerdict() const -> Verdict;
	[[nodiscard]]
	static auto shadowVerdict() -> Verdict;

	[[nodiscard]]
	auto historyOffset() const -> int;

	[[nodiscard]]
	auto sample() const -> const Sample& {
		return m_sample;
	}

	[[nodiscard]]
	auto hasSample() const -> bool {
		return m_has_sample;
	}

	[[nodiscard]]
	auto hasGpu() const -> bool {
		return m_has_gpu;
	}

	[[nodiscard]]
	auto passes() const -> const std::vector<PassStats>& {
		return m_passes;
	}

	[[nodiscard]]
	auto intervalHistory() const -> const History& {
		return m_interval_history;
	}

	[[nodiscard]]
	auto gpuHistory() const -> const History& {
		return m_gpu_history;
	}

	[[nodiscard]]
	auto filled() const -> size_t {
		return m_filled;
	}

	[[nodiscard]]
	auto graphicsAverage() const -> float {
		return m_graphics_avg;
	}

	[[nodiscard]]
	auto graphicsBaseline() const -> float {
		return m_graphics_baseline;
	}

	[[nodiscard]]
	auto budgetMs() const -> float {
		return m_budget_ms;
	}

	[[nodiscard]]
	auto intervalMs() const -> float {
		return m_interval_ms;
	}

	[[nodiscard]]
	auto gpuMs() const -> float {
		return m_gpu_ms;
	}

	[[nodiscard]]
	auto serial() const -> uint64_t {
		return m_serial;
	}

private:
	void record(const GpuTimer* timer, float frame_ms);
	void accumulatePasses(const GpuTimer::Timings& frame);
	void publishPasses();
	void sample(const VulkanRenderer::PerfCounters& counters, uint32_t skipped);

	std::chrono::steady_clock::time_point m_last_sample;
	VulkanRenderer::PerfCounters m_last_counters {};
	uint32_t m_last_skipped = 0;
	bool m_has_sample = false;
	Sample m_sample;

	History m_interval_history {};
	History m_gpu_history {};
	std::vector<PassStats> m_passes;
	uint64_t m_last_gpu_serial = 0;
	uint32_t m_window_frames = 0;
	double m_graphics_sum = 0.0;
	float m_graphics_avg = 0.0f;
	float m_graphics_baseline = -1.0f;
	size_t m_cursor = 0;
	size_t m_filled = 0;
	uint64_t m_serial = 0;

	float m_budget_ms = 1000.0f / 60.0f;
	float m_interval_ms = 0.0f;
	float m_gpu_ms = 0.0f;
	bool m_has_gpu = false;
};

}

#endif
