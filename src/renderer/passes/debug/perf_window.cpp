#if defined(TOAST_DEV_TOOLS)

#include "renderer/passes/debug/perf_window.hpp"

#include "renderer/compute/async_compute.hpp"
#include "renderer/core/vulkan_core.hpp"
#include "renderer/lighting/shadow_constants.hpp"
#include "renderer/passes/lighting/gi_clipmap_pass.hpp"
#include "renderer/resources/video_textures.hpp"
#include "renderer/settings/renderer_settings.hpp"
#include "renderer/shaders/shader_compiler.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <format>
#include <imgui.h>
#include <initializer_list>
#include <optional>
#include <string_view>
#include <toast/settings/registry.hpp>
#include <toast/settings/text.hpp>
#include <tracy/Tracy.hpp>
#include <utility>
#include <vector>
#include <voxel/procedural_pool.hpp>
#include <voxel/runtime_pool.hpp>

namespace renderer {

namespace {

constexpr auto perfColor(int r, int g, int b, int a = 255) -> ImU32 {
	return IM_COL32(r, g, b, a);
}

const ImVec4 k_perf_good(0.45f, 0.85f, 0.45f, 1.0f);
const ImVec4 k_perf_warn(1.0f, 0.72f, 0.25f, 1.0f);
const ImVec4 k_perf_bad(1.0f, 0.38f, 0.38f, 1.0f);

constexpr ImU32 k_perf_bar_good = perfColor(92, 184, 92);
constexpr ImU32 k_perf_bar_warn = perfColor(230, 170, 60);
constexpr ImU32 k_perf_bar_bad = perfColor(220, 80, 80);

enum class PerfLevel : uint8_t {
	good,
	warn,
	bad
};

void requestCustomPreset() {
	if (const toast::params::ParamBase* preset = toast::params::Registry::get().find("renderer.quality.preset");
	    preset != nullptr) {
		VulkanRenderer::instance->requestSettingValue(
		    "renderer.quality.preset",
		    toast::params::Value {toast::params::Scalar {static_cast<int64_t>(preset->options().size()) - 1}}
		);
	}
}

auto pathOf(const toast::params::ParamBase& param) -> std::string {
	return std::string {param.group()->name()} + "." + std::string {param.id()};
}

void drawSettingRow(toast::params::ParamBase* param, bool preset_driven = false) {
	using toast::params::Scalar;
	using toast::params::Type;
	using toast::params::Value;

	const std::string path = pathOf(*param);
	ImGui::PushID(path.c_str());
	ImGui::TableNextRow();
	ImGui::TableNextColumn();

	const std::string label {param->name()};
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(label.c_str());
	if (ImGui::IsItemHovered() && !param->description().empty()) {
		ImGui::SetTooltip("%s%s", std::string {param->description()}.c_str(), param->requiresRestart() ? "\nApplies on restart" : "");
	}
	if (param->requiresRestart()) {
		ImGui::SameLine();
		ImGui::TextColored(k_perf_warn, "(restart)");
	}

	ImGui::TableNextColumn();
	ImGui::SetNextItemWidth(-FLT_MIN);
	Value value = param->snapshot();
	bool leaves_tier = false;
	if (preset_driven) {
		if (auto forced = presetDrivenValue(path); forced.has_value()) {
			value = std::move(*forced);
			leaves_tier = true;
		}
	}
	const Scalar* scalar = std::get_if<Scalar>(&value);
	const auto min = param->minValue();
	const auto max = param->maxValue();
	std::optional<Value> changed;
	if (scalar == nullptr) {
		ImGui::TextDisabled("array");
	} else {
		switch (param->type()) {
			case Type::boolean: {
				bool current = std::get<bool>(*scalar);
				if (ImGui::Checkbox("##value", &current)) {
					changed = Value {Scalar {current}};
				}
				break;
			}
			case Type::integer: {
				int64_t current = std::get<int64_t>(*scalar);
				const auto options = param->options();
				if (!options.empty()) {
					const auto index = static_cast<size_t>(std::clamp<int64_t>(current, 0, static_cast<int64_t>(options.size()) - 1));
					if (ImGui::BeginCombo("##value", std::string {options[index]}.c_str())) {
						for (size_t i = 0; i < options.size(); ++i) {
							if (ImGui::Selectable(std::string {options[i]}.c_str(), i == index)) {
								changed = Value {Scalar {static_cast<int64_t>(i)}};
							}
						}
						ImGui::EndCombo();
					}
					break;
				}
				const bool bounded = min && max;
				const int64_t low = bounded ? std::get<int64_t>(*min) : 0;
				const int64_t high = bounded ? std::get<int64_t>(*max) : 0;
				const bool edited = bounded ? ImGui::SliderScalar("##value", ImGuiDataType_S64, &current, &low, &high)
				                            : ImGui::DragScalar("##value", ImGuiDataType_S64, &current);
				if (edited) {
					changed = Value {Scalar {current}};
				}
				break;
			}
			case Type::floating: {
				double current = std::get<double>(*scalar);
				const bool bounded = min && max;
				const double low = bounded ? std::get<double>(*min) : 0.0;
				const double high = bounded ? std::get<double>(*max) : 0.0;
				const bool edited = bounded
				                        ? ImGui::SliderScalar("##value", ImGuiDataType_Double, &current, &low, &high, "%.3g")
				                        : ImGui::DragScalar("##value", ImGuiDataType_Double, &current, 0.01f, nullptr, nullptr, "%.3g");
				if (edited) {
					changed = Value {Scalar {current}};
				}
				break;
			}
			case Type::string: ImGui::TextDisabled("%s", std::get<std::string>(*scalar).c_str()); break;
			case Type::asset: ImGui::TextDisabled("%s", std::get<toast::params::AssetRef>(*scalar).uri.c_str()); break;
			default: ImGui::TextDisabled("%s", toast::params::toText(value, param->type()).c_str()); break;
		}
	}
	if (changed.has_value()) {
		if (leaves_tier) {
			requestCustomPreset();
		}
		if (param->requiresRestart()) {
			toast::params::Registry::get().request(path, *changed, toast::params::Layer::saved);
		} else {
			VulkanRenderer::instance->requestSettingValue(path, *changed);
		}
	}
	if (param->requiresRestart() && param->group() != nullptr &&
	    ((changed.has_value() && !ImGui::IsItemActive()) || ImGui::IsItemDeactivatedAfterEdit())) {
		toast::params::Registry::get().requestSaveGroup(std::string {param->group()->name()});
	}
	ImGui::PopID();
}

auto perfLevel(float value, float warn_from, float bad_from) -> PerfLevel {
	if (value > bad_from) {
		return PerfLevel::bad;
	}
	if (value > warn_from) {
		return PerfLevel::warn;
	}
	return PerfLevel::good;
}

auto perfLevel(bool bad, bool warn) -> PerfLevel {
	if (bad) {
		return PerfLevel::bad;
	}
	if (warn) {
		return PerfLevel::warn;
	}
	return PerfLevel::good;
}

auto perfTextColor(PerfLevel level) -> ImVec4 {
	switch (level) {
		case PerfLevel::bad: return k_perf_bad;
		case PerfLevel::warn: return k_perf_warn;
		case PerfLevel::good: break;
	}
	return k_perf_good;
}

auto perfBarColor(PerfLevel level) -> ImU32 {
	switch (level) {
		case PerfLevel::bad: return k_perf_bar_bad;
		case PerfLevel::warn: return k_perf_bar_warn;
		case PerfLevel::good: break;
	}
	return k_perf_bar_good;
}

constexpr ImU32 k_perf_gpu_line = perfColor(110, 170, 255);
constexpr ImU32 k_perf_budget_line = perfColor(255, 255, 255, 110);
constexpr ImU32 k_perf_graph_bg = perfColor(0, 0, 0, 90);

auto perfMiB(uint64_t bytes) -> double {
	return static_cast<double>(bytes) / (1024.0 * 1024.0);
}

void drawBrickPool(const char* name, const voxel::BrickPool* pool) {
	if (pool == nullptr) {
		ImGui::TextDisabled("%s pool not created yet", name);
		return;
	}
	const uint64_t capacity = pool->capacity();
	const uint64_t allocated = pool->allocatedCount();
	const float fill = capacity > 0 ? static_cast<float>(allocated) / static_cast<float>(capacity) : 0.0f;
	const std::string label = std::format(
	    "{} {} / {} bricks, {:.0f} / {:.0f} MiB",
	    name,
	    allocated,
	    capacity,
	    perfMiB(allocated * k_perf_bytes_per_brick),
	    perfMiB(capacity * k_perf_bytes_per_brick)
	);
	ImGui::PushStyleColor(ImGuiCol_PlotHistogram, perfTextColor(perfLevel(fill, 0.75f, 0.9f)));
	ImGui::ProgressBar(fill, ImVec2(ImGui::GetFontSize() * 30.0f, 0.0f), label.c_str());
	ImGui::PopStyleColor();
	ImGui::TextDisabled(
	    "  %.0f MiB touched by the %u slots ever used", perfMiB(pool->slotsInUse() * k_perf_bytes_per_brick), pool->slotsInUse()
	);
}

void perfSwatch(ImU32 color) {
	const float size = ImGui::GetTextLineHeight() * 0.7f;
	const ImVec2 cursor = ImGui::GetCursorScreenPos();
	const float pad = (ImGui::GetTextLineHeight() - size) * 0.5f;
	ImGui::GetWindowDrawList()->AddRectFilled(
	    ImVec2(cursor.x, cursor.y + pad), ImVec2(cursor.x + size, cursor.y + pad + size), color, 2.0f
	);
	ImGui::Dummy(ImVec2(size, ImGui::GetTextLineHeight()));
	ImGui::SameLine();
}

void perfVerdictText(const char* heading, const ImVec4& color, const char* label, const std::string& detail) {
	ImGui::TextDisabled("%s", heading);
	ImGui::SameLine();
	ImGui::TextColored(color, "%s", label);
	if (!detail.empty()) {
		ImGui::SameLine();
		ImGui::TextDisabled("%s", detail.c_str());
	}
}

struct PerfSegment {
	std::string_view label;
	float value;
	ImU32 color;
};

void perfStackedBar(const char* id, float width, float height, float total, const std::vector<PerfSegment>& segments) {
	const ImVec2 origin = ImGui::GetCursorScreenPos();
	ImGui::InvisibleButton(id, ImVec2(width, height));
	const bool hovered = ImGui::IsItemHovered();
	const float mouse_x = ImGui::GetIO().MousePos.x;

	ImDrawList* draw = ImGui::GetWindowDrawList();
	draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height), k_perf_graph_bg, 3.0f);
	if (total <= 0.0f) {
		return;
	}

	float x = origin.x;
	for (const PerfSegment& segment : segments) {
		const float segment_width = std::clamp(segment.value / total, 0.0f, 1.0f) * width;
		if (segment_width < 0.5f) {
			continue;
		}
		const float end = std::min(x + segment_width, origin.x + width);
		draw->AddRectFilled(ImVec2(x, origin.y), ImVec2(end, origin.y + height), segment.color);
		if (hovered && mouse_x >= x && mouse_x < end) {
			draw->AddRect(ImVec2(x, origin.y), ImVec2(end, origin.y + height), perfColor(255, 255, 255, 200));
			ImGui::SetTooltip(
			    "%.*s\n%.2f ms  %.0f%%",
			    static_cast<int>(segment.label.size()),
			    segment.label.data(),
			    segment.value,
			    segment.value / total * 100.0f
			);
		}
		x = end;
	}
}

}

void PerfWindow::drawFrameGraph(float width, float height) {
	const ImVec2 origin = ImGui::GetCursorScreenPos();
	ImGui::InvisibleButton("##perf_frame_graph", ImVec2(width, height));
	const bool hovered = ImGui::IsItemHovered();

	const float target =
	    std::max({m_stats.sample().p99_interval_ms * 1.2f, m_stats.budgetMs() * 1.5f, m_stats.gpuMs() * 1.5f, 1.0f});
	m_graph_scale_ms = m_graph_scale_ms <= 0.0f ? target : m_graph_scale_ms + ((target - m_graph_scale_ms) * 0.05f);
	const float scale = m_graph_scale_ms;

	ImDrawList* draw = ImGui::GetWindowDrawList();
	const ImVec2 end(origin.x + width, origin.y + height);
	draw->AddRectFilled(origin, end, k_perf_graph_bg, 3.0f);

	const float bar_width = width / static_cast<float>(PerfStats::k_history);
	const auto y_of = [&](float ms) { return end.y - (std::clamp(ms / scale, 0.0f, 1.0f) * height); };
	const int offset = m_stats.historyOffset();
	const auto count = static_cast<int>(m_stats.filled());
	const float first_x = end.x - (bar_width * static_cast<float>(count));

	std::array<ImVec2, PerfStats::k_history> gpu_points {};
	int hovered_index = -1;
	for (int i = 0; i < count; ++i) {
		const size_t index = static_cast<size_t>((offset + i) % static_cast<int>(PerfStats::k_history));
		const float ms = m_stats.intervalHistory()[index];
		const float x0 = first_x + (bar_width * static_cast<float>(i));
		const ImU32 color = perfBarColor(perfLevel(ms, m_stats.budgetMs() * 1.05f, m_stats.budgetMs() * 1.5f));
		draw->AddRectFilled(ImVec2(x0, y_of(ms)), ImVec2(x0 + std::max(bar_width - 0.5f, 1.0f), end.y), color);
		gpu_points[static_cast<size_t>(i)] = ImVec2(x0 + (bar_width * 0.5f), y_of(m_stats.gpuHistory()[index]));

		if (hovered && ImGui::GetIO().MousePos.x >= x0 && ImGui::GetIO().MousePos.x < x0 + bar_width) {
			hovered_index = static_cast<int>(index);
			draw->AddRectFilled(ImVec2(x0, origin.y), ImVec2(x0 + bar_width, end.y), perfColor(255, 255, 255, 40));
		}
	}
	if (count > 1 && m_stats.gpuMs() > 0.0f) {
		draw->AddPolyline(gpu_points.data(), count, k_perf_gpu_line, ImDrawFlags_None, 1.5f);
	}

	const float budget_y = y_of(m_stats.budgetMs());
	for (float x = origin.x; x < end.x; x += 8.0f) {
		draw->AddLine(ImVec2(x, budget_y), ImVec2(std::min(x + 4.0f, end.x), budget_y), k_perf_budget_line, 1.0f);
	}
	const std::string budget_label = std::format("{:.1f} ms", m_stats.budgetMs());
	draw->AddText(ImVec2(origin.x + 4.0f, budget_y - ImGui::GetTextLineHeight()), k_perf_budget_line, budget_label.c_str());
	const std::string scale_label = std::format("{:.0f} ms", scale);
	draw->AddText(ImVec2(origin.x + 4.0f, origin.y + 1.0f), perfColor(255, 255, 255, 90), scale_label.c_str());

	if (hovered_index >= 0) {
		const auto index = static_cast<size_t>(hovered_index);
		ImGui::SetTooltip("Frame %.2f ms\nGPU   %.2f ms", m_stats.intervalHistory()[index], m_stats.gpuHistory()[index]);
	}
}

void PerfWindow::drawPhaseBar(float width, float height) const {
	std::vector<PerfSegment> segments;
	for (const PerfStats::Phase& phase : m_stats.phases()) {
		segments.push_back({phase.label, phase.ms, phase.color});
	}
	perfStackedBar("##perf_phase_bar", width, height, m_stats.intervalMs(), segments);
}

void PerfWindow::drawSummary(bool has_gpu) {
	const PerfStats::Sample& s = m_stats.sample();
	auto* renderer = VulkanRenderer::instance;
	const auto cap = static_cast<float>(renderer->effectiveFrameRateLimit());

	const ImVec4 fps_color = perfTextColor(perfLevel(m_stats.intervalMs(), m_stats.budgetMs() * 1.05f, m_stats.budgetMs() * 1.5f));
	ImGui::TextColored(fps_color, "%5.1f fps", s.render_fps);
	ImGui::SameLine();
	ImGui::Text("%6.2f ms", m_stats.intervalMs());
	ImGui::SameLine();
	ImGui::TextDisabled("p99 %.1f  max %.1f", s.p99_interval_ms, s.max_interval_ms);

	ImGui::TextDisabled("GPU ");
	ImGui::SameLine();
	if (has_gpu) {
		ImGui::TextColored(ImVec4(0.43f, 0.67f, 1.0f, 1.0f), "%5.2f ms", m_stats.gpuMs());
	} else {
		ImGui::TextDisabled("n/a     ");
	}
	ImGui::SameLine();
	ImGui::TextDisabled(" CPU %5.2f ms   budget %.1f ms", s.upload_ms + s.record_ms + s.submit_ms, m_stats.budgetMs());
	ImGui::SameLine();
	if (cap > 0.0f) {
		ImGui::TextDisabled("(%.0f fps cap%s)", cap, renderer->applicationFocused() ? "" : ", unfocused");
	} else {
		ImGui::TextDisabled("(uncapped)");
	}

	const float width =
	    m_expanded ? std::max(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 20.0f) : ImGui::GetFontSize() * 30.0f;
	drawFrameGraph(width, ImGui::GetFontSize() * 4.0f);
	drawPhaseBar(width, ImGui::GetFontSize() * 0.6f);

	const PerfStats::Verdict render = m_stats.renderVerdict(has_gpu);
	perfVerdictText("Render", perfTextColor(perfLevel(render.bad, render.warn)), render.label, render.detail);
	const PerfStats::Verdict game = m_stats.gameVerdict();
	perfVerdictText("Game  ", perfTextColor(perfLevel(game.bad, game.warn)), game.label, game.detail);
	const PerfStats::Verdict shadow = PerfStats::shadowVerdict();
	perfVerdictText("Shadow", perfTextColor(perfLevel(shadow.bad, shadow.warn)), shadow.label, shadow.detail);
}

void PerfWindow::drawFrameTab() {
	const PerfStats::Sample& s = m_stats.sample();
	ImGui::SeparatorText("Render thread, per frame");
	if (ImGui::BeginTable("##perf_phases", 3, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg)) {
		for (const PerfStats::Phase& phase : m_stats.phases()) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			perfSwatch(phase.color);
			ImGui::TextUnformatted(phase.label);
			ImGui::TableNextColumn();
			ImGui::Text("%6.2f ms", phase.ms);
			ImGui::TableNextColumn();
			const float fraction = m_stats.intervalMs() > 0.0f ? std::clamp(phase.ms / m_stats.intervalMs(), 0.0f, 1.0f) : 0.0f;
			const std::string label = std::format("{:.0f}%", fraction * 100.0f);
			ImGui::ProgressBar(fraction, ImVec2(ImGui::GetFontSize() * 12.0f, 0.0f), label.c_str());
		}
		ImGui::EndTable();
	}

	ImGui::SeparatorText("Game thread");
	if (ImGui::BeginTable("##perf_game", 2, ImGuiTableFlags_SizingFixedFit)) {
		const auto row = [](const char* label, const std::string& value) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextDisabled("%s", label);
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(value.c_str());
		};
		row("Ticks", std::format("{:.0f} /s", s.tick_rate));
		row("Frames built", std::format("{:.1f} /s  {:.2f} ms each", s.game_fps, s.build_ms));
		row("Slot wait", std::format("{:.2f} ms  {:.0f}% of the time", s.slot_wait_ms, s.wait_ratio * 100.0f));
		row("Repeated draws", std::format("{:.0f}%", s.repeated_ratio * 100.0f));
		row("Skipped builds", std::format("{:.1f} /s", s.skipped_per_second));
		ImGui::EndTable();
	}
	ImGui::TextDisabled(
	    "Repeated: the renderer drew a frame the game had not rebuilt.\nSkipped: the game built a frame the renderer never drew."
	);
}

void PerfWindow::drawGpuTab() {
	const GpuTimer* timer = VulkanRenderer::instance->gpuTimer();
	if (timer == nullptr || !timer->supported()) {
		ImGui::TextDisabled("This device has no timestamp queries");
		return;
	}
	if (m_stats.passes().empty()) {
		ImGui::TextDisabled("No GPU timings yet");
		return;
	}

	const bool has_baseline = m_stats.graphicsBaseline() >= 0.0f;
	const float width = std::max(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 20.0f);

	ImGui::Text("Graphics queue %.2f ms/frame", m_stats.graphicsAverage());
	if (has_baseline) {
		const float delta = m_stats.graphicsAverage() - m_stats.graphicsBaseline();
		ImGui::SameLine();
		ImGui::TextColored(delta <= 0.0f ? k_perf_good : k_perf_bad, "%+.2f ms", delta);
		ImGui::SameLine();
		ImGui::TextDisabled("vs baseline %.2f", m_stats.graphicsBaseline());
	}
	ImGui::SameLine();
	if (ImGui::SmallButton("Set baseline")) {
		m_stats.setBaseline();
	}
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip("Remember the current costs; the table then shows each pass's change against them");
	}
	if (has_baseline) {
		ImGui::SameLine();
		if (ImGui::SmallButton("Clear")) {
			m_stats.clearBaseline();
		}
	}

	constexpr std::array k_pass_colors {
	  perfColor(90, 150, 230),
	  perfColor(92, 184, 92),
	  perfColor(230, 170, 60),
	  perfColor(160, 110, 220),
	  perfColor(70, 190, 180),
	  perfColor(220, 90, 90),
	  perfColor(230, 210, 80),
	  perfColor(200, 120, 170),
	};
	constexpr ImU32 k_unscoped_color = perfColor(70, 70, 70);
	std::vector<PerfSegment> segments;
	std::vector<ImU32> row_colors(m_stats.passes().size(), k_unscoped_color);
	ImU32 scope_color = k_unscoped_color;
	float scoped_ms = 0.0f;
	for (size_t i = 0; i < m_stats.passes().size(); ++i) {
		const PerfStats::PassStats& pass = m_stats.passes()[i];
		if (pass.depth == 0) {
			scope_color = k_pass_colors[segments.size() % k_pass_colors.size()];
			segments.push_back({pass.name, pass.perFrame(), scope_color});
			scoped_ms += pass.perFrame();
		}
		row_colors[i] = scope_color;
	}
	const float unscoped_ms = std::max(0.0f, m_stats.graphicsAverage() - scoped_ms);
	segments.push_back({"Unscoped", unscoped_ms, k_unscoped_color});
	perfStackedBar("##perf_gpu_bar", width, ImGui::GetFontSize() * 0.9f, m_stats.graphicsAverage(), segments);

	ImGui::Checkbox("Hide idle passes", &m_hide_idle_passes);
	ImGui::SameLine();
	ImGui::TextDisabled("Averaged every 0.5 s. Hover a row for details");

	enum Column : uint8_t {
		pass_column,
		gpu_column,
		peak_column,
		cpu_column,
		runs_column,
		delta_column
	};

	constexpr ImGuiTableFlags k_flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX | ImGuiTableFlags_RowBg |
	                                    ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Sortable | ImGuiTableFlags_SortTristate |
	                                    ImGuiTableFlags_ScrollY;
	const ImVec2 outer(0.0f, std::max(ImGui::GetContentRegionAvail().y, ImGui::GetTextLineHeightWithSpacing() * 8.0f));
	const int column_count = has_baseline ? 6 : 5;
	if (!ImGui::BeginTable("##perf_gpu_passes", column_count, k_flags, outer)) {
		return;
	}
	const float digits = ImGui::CalcTextSize("00.00").x;
	ImGui::TableSetupScrollFreeze(0, 1);
	ImGui::TableSetupColumn("Pass", ImGuiTableColumnFlags_NoSort | ImGuiTableColumnFlags_WidthStretch, 0.0f, pass_column);
	ImGui::TableSetupColumn(
	    "GPU ms", ImGuiTableColumnFlags_PreferSortDescending | ImGuiTableColumnFlags_WidthFixed, digits, gpu_column
	);
	ImGui::TableSetupColumn(
	    "Peak", ImGuiTableColumnFlags_PreferSortDescending | ImGuiTableColumnFlags_WidthFixed, digits, peak_column
	);
	ImGui::TableSetupColumn(
	    "CPU ms", ImGuiTableColumnFlags_PreferSortDescending | ImGuiTableColumnFlags_WidthFixed, digits, cpu_column
	);
	ImGui::TableSetupColumn(
	    "Runs",
	    ImGuiTableColumnFlags_PreferSortDescending | ImGuiTableColumnFlags_WidthFixed,
	    ImGui::CalcTextSize("1 @ 100%").x,
	    runs_column
	);
	if (has_baseline) {
		ImGui::TableSetupColumn(
		    "Change", ImGuiTableColumnFlags_PreferSortDescending | ImGuiTableColumnFlags_WidthFixed, digits * 1.2f, delta_column
		);
	}
	ImGui::TableHeadersRow();

	const auto idle = [](const PerfStats::PassStats& pass) {
		return pass.perFrame() < 0.005f && pass.cpu_avg * pass.presence < 0.005f;
	};
	std::vector<size_t> order;
	order.reserve(m_stats.passes().size());
	for (size_t i = 0; i < m_stats.passes().size(); ++i) {
		if (!m_hide_idle_passes || !idle(m_stats.passes()[i])) {
			order.push_back(i);
		}
	}

	bool sorted = false;
	if (const ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs(); specs != nullptr && specs->SpecsCount > 0) {
		const ImGuiTableColumnSortSpecs& spec = specs->Specs[0];
		const bool ascending = spec.SortDirection == ImGuiSortDirection_Ascending;
		const auto key = [&](size_t i) -> float {
			const PerfStats::PassStats& pass = m_stats.passes()[i];
			switch (spec.ColumnUserID) {
				case peak_column: return pass.gpu_peak;
				case cpu_column: return pass.cpu_avg;
				case runs_column: return pass.runs * pass.presence;
				case delta_column: return pass.baseline >= 0.0f ? pass.perFrame() - pass.baseline : pass.perFrame();
				default: return pass.perFrame();
			}
		};
		std::ranges::stable_sort(order, [&](size_t a, size_t b) { return ascending ? key(a) < key(b) : key(a) > key(b); });
		sorted = true;
	}

	for (const size_t i : order) {
		const PerfStats::PassStats& pass = m_stats.passes()[i];
		const bool is_idle = idle(pass);
		const bool absent = pass.presence <= 0.0f;
		ImGui::TableNextRow();
		ImGui::PushID(static_cast<int>(i));

		ImGui::TableNextColumn();
		perfSwatch(row_colors[i]);
		const int indent = sorted ? 0 : static_cast<int>(pass.depth * 2);
		if (is_idle || absent) {
			ImGui::TextDisabled("%*s%s", indent, "", pass.name.c_str());
		} else {
			ImGui::Text("%*s%s", indent, "", pass.name.c_str());
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip(
			    "%s\n"
			    "GPU   %.3f ms when it runs, %.3f ms per frame\n"
			    "Peak  %.3f ms (worst frame of the last 0.5 s)\n"
			    "CPU   %.3f ms recording\n"
			    "Runs  %.1f per frame, in %.0f%% of frames",
			    pass.name.c_str(),
			    pass.gpu_avg,
			    pass.perFrame(),
			    pass.gpu_peak,
			    pass.cpu_avg,
			    pass.runs,
			    pass.presence * 100.0f
			);
		}

		ImGui::TableNextColumn();
		ImGui::Text("%5.2f", pass.perFrame());

		ImGui::TableNextColumn();
		const bool spiky = pass.gpu_peak > 0.25f && pass.gpu_peak > pass.gpu_avg * 2.0f;
		if (spiky) {
			ImGui::TextColored(k_perf_warn, "%5.2f", pass.gpu_peak);
		} else {
			ImGui::TextDisabled("%5.2f", pass.gpu_peak);
		}

		ImGui::TableNextColumn();
		ImGui::Text("%5.2f", pass.cpu_avg * pass.presence);

		ImGui::TableNextColumn();
		if (absent) {
			ImGui::TextDisabled("not run");
		} else if (pass.presence < 0.995f) {
			ImGui::Text("%.0f @ %.0f%%", pass.runs, pass.presence * 100.0f);
		} else {
			ImGui::Text("%.0f", pass.runs);
		}

		if (has_baseline) {
			ImGui::TableNextColumn();
			if (pass.baseline < 0.0f) {
				ImGui::TextColored(k_perf_warn, "new");
			} else {
				const float delta = pass.perFrame() - pass.baseline;
				if (std::abs(delta) < 0.02f) {
					ImGui::TextDisabled("  =");
				} else {
					ImGui::TextColored(delta < 0.0f ? k_perf_good : k_perf_bad, "%+.2f", delta);
				}
			}
		}
		ImGui::PopID();
	}

	if (!sorted && unscoped_ms >= 0.01f) {
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		perfSwatch(k_unscoped_color);
		ImGui::TextDisabled("Unscoped");
		ImGui::TableNextColumn();
		ImGui::TextDisabled("%5.2f", unscoped_ms);
	}
	ImGui::EndTable();
}

void PerfWindow::drawMemoryTab() {
	auto* renderer = VulkanRenderer::instance;
	const VulkanCore& core = renderer->getCore();

	ImGui::SeparatorText("Process RAM");
	const PerfProcessMemory ram = perfProcessMemory();
	ImGui::Text("In use     %.0f MiB", perfMiB(ram.working_set));
	ImGui::SameLine();
	ImGui::TextDisabled("peak %.0f MiB", perfMiB(ram.peak_working_set));
	if (ram.committed > 0) {
		ImGui::Text("Committed  %.0f MiB", perfMiB(ram.committed));
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("Memory promised to the process, counted against RAM plus page file even where never touched");
		}
	}

	ImGui::SeparatorText("Voxel pools");
	drawBrickPool("runtime", voxel::createdRuntimeBrickPool());
	drawBrickPool("procedural", voxel::createdProceduralBrickPool());
	if (ImGui::BeginTable("##perf_voxel_limits", 2, ImGuiTableFlags_SizingStretchProp)) {
		for (const std::string_view key :
		     {"voxel.pools.runtime_bricks",
		      "voxel.pools.procedural_bricks",
		      "voxel.limits.max_bricks_per_axis",
		      "voxel.limits.max_bricks",
		      "physics.debris.max_particles",
		      "physics.debris.max_spawns_per_step"}) {
			if (toast::params::ParamBase* entry = toast::params::Registry::get().find(key); entry != nullptr) {
				drawSettingRow(entry);
			}
		}
		ImGui::EndTable();
	}

	ImGui::SeparatorText("GPU memory heaps");
	if (!core.isMemoryBudgetSupported()) {
		ImGui::TextColored(k_perf_warn, "Estimated: VK_EXT_memory_budget is unavailable");
	}
	const auto budgets = core.getAllocator().getHeapBudgets();
	const auto properties = core.getPhysicalDevice().getMemoryProperties();
	for (uint32_t heap = 0; heap < properties.memoryHeapCount && heap < budgets.size(); ++heap) {
		const auto& budget = budgets[heap];
		if (budget.budget == 0) {
			continue;
		}
		const bool device_local =
		    (properties.memoryHeaps[heap].flags & vk::MemoryHeapFlagBits::eDeviceLocal) != vk::MemoryHeapFlags {};
		const float fraction = std::clamp(static_cast<float>(budget.usage) / static_cast<float>(budget.budget), 0.0f, 1.0f);

		ImGui::Text("Heap %u  %s", heap, device_local ? "device local" : "host");
		ImGui::SameLine();
		ImGui::TextDisabled("%.0f MiB total", perfMiB(properties.memoryHeaps[heap].size));

		const std::string label = std::format("{:.0f} / {:.0f} MiB", perfMiB(budget.usage), perfMiB(budget.budget));
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram, perfTextColor(perfLevel(fraction, 0.75f, 0.9f)));
		ImGui::ProgressBar(fraction, ImVec2(ImGui::GetFontSize() * 30.0f, 0.0f), label.c_str());
		ImGui::PopStyleColor();

		const auto& stats = budget.statistics;
		const double packing =
		    stats.blockBytes > 0 ? static_cast<double>(stats.allocationBytes) / static_cast<double>(stats.blockBytes) * 100.0 : 0.0;
		ImGui::TextDisabled(
		    "  engine %.1f MiB in %u allocations, %u blocks of %.1f MiB (%.0f%% packed)",
		    perfMiB(stats.allocationBytes),
		    stats.allocationCount,
		    stats.blockCount,
		    perfMiB(stats.blockBytes),
		    packing
		);
	}

	ImGui::SeparatorText("Uploads");
	const VulkanRenderer::UploadStats uploads = renderer->uploadStats();
	ImGui::Text("Transfer slots   %u / %u in flight", uploads.slots_in_flight, uploads.slot_count);
	ImGui::Text("Batches pending  %zu", uploads.batches_in_flight);
	ImGui::Text("Jobs waiting     %zu", uploads.waiting_jobs);
	const float staging =
	    uploads.host_budget > 0
	        ? std::clamp(static_cast<float>(uploads.host_bytes) / static_cast<float>(uploads.host_budget), 0.0f, 1.0f)
	        : 0.0f;
	const std::string staging_label =
	    std::format("staging {:.1f} / {:.0f} MiB", perfMiB(uploads.host_bytes), perfMiB(uploads.host_budget));
	ImGui::ProgressBar(staging, ImVec2(ImGui::GetFontSize() * 30.0f, 0.0f), staging_label.c_str());

	const VideoTextures::CacheStats video = VideoTextures::cacheStats();
	const float video_fill =
	    video.budget_bytes > 0
	        ? std::clamp(static_cast<float>(video.decoded_bytes) / static_cast<float>(video.budget_bytes), 0.0f, 1.0f)
	        : 0.0f;
	const std::string video_label = std::format(
	    "video cache {:.1f} / {:.0f} MiB ({:.1f} reserved)",
	    perfMiB(video.decoded_bytes),
	    perfMiB(video.budget_bytes),
	    perfMiB(video.reserved_bytes)
	);
	ImGui::ProgressBar(video_fill, ImVec2(ImGui::GetFontSize() * 30.0f, 0.0f), video_label.c_str());
	if (video.streaming_videos > 0) {
		ImGui::TextDisabled(
		    "%u video(s) over budget, streaming through %.1f MiB of buffers", video.streaming_videos, perfMiB(video.streaming_bytes)
		);
	}

	ImGui::SeparatorText("Async compute");
	const AsyncCompute& compute = core.asyncCompute();
	const AsyncCompute::Ticket submitted = compute.lastSubmittedTicket();
	const AsyncCompute::Ticket completed = compute.completedTicket();
	ImGui::Text("Queue family     %u", compute.queueFamilyIndex());
	ImGui::Text("Jobs in flight   %llu", static_cast<unsigned long long>(submitted > completed ? submitted - completed : 0));
	ImGui::TextDisabled(
	    "Tickets: %llu submitted, %llu completed",
	    static_cast<unsigned long long>(submitted),
	    static_cast<unsigned long long>(completed)
	);
}

void PerfWindow::drawSceneTab() {
	const auto* frame = VulkanRenderer::instance->renderingFrame();
	if (frame == nullptr) {
		ImGui::TextDisabled("No frame");
		return;
	}
	const auto visible_meshes = std::ranges::count_if(frame->mesh_instances, [](const auto& proxy) { return proxy.visible; });
	const auto visible_voxels = std::ranges::count_if(frame->voxel_instances, [](const auto& proxy) { return proxy.visible; });

	if (ImGui::BeginTable("##perf_scene", 2, ImGuiTableFlags_SizingFixedFit)) {
		const auto row = [](const char* label, const std::string& value) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextDisabled("%s", label);
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(value.c_str());
		};
		row("Mesh instances", std::format("{} visible of {}", visible_meshes, frame->mesh_instances.size()));
		row("Material ranges", std::format("{}", frame->material_ranges.size()));
		row("Voxel volumes", std::format("{} visible of {}", visible_voxels, frame->voxel_instances.size()));
		row("Lights", std::format("{} of {} submitted", frame->lights.size(), frame->light_stats.submitted));
		ImGui::EndTable();
	}

	if (const GiClipmapPass* clipmap = VulkanRenderer::instance->giClipmapPass(); clipmap != nullptr && clipmap->isEnabled()) {
		ImGui::SeparatorText("Radiance clipmap fill");
		const GiClipmapPass::Stats clip = clipmap->stats();
		const bool edits_full = clip.edit_boxes >= GiDirtyBoxes::k_max_boxes;
		ImGui::Text(
		    "%u edits in %u of %u boxes, %u body boxes", clip.edits, clip.edit_boxes, GiDirtyBoxes::k_max_boxes, clip.body_boxes
		);
		if (edits_full) {
			ImGui::SameLine();
			ImGui::TextColored(k_perf_warn, "full, the rest merged into the last box");
		}
		if (clip.history_lost) {
			ImGui::TextColored(k_perf_warn, "Change history lost so every level refilled whole");
		}
		if (ImGui::BeginTable("##perf_gi_clip", 5, ImGuiTableFlags_SizingFixedFit)) {
			ImGui::TableSetupColumn("Level");
			ImGui::TableSetupColumn("Boxes");
			ImGui::TableSetupColumn("Cells");
			ImGui::TableSetupColumn("Largest box");
			ImGui::TableSetupColumn("Queued");
			ImGui::TableHeadersRow();
			for (uint32_t i = 0; i < clip.levels && i < GiClipmapPass::k_max_levels; ++i) {
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::Text("l%u%s", i, clip.whole[i] ? " whole" : "");
				ImGui::TableNextColumn();
				ImGui::Text("%u", clip.boxes[i]);
				ImGui::TableNextColumn();
				ImGui::Text("%llu", static_cast<unsigned long long>(clip.cells[i]));
				ImGui::TableNextColumn();
				ImGui::Text("%llu", static_cast<unsigned long long>(clip.largest[i]));
				ImGui::TableNextColumn();
				ImGui::Text("%llu", static_cast<unsigned long long>(clip.queued[i]));
			}
			ImGui::EndTable();
		}
	}
}

void PerfWindow::drawShadowsTab() {
	if (const auto* frame = VulkanRenderer::instance->renderingFrame(); frame != nullptr) {
		const auto& lights = frame->light_stats;
		const auto slots = [](const char* label, uint32_t used, uint32_t budget, uint32_t denied) {
			const float fraction = budget > 0 ? std::clamp(static_cast<float>(used) / static_cast<float>(budget), 0.0f, 1.0f) : 1.0f;
			ImGui::PushStyleColor(ImGuiCol_PlotHistogram, denied > 0 ? k_perf_warn : k_perf_good);
			const std::string text = std::format("{} {} of {}", label, used, budget);
			ImGui::ProgressBar(fraction, ImVec2(ImGui::GetFontSize() * 14.0f, 0.0f), text.c_str());
			ImGui::PopStyleColor();
			if (denied > 0) {
				ImGui::SameLine();
				ImGui::TextColored(k_perf_warn, "full, %u visible lights cast no shadow", denied);
			}
		};
		ImGui::SeparatorText("Slots");
		slots("Spot", lights.spot_shadows, shadows::spotShadowBudget(), lights.spot_denied);
		slots("Point", lights.point_shadows, shadows::pointShadowBudget(), lights.point_denied);
		ImGui::TextDisabled("Nearest lights win. Raise a budget or lower Shadow Distance on lights that need none");
	}

	ImGui::SeparatorText("Settings");
	if (ImGui::BeginTable("##perf_shadow_settings", 2, ImGuiTableFlags_SizingStretchProp)) {
		if (const toast::params::GroupBase* group = toast::params::Registry::get().findGroup("renderer"); group != nullptr) {
			for (toast::params::ParamBase* param : group->params()) {
				if (param->id().starts_with("shadows.")) {
					drawSettingRow(param);
				}
			}
		}
		ImGui::EndTable();
	}
	ImGui::TextDisabled("Saved like the project settings window. Hover a name for what it costs");
}

void PerfWindow::drawQualityTab() {
	auto& registry = toast::params::Registry::get();
	const auto rows = [&registry](const char* id, std::initializer_list<std::string_view> keys, bool preset_driven = false) {
		if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) {
			return;
		}
		for (const std::string_view key : keys) {
			if (toast::params::ParamBase* entry = registry.find(key); entry != nullptr) {
				drawSettingRow(entry, preset_driven);
			}
		}
		ImGui::EndTable();
	};

	rows("##perf_quality_preset", {"renderer.quality.preset", "renderer.quality.ray_tracing"});

	const auto& core = VulkanRenderer::instance->getCore();
	const bool tracing = core.isRayTracingSupported();
	ImGui::TextColored(tracing ? k_perf_good : k_perf_warn, "Ray tracing %s", tracing ? "in use" : "not in use");
	ImGui::SameLine();
	ImGui::TextDisabled("%s", std::string(core.rayTracingReason()).c_str());

	const bool hdr_active = VulkanRenderer::instance->hdrOutput();
	ImGui::TextColored(hdr_active ? k_perf_good : k_perf_warn, "HDR output %s", hdr_active ? "on" : "off");
	rows("##perf_display_hdr", {"renderer.display.hdr", "renderer.display.hdr_paper_white", "renderer.display.hdr_peak"});
	if (const toast::params::ParamBase* hdr_setting = registry.find("renderer.display.hdr"); hdr_setting != nullptr) {
		const bool wanted = std::get<bool>(std::get<toast::params::Scalar>(hdr_setting->snapshot()));
		if (wanted && !hdr_active) {
			ImGui::PushStyleColor(ImGuiCol_Text, k_perf_warn);
			ImGui::TextWrapped("SDR is in use. Turn HDR on for this display");
			ImGui::PopStyleColor();
		} else if (!wanted && hdr_active) {
			ImGui::PushStyleColor(ImGuiCol_Text, k_perf_warn);
			ImGui::TextWrapped("Restart needed to go back to SDR");
			ImGui::PopStyleColor();
		}
	}

	const toast::params::ParamBase* preset = registry.find("renderer.quality.preset");
	const size_t tier_count = preset != nullptr ? preset->options().size() - 1 : 0;
	const int64_t preset_value = preset != nullptr ? std::get<int64_t>(std::get<toast::params::Scalar>(preset->snapshot())) : 0;
	const bool custom = preset == nullptr || std::cmp_greater_equal(preset_value, tier_count);
	const bool rt_tier = !custom && std::cmp_greater_equal(preset_value, tier_count / 2);

	// applies at device creation
	const auto warn = [](const char* text) {
		ImGui::PushStyleColor(ImGuiCol_Text, k_perf_warn);
		ImGui::TextWrapped("%s", text);
		ImGui::PopStyleColor();
	};
	if (ShaderCompiler::rayTracingMode() != core.rayTracingStartupMode()) {
		warn("Restart needed");
	}
	if (rt_tier && !tracing) {
		warn("RT preset runs its non RT tier because ray tracing is not enabled");
	} else if (!custom && !rt_tier && tracing) {
		warn("Non RT preset with ray tracing still on");
	}

	if (toast::params::ParamBase* scale = registry.find("renderer.quality.render_scale");
	    scale != nullptr && ImGui::BeginTable("##perf_quality_scale", 2, ImGuiTableFlags_SizingStretchProp)) {
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(std::string {scale->name()}.c_str());
		ImGui::TableNextColumn();
		ImGui::SetNextItemWidth(-FLT_MIN);
		const auto forced_scale = presetDrivenValue("renderer.quality.render_scale");
		if (!m_render_scale_editing) {
			m_render_scale_edit =
			    static_cast<float>(std::get<double>(std::get<toast::params::Scalar>(forced_scale.value_or(scale->snapshot()))));
		}
		ImGui::SliderFloat(
		    "##value",
		    &m_render_scale_edit,
		    static_cast<float>(std::get<double>(*scale->minValue())),
		    static_cast<float>(std::get<double>(*scale->maxValue())),
		    "%.2f"
		);
		m_render_scale_editing = ImGui::IsItemActive();
		if (ImGui::IsItemDeactivatedAfterEdit()) {
			if (forced_scale.has_value()) {
				requestCustomPreset();
			}
			VulkanRenderer::instance->requestSettingValue(
			    "renderer.quality.render_scale", toast::params::Value {toast::params::Scalar {static_cast<double>(m_render_scale_edit)}}
			);
		}
		ImGui::EndTable();

		const auto* renderer = VulkanRenderer::instance;
		const vk::Extent2D render = renderer->renderExtent();
		const vk::Extent2D output = renderer->getOutputTarget().getExtent();
		ImGui::TextDisabled("%ux%u of %ux%u", render.width, render.height, output.width, output.height);

		const std::string dlss_reason = renderer->dlssFailureReason();
		if (renderer->dlssActive()) {
			ImGui::TextDisabled("AA: DLSS");
		} else if (!renderer->taaEnabled()) {
			ImGui::TextDisabled("AA: off");
		} else if (!dlss_reason.empty()) {
			ImGui::TextDisabled("AA: TAA (DLSS unavailable: %s)", dlss_reason.c_str());
		} else {
			ImGui::TextDisabled("AA: TAA");
		}
	}

	ImGui::SeparatorText(custom ? "Preset Custom" : "Set by the preset, editing one switches to Custom");
	rows(
	    "##perf_quality_driven",
	    {"renderer.quality.ssr",
			 "renderer.quality.motion_blur",
			 "renderer.quality.ssr_reach",
			 "renderer.quality.ssr_steps",
			 "renderer.voxels.shadow_maps_only",
			 "renderer.quality.ssao",
			 "renderer.voxels.traced_specular",
			 "renderer.voxels.specular_roughness",
			 "renderer.voxels.specular_reach",
			 "renderer.voxels.light_candidates",
			 "renderer.voxels.ambient_rays",
			 "renderer.voxels.glass_shadows",
			 "renderer.volumetrics.quality",
			 "renderer.gi.enabled",
			 "renderer.gi.quality",
			 "renderer.shadows.distance",
			 "renderer.shadows.spot_budget",
			 "renderer.shadows.point_budget"},
	    true
	);

	ImGui::SeparatorText("Always");
	rows(
	    "##perf_quality_always",
	    {"renderer.quality.bloom",
			 "renderer.quality.taa",
			 "renderer.quality.antialiasing",
			 "renderer.quality.taa_history",
			 "renderer.quality.fxaa",
			 "renderer.quality.lens_flare",
			 "renderer.quality.motion_blur_strength",
			 "renderer.quality.motion_blur_max_length",
			 "renderer.quality.motion_blur_samples",
			 "renderer.quality.traced_shadows",
			 "renderer.volumetrics.enabled"}
	);
}

void PerfWindow::draw() {
	ZoneScoped;
	m_stats.update(ImGui::GetIO().DeltaTime * 1000.0f);

	const ImGuiIO& io = ImGui::GetIO();
	ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 12.0f, 12.0f), ImGuiCond_FirstUseEver, ImVec2(1.0f, 0.0f));
	ImGui::SetNextWindowBgAlpha(0.88f);

	ImGuiWindowFlags flags = ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
	if (!m_expanded) {
		flags |= ImGuiWindowFlags_AlwaysAutoResize;
	} else {
		const float font = ImGui::GetFontSize();
		ImGui::SetNextWindowSizeConstraints(ImVec2(font * 24.0f, font * 12.0f), ImVec2(io.DisplaySize.x, io.DisplaySize.y));
		if (m_apply_expanded_size) {
			m_apply_expanded_size = false;
			const float width = std::min(m_expanded_width > 0.0f ? m_expanded_width : font * 38.0f, io.DisplaySize.x);
			const float height = std::min(m_expanded_height > 0.0f ? m_expanded_height : font * 34.0f, io.DisplaySize.y);
			ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);
			ImGui::SetNextWindowPos(
			    ImVec2(
			        std::clamp(m_window_x, 0.0f, std::max(0.0f, io.DisplaySize.x - width)),
			        std::clamp(m_window_y, 0.0f, std::max(0.0f, io.DisplaySize.y - height))
			    ),
			    ImGuiCond_Always
			);
			m_expanded_width = width;
			m_expanded_height = height;
		}
	}

	const bool open = ImGui::Begin("Performance", nullptr, flags);
	if (open) {
		const ImVec2 pos = ImGui::GetWindowPos();
		m_window_x = pos.x;
		m_window_y = pos.y;
		if (m_expanded) {
			const ImVec2 size = ImGui::GetWindowSize();
			m_expanded_width = size.x;
			m_expanded_height = size.y;
		}
	}
	if (!open || !m_stats.hasSample()) {
		if (open) {
			ImGui::TextDisabled("Sampling...");
		}
		ImGui::End();
		return;
	}

	drawSummary(m_stats.hasGpu());

	if (ImGui::SmallButton(m_expanded ? "Hide details" : "Details")) {
		m_expanded = !m_expanded;
		m_apply_expanded_size = m_expanded;
	}

	if (m_expanded && ImGui::BeginTabBar("##perf_tabs")) {
		if (ImGui::BeginTabItem("Frame")) {
			drawFrameTab();
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("GPU")) {
			drawGpuTab();
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Memory")) {
			drawMemoryTab();
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Scene")) {
			drawSceneTab();
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Shadows")) {
			drawShadowsTab();
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Quality")) {
			drawQualityTab();
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}

	ImGui::End();
}

}

#endif
