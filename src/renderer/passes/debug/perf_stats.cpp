#if defined(TOAST_DEV_TOOLS)

#include "renderer/passes/debug/perf_stats.hpp"

#include "renderer/lighting/shadow_constants.hpp"

#include <algorithm>
#include <format>

#if defined(_WIN32)
#include <windows.h>
// windows.h first, psapi needs its types
#include <psapi.h>
#else
#include <cstdlib>
#include <fstream>
#include <string>
#endif

namespace renderer {

namespace {

constexpr float k_stats_trend = 0.25f;

}

auto perfProcessMemory() -> PerfProcessMemory {
#if defined(_WIN32)
	PROCESS_MEMORY_COUNTERS_EX counters {};
	if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters)) == 0) {
		return {};
	}
	return {counters.WorkingSetSize, counters.PeakWorkingSetSize, counters.PrivateUsage};
#else
	PerfProcessMemory memory;
	std::ifstream status("/proc/self/status");
	for (std::string line; std::getline(status, line);) {
		const auto read = [&line](std::string_view key, uint64_t& out) {
			if (line.starts_with(key)) {
				out = std::strtoull(line.c_str() + key.size(), nullptr, 10) * 1024;    // the file counts kB
			}
		};
		read("VmRSS:", memory.working_set);
		read("VmHWM:", memory.peak_working_set);
	}
	return memory;
#endif
}

void PerfStats::update(float frame_ms) {
	auto* renderer = VulkanRenderer::instance;
	const GpuTimer* timer = renderer->gpuTimer();
	m_has_gpu = timer != nullptr && timer->last().valid;

	record(timer, frame_ms);
	sample(renderer->perfCounters(), renderer->getSkippedBuildCount());

	const auto cap = static_cast<float>(renderer->effectiveFrameRateLimit());
	m_budget_ms = cap > 0.0f ? 1000.0f / cap : 1000.0f / 60.0f;
	m_interval_ms = m_sample.render_fps > 0.0f ? 1000.0f / m_sample.render_fps : 0.0f;
	m_gpu_ms = m_graphics_avg;
}

void PerfStats::setBaseline() {
	m_graphics_baseline = m_graphics_avg;
	for (PassStats& pass : m_passes) {
		pass.baseline = pass.perFrame();
	}
}

void PerfStats::clearBaseline() {
	m_graphics_baseline = -1.0f;
	for (PassStats& pass : m_passes) {
		pass.baseline = -1.0f;
	}
}

auto PerfStats::historyOffset() const -> int {
	return m_filled < k_history ? 0 : static_cast<int>(m_cursor);
}

void PerfStats::record(const GpuTimer* timer, float frame_ms) {
	const GpuTimer::Timings* gpu_last = timer != nullptr && timer->last().valid ? &timer->last() : nullptr;
	const bool fresh_gpu = gpu_last != nullptr && timer->frameSerial() != m_last_gpu_serial;

	m_interval_history[m_cursor] = frame_ms;
	m_gpu_history[m_cursor] = gpu_last != nullptr ? static_cast<float>(gpu_last->graphics_ms) : 0.0f;
	m_cursor = (m_cursor + 1) % k_history;
	m_filled = std::min(m_filled + 1, k_history);

	if (fresh_gpu) {
		m_last_gpu_serial = timer->frameSerial();
		accumulatePasses(*gpu_last);
	}
}

void PerfStats::accumulatePasses(const GpuTimer::Timings& frame) {
	const auto now = std::chrono::steady_clock::now();
	++m_window_frames;
	m_graphics_sum += frame.graphics_ms;

	size_t insert_at = 0;
	for (const auto& scope : frame.scopes) {
		const std::string_view name = scope.name.view();
		auto it =
		    std::ranges::find_if(m_passes, [&](const PassStats& pass) { return pass.depth == scope.depth && pass.name == name; });
		if (it == m_passes.end()) {
			PassStats pass;
			pass.name = std::string(name);
			pass.depth = scope.depth;
			it = m_passes.insert(m_passes.begin() + static_cast<std::ptrdiff_t>(std::min(insert_at, m_passes.size())), std::move(pass));
		}
		insert_at = static_cast<size_t>(it - m_passes.begin()) + 1;

		it->last_seen = now;
		it->gpu_sum += scope.gpu_ms;
		it->cpu_sum += scope.cpu_ms;
		it->gpu_peak_acc = std::max(it->gpu_peak_acc, scope.gpu_ms);
		it->runs_sum += scope.count;
		++it->frames_run;
	}
}

void PerfStats::publishPasses() {
	if (m_window_frames == 0) {
		return;
	}
	const auto frames = static_cast<double>(m_window_frames);
	m_graphics_avg = static_cast<float>(m_graphics_sum / frames);
	m_graphics_sum = 0.0;

	for (PassStats& pass : m_passes) {
		const double ran = std::max(pass.frames_run, 1u);
		pass.gpu_avg = static_cast<float>(pass.gpu_sum / ran);
		pass.cpu_avg = static_cast<float>(pass.cpu_sum / ran);
		pass.gpu_peak = static_cast<float>(pass.gpu_peak_acc);
		pass.runs = static_cast<float>(static_cast<double>(pass.runs_sum) / ran);
		pass.presence = static_cast<float>(static_cast<double>(pass.frames_run) / frames);

		pass.gpu_sum = 0.0;
		pass.cpu_sum = 0.0;
		pass.gpu_peak_acc = 0.0;
		pass.runs_sum = 0;
		pass.frames_run = 0;
	}
	m_window_frames = 0;

	constexpr auto k_forget_after = std::chrono::seconds(10);
	const auto now = std::chrono::steady_clock::now();
	std::erase_if(m_passes, [&](const PassStats& pass) { return now - pass.last_seen > k_forget_after; });
}

auto PerfStats::heaviestPass(bool by_gpu) const -> const PassStats* {
	const PassStats* best = nullptr;
	for (size_t i = 0; i < m_passes.size(); ++i) {
		const PassStats& pass = m_passes[i];
		if (i + 1 < m_passes.size() && m_passes[i + 1].depth > pass.depth) {
			continue;
		}
		const float value = by_gpu ? pass.perFrame() : pass.cpu_avg * pass.presence;
		if (best == nullptr || value > (by_gpu ? best->perFrame() : best->cpu_avg * best->presence)) {
			best = &pass;
		}
	}
	return best;
}

void PerfStats::sample(const VulkanRenderer::PerfCounters& counters, uint32_t skipped) {
	constexpr auto k_sample_interval = std::chrono::milliseconds(500);
	const auto now = std::chrono::steady_clock::now();
	const bool first_sample = m_last_sample.time_since_epoch().count() == 0;
	const bool sample_due = !first_sample && now - m_last_sample >= k_sample_interval;

	if (sample_due) {
		const double seconds = std::chrono::duration<double>(now - m_last_sample).count();
		const VulkanRenderer::PerfCounters& last = m_last_counters;
		const auto draws = static_cast<double>(counters.draws - last.draws);
		const auto built = static_cast<double>(counters.frames_built - last.frames_built);
		const auto ticks = static_cast<double>(counters.ticks - last.ticks);

		const auto per = [](uint64_t current, uint64_t previous, double count) {
			return count > 0.0 ? static_cast<float>(static_cast<double>(current - previous) / count / 1.0e6) : 0.0f;
		};

		Sample& s = m_sample;
		s.render_fps = static_cast<float>(draws / seconds);
		s.game_fps = static_cast<float>(built / seconds);
		s.tick_rate = static_cast<float>(ticks / seconds);
		s.skipped_per_second = static_cast<float>(static_cast<double>(skipped - m_last_skipped) / seconds);
		s.repeated_ratio =
		    draws > 0.0 ? static_cast<float>(static_cast<double>(counters.repeated_draws - last.repeated_draws) / draws) : 0.0f;
		s.wait_ratio =
		    std::min(1.0f, static_cast<float>(static_cast<double>(counters.slot_wait_ns - last.slot_wait_ns) / 1.0e9 / seconds));

		s.draw_ms = per(counters.draw_work_ns, last.draw_work_ns, draws);
		s.upload_ms = per(counters.upload_ns, last.upload_ns, draws);
		s.gpu_wait_ms = per(counters.gpu_wait_ns, last.gpu_wait_ns, draws);
		s.acquire_ms = per(counters.acquire_ns, last.acquire_ns, draws);
		s.record_ms = per(counters.record_ns, last.record_ns, draws);
		s.submit_ms = per(counters.submit_ns, last.submit_ns, draws);
		s.present_ms = per(counters.present_ns, last.present_ns, draws);
		s.frame_wait_ms = per(counters.frame_wait_ns, last.frame_wait_ns, draws);
		s.pacing_ms = per(counters.pacing_ns, last.pacing_ns, draws);
		s.build_ms = per(counters.build_ns, last.build_ns, built);
		s.slot_wait_ms = per(counters.slot_wait_ns, last.slot_wait_ns, ticks);

		History sorted = m_interval_history;
		std::sort(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(m_filled));
		s.p99_interval_ms = m_filled > 0 ? sorted[std::min(m_filled - 1, m_filled * 99 / 100)] : 0.0f;
		s.max_interval_ms = m_filled > 0 ? sorted[m_filled - 1] : 0.0f;

		publishPasses();
		m_has_sample = true;
		++m_serial;
	}

	if (first_sample || sample_due) {
		m_last_sample = now;
		m_last_counters = counters;
		m_last_skipped = skipped;
	}
}

auto PerfStats::phases() const -> std::array<Phase, 9> {
	const Sample& s = m_sample;
	const float accounted =
	    s.gpu_wait_ms + s.record_ms + s.submit_ms + s.upload_ms + s.acquire_ms + s.present_ms + s.frame_wait_ms + s.pacing_ms;
	return {
	  Phase {"GPU wait", s.gpu_wait_ms, perfRgba(220, 90, 90)},
	  Phase {"Record", s.record_ms, perfRgba(90, 150, 230)},
	  Phase {"Submit", s.submit_ms, perfRgba(160, 110, 220)},
	  Phase {"Uploads", s.upload_ms, perfRgba(70, 190, 180)},
	  Phase {"Acquire", s.acquire_ms, perfRgba(235, 150, 60)},
	  Phase {"Present", s.present_ms, perfRgba(230, 210, 80)},
	  Phase {"Game wait", s.frame_wait_ms, perfRgba(130, 130, 130)},
	  Phase {"Cap sleep", s.pacing_ms, perfRgba(70, 130, 80)},
	  Phase {"Other", std::max(0.0f, m_interval_ms - accounted), perfRgba(80, 80, 80)},
	};
}

auto PerfStats::renderVerdict(bool has_gpu) const -> Verdict {
	const Sample& s = m_sample;
	const auto share = [this](float ms) { return m_interval_ms > 0.0f ? ms / m_interval_ms : 0.0f; };
	const auto top = [this](bool by_gpu) -> std::string {
		const PassStats* pass = heaviestPass(by_gpu);
		if (pass == nullptr) {
			return {};
		}
		return std::format("top: {} {:.2f} ms", pass->name, by_gpu ? pass->perFrame() : pass->cpu_avg * pass->presence);
	};

	const float cpu_work_ms = s.upload_ms + s.record_ms + s.submit_ms;
	const float display_ms = s.acquire_ms + s.present_ms;
	const float idle_ms = s.frame_wait_ms + s.pacing_ms;

	if (share(s.gpu_wait_ms) >= k_stats_trend || (has_gpu && share(m_gpu_ms) >= 0.85f && share(idle_ms) < k_stats_trend)) {
		return {.label = "GPU bound", .bad = true, .detail = top(true)};
	}
	if (share(display_ms) >= k_stats_trend) {
		return {.label = "Display paced", .warn = true, .detail = std::format("acquire+present {:.0f}%", share(display_ms) * 100.0f)};
	}
	if (share(cpu_work_ms) >= 0.6f) {
		return {.label = "CPU bound", .bad = true, .detail = top(false)};
	}
	if (share(idle_ms) >= k_stats_trend) {
		return {.label = "Headroom", .detail = std::format("idle {:.0f}%", share(idle_ms) * 100.0f)};
	}
	return {.label = "Balanced", .detail = {}};
}

auto PerfStats::gameVerdict() const -> Verdict {
	const Sample& s = m_sample;
	const auto cap = static_cast<float>(VulkanRenderer::instance->effectiveFrameRateLimit());
	const bool at_cap = cap > 0.0f && s.render_fps >= cap * 0.95f;

	if (s.skipped_per_second > 0.0f || (!at_cap && s.wait_ratio >= k_stats_trend)) {
		return {
		  .label = "Renderer exhausted",
		  .bad = true,
		  .detail = std::format("wait {:.0f}%  skipped {:.1f}/s", s.wait_ratio * 100.0f, s.skipped_per_second)
		};
	}
	if (s.repeated_ratio >= k_stats_trend) {
		return {.label = "CPU starved", .warn = true, .detail = std::format("repeated {:.0f}%", s.repeated_ratio * 100.0f)};
	}
	if (at_cap) {
		return {.label = "Capped", .detail = {}};
	}
	return {.label = "Balanced", .detail = {}};
}

auto PerfStats::shadowVerdict() -> Verdict {
	const auto* frame = VulkanRenderer::instance->renderingFrame();
	if (frame == nullptr) {
		return {.label = "n/a"};
	}
	const auto& lights = frame->light_stats;
	const uint32_t spot_budget = shadows::spotShadowBudget();
	const uint32_t point_budget = shadows::pointShadowBudget();
	const std::string slots =
	    std::format("{}/{} spot  {}/{} point", lights.spot_shadows, spot_budget, lights.point_shadows, point_budget);

	const uint32_t denied = lights.spot_denied + lights.point_denied;
	if (denied > 0) {
		return {
		  .label = "slots full",
		  .warn = true,
		  .detail = std::format("{}  {} lights cast no shadow", slots, denied),
		};
	}
	return {.label = "ok", .detail = slots};
}

}

#endif
