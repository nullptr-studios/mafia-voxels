#include "renderer/passes/debug/perf_export.hpp"

#include "../../../../ffi/renderer.h"

#if defined(TOAST_DEV_TOOLS)
#include "renderer/compute/async_compute.hpp"
#include "renderer/core/vulkan_core.hpp"
#include "renderer/lighting/shadow_constants.hpp"
#include "renderer/passes/debug/perf_stats.hpp"
#include "renderer/passes/lighting/gi_clipmap_pass.hpp"
#include "renderer/resources/video_textures.hpp"
#include "renderer/settings/renderer_settings.hpp"
#include "renderer/shaders/shader_compiler.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <toast/settings/registry.hpp>
#include <toast/settings/text.hpp>
#include <utility>
#include <vector>
#endif

namespace renderer::perf_export {

#if defined(TOAST_DEV_TOOLS)
namespace {

using json = nlohmann::json;
using toast::params::ParamBase;
using toast::params::Scalar;
using toast::params::Type;
using toast::params::Value;

struct SettingEdit {
	std::string path;
	double value = 0.0;
	bool preset_driven = false;
	bool commit = false;
};

struct Pending {
	std::optional<bool> baseline;
	std::vector<SettingEdit> edits;
};

std::atomic<bool> g_active {false};
std::mutex g_mutex;
Pending g_pending;
std::string g_snapshot = R"({"available":false})";

std::unique_ptr<PerfStats> g_stats;
std::chrono::steady_clock::time_point g_last_publish;

auto colorOf(uint32_t rgba) -> json {
	return json::array({rgba & 0xFFu, (rgba >> 8) & 0xFFu, (rgba >> 16) & 0xFFu});
}

auto verdictJson(const PerfStats::Verdict& v) -> json {
	return {
	  { "label",  v.label},
    {   "bad",    v.bad},
    {  "warn",   v.warn},
    {"detail", v.detail}
	};
}

auto pathOf(const ParamBase& param) -> std::string {
	return std::string {param.group()->name()} + "." + std::string {param.id()};
}

auto scalarJson(const Scalar& scalar) -> json {
	return std::visit(
	    [](const auto& v) -> json {
		    using T = std::decay_t<decltype(v)>;
		    if constexpr (std::is_same_v<T, toast::params::AssetRef>) {
			    return v.uri;
		    } else if constexpr (
		        std::is_same_v<T, bool> || std::is_same_v<T, int64_t> || std::is_same_v<T, double> || std::is_same_v<T, std::string>
		    ) {
			    return v;
		    } else {
			    return nullptr;
		    }
	    },
	    scalar
	);
}

// the row the performance window draws for a setting
auto settingJson(ParamBase* param, bool preset_driven = false) -> json {
	const std::string path = pathOf(*param);
	json row;
	row["path"] = path;
	row["name"] = std::string {param->name()};
	row["description"] = std::string {param->description()};
	row["restart"] = param->requiresRestart();

	Value value = param->snapshot();
	bool leaves_tier = false;
	if (preset_driven) {
		if (auto forced = presetDrivenValue(path); forced.has_value()) {
			value = std::move(*forced);
			leaves_tier = true;
		}
	}
	row["preset_driven"] = leaves_tier;

	const Scalar* scalar = std::get_if<Scalar>(&value);
	if (scalar == nullptr) {
		row["type"] = "array";
		return row;
	}
	switch (param->type()) {
		case Type::boolean: row["type"] = "bool"; break;
		case Type::integer: {
			row["type"] = "int";
			json options = json::array();
			for (const auto& option : param->options()) {
				options.push_back(std::string {option});
			}
			row["options"] = std::move(options);
			break;
		}
		case Type::floating: row["type"] = "float"; break;
		case Type::string: row["type"] = "string"; break;
		case Type::asset: row["type"] = "asset"; break;
		default:
			row["type"] = "text";
			row["value"] = toast::params::toText(value, param->type());
			return row;
	}
	row["value"] = scalarJson(*scalar);
	if (const auto min = param->minValue(), max = param->maxValue(); min && max) {
		row["min"] = scalarJson(*min);
		row["max"] = scalarJson(*max);
	}
	return row;
}

auto rowsJson(std::initializer_list<std::string_view> keys, bool preset_driven = false) -> json {
	json rows = json::array();
	for (const std::string_view key : keys) {
		if (ParamBase* entry = toast::params::Registry::get().find(key); entry != nullptr) {
			rows.push_back(settingJson(entry, preset_driven));
		}
	}
	return rows;
}

auto passesJson(const PerfStats& stats) -> json {
	json passes = json::array();
	for (const PerfStats::PassStats& pass : stats.passes()) {
		passes.push_back({
		  {    "name",     pass.name},
		  {   "depth",    pass.depth},
		  { "gpu_avg",  pass.gpu_avg},
		  {"gpu_peak", pass.gpu_peak},
		  { "cpu_avg",  pass.cpu_avg},
		  {    "runs",     pass.runs},
		  {"presence", pass.presence},
		  {"baseline", pass.baseline}
		});
	}
	return passes;
}

auto poolJson(const char* name, const voxel::BrickPool* pool) -> json {
	if (pool == nullptr) {
		return {
		  {   "name",  name},
      {"created", false}
		};
	}
	return {
	  {        "name",                   name},
	  {     "created",                   true},
	  {    "capacity",       pool->capacity()},
	  {   "allocated", pool->allocatedCount()},
	  {"slots_in_use",     pool->slotsInUse()}
	};
}

auto memoryJson() -> json {
	auto* renderer = VulkanRenderer::instance;
	const VulkanCore& core = renderer->getCore();
	json j;

	const PerfProcessMemory ram = perfProcessMemory();
	j["working_set"] = ram.working_set;
	j["peak_working_set"] = ram.peak_working_set;
	j["committed"] = ram.committed;

	j["bytes_per_brick"] = k_perf_bytes_per_brick;
	j["pools"] = json::array(
	    {poolJson("runtime", voxel::createdRuntimeBrickPool()), poolJson("procedural", voxel::createdProceduralBrickPool())}
	);
	j["limits"] = rowsJson(
	    {"voxel.pools.runtime_bricks",
			 "voxel.pools.procedural_bricks",
			 "voxel.limits.max_bricks_per_axis",
			 "voxel.limits.max_bricks",
			 "physics.debris.max_particles",
			 "physics.debris.max_spawns_per_step"}
	);

	j["budget_supported"] = core.isMemoryBudgetSupported();
	json heaps = json::array();
	const auto budgets = core.getAllocator().getHeapBudgets();
	const auto properties = core.getPhysicalDevice().getMemoryProperties();
	for (uint32_t heap = 0; heap < properties.memoryHeapCount && heap < budgets.size(); ++heap) {
		const auto& budget = budgets[heap];
		if (budget.budget == 0) {
			continue;
		}
		const auto& stats = budget.statistics;
		heaps.push_back({
		  {           "index",                                                                                                  heap},
		  {    "device_local", (properties.memoryHeaps[heap].flags & vk::MemoryHeapFlagBits::eDeviceLocal) != vk::MemoryHeapFlags {}},
		  {            "size",                                                                     properties.memoryHeaps[heap].size},
		  {           "usage",                                                                                          budget.usage},
		  {          "budget",                                                                                         budget.budget},
		  {"allocation_bytes",                                                                                 stats.allocationBytes},
		  {"allocation_count",                                                                                 stats.allocationCount},
		  {     "block_count",                                                                                      stats.blockCount},
		  {     "block_bytes",                                                                                      stats.blockBytes}
		});
	}
	j["heaps"] = std::move(heaps);

	const VulkanRenderer::UploadStats uploads = renderer->uploadStats();
	j["uploads"] = {
	  {  "slots_in_flight",   uploads.slots_in_flight},
	  {       "slot_count",        uploads.slot_count},
	  {"batches_in_flight", uploads.batches_in_flight},
	  {     "waiting_jobs",      uploads.waiting_jobs},
	  {       "host_bytes",        uploads.host_bytes},
	  {      "host_budget",       uploads.host_budget}
	};

	const VideoTextures::CacheStats video = VideoTextures::cacheStats();
	j["video"] = {
	  {   "decoded_bytes",    video.decoded_bytes},
	  {    "budget_bytes",     video.budget_bytes},
	  {  "reserved_bytes",   video.reserved_bytes},
	  {"streaming_videos", video.streaming_videos},
	  { "streaming_bytes",  video.streaming_bytes}
	};

	const AsyncCompute& compute = core.asyncCompute();
	j["compute"] = {
	  {   "family",    compute.queueFamilyIndex()},
    {"submitted", compute.lastSubmittedTicket()},
    {"completed",     compute.completedTicket()}
	};
	return j;
}

auto sceneJson() -> json {
	const auto* frame = VulkanRenderer::instance->renderingFrame();
	if (frame == nullptr) {
		return {
		  {"frame", false}
		};
	}
	json j;
	j["frame"] = true;
	j["meshes"] = frame->mesh_instances.size();
	j["meshes_visible"] = std::ranges::count_if(frame->mesh_instances, [](const auto& proxy) { return proxy.visible; });
	j["material_ranges"] = frame->material_ranges.size();
	j["voxels"] = frame->voxel_instances.size();
	j["voxels_visible"] = std::ranges::count_if(frame->voxel_instances, [](const auto& proxy) { return proxy.visible; });
	j["lights"] = frame->lights.size();
	j["lights_submitted"] = frame->light_stats.submitted;

	if (const GiClipmapPass* clipmap = VulkanRenderer::instance->giClipmapPass(); clipmap != nullptr && clipmap->isEnabled()) {
		const GiClipmapPass::Stats clip = clipmap->stats();
		json levels = json::array();
		for (uint32_t i = 0; i < clip.levels && i < GiClipmapPass::k_max_levels; ++i) {
			levels.push_back({
			  {  "whole",   clip.whole[i]},
			  {  "boxes",   clip.boxes[i]},
			  {  "cells",   clip.cells[i]},
			  {"largest", clip.largest[i]},
			  { "queued",  clip.queued[i]}
			});
		}
		j["clipmap"] = {
		  {       "edits",                clip.edits},
		  {  "edit_boxes",           clip.edit_boxes},
		  {   "max_boxes", GiDirtyBoxes::k_max_boxes},
		  {  "body_boxes",           clip.body_boxes},
		  {"history_lost",         clip.history_lost},
		  {      "levels",         std::move(levels)}
		};
	}
	return j;
}

auto shadowsJson() -> json {
	json j;
	if (const auto* frame = VulkanRenderer::instance->renderingFrame(); frame != nullptr) {
		const auto& lights = frame->light_stats;
		j["slots"] = {
		  {   "spot_used",          lights.spot_shadows},
		  { "spot_budget",  shadows::spotShadowBudget()},
		  { "spot_denied",           lights.spot_denied},
		  {  "point_used",         lights.point_shadows},
		  {"point_budget", shadows::pointShadowBudget()},
		  {"point_denied",          lights.point_denied}
		};
	}
	json rows = json::array();
	if (const toast::params::GroupBase* group = toast::params::Registry::get().findGroup("renderer"); group != nullptr) {
		for (ParamBase* param : group->params()) {
			if (param->id().starts_with("shadows.")) {
				rows.push_back(settingJson(param));
			}
		}
	}
	j["settings"] = std::move(rows);
	return j;
}

auto qualityJson() -> json {
	auto& registry = toast::params::Registry::get();
	auto* renderer = VulkanRenderer::instance;
	const auto& core = renderer->getCore();
	json j;

	j["preset"] = rowsJson({"renderer.quality.preset", "renderer.quality.ray_tracing"});
	j["tracing"] = core.isRayTracingSupported();
	j["tracing_reason"] = std::string(core.rayTracingReason());
	j["hdr_active"] = renderer->hdrOutput();
	j["hdr_display"] = renderer->displayHdr();
	j["hdr"] = rowsJson({"renderer.display.hdr", "renderer.display.hdr_paper_white", "renderer.display.hdr_peak"});
	if (const ParamBase* hdr_setting = registry.find("renderer.display.hdr"); hdr_setting != nullptr) {
		j["hdr_wanted"] = std::get<bool>(std::get<Scalar>(hdr_setting->snapshot()));
	}

	const ParamBase* preset = registry.find("renderer.quality.preset");
	const size_t tier_count = preset != nullptr ? preset->options().size() - 1 : 0;
	const int64_t preset_value = preset != nullptr ? std::get<int64_t>(std::get<Scalar>(preset->snapshot())) : 0;
	const bool custom = preset == nullptr || std::cmp_greater_equal(preset_value, tier_count);
	j["custom"] = custom;
	j["rt_tier"] = !custom && std::cmp_greater_equal(preset_value, tier_count / 2);
	j["restart_needed"] = ShaderCompiler::rayTracingMode() != core.rayTracingStartupMode();

	if (ParamBase* scale = registry.find("renderer.quality.render_scale"); scale != nullptr) {
		json row = settingJson(scale, true);
		const vk::Extent2D render = renderer->renderExtent();
		const vk::Extent2D output = renderer->getOutputTarget().getExtent();
		row["render"] = json::array({render.width, render.height});
		row["output"] = json::array({output.width, output.height});
		j["render_scale"] = std::move(row);
	}

	// dlss picked but the frame is resolved by taa, with why
	if (const ParamBase* aa = registry.find("renderer.quality.antialiasing"); aa != nullptr) {
		const bool dlss_selected = std::get<int64_t>(std::get<Scalar>(aa->snapshot())) == 1;
		if (dlss_selected && renderer->taaEnabled() && !renderer->dlssActive()) {
			const std::string reason = renderer->dlssFailureReason();
			j["dlss_unavailable"] = reason.empty() ? std::string {"DLSS is not available"} : "DLSS is not available: " + reason;
		}
	}

	j["driven"] = rowsJson(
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
	j["always"] = rowsJson(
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
	return j;
}

auto snapshotJson(const PerfStats& stats) -> std::string {
	if (!stats.hasSample()) {
		return R"({"available":true,"sampling":true})";
	}
	auto* renderer = VulkanRenderer::instance;
	const PerfStats::Sample& s = stats.sample();
	const bool has_gpu = stats.hasGpu();
	const GpuTimer* timer = renderer->gpuTimer();

	json j;
	j["available"] = true;
	j["serial"] = stats.serial();
	j["has_gpu"] = has_gpu;
	j["gpu_supported"] = timer != nullptr && timer->supported();
	j["interval_ms"] = stats.intervalMs();
	j["gpu_ms"] = stats.gpuMs();
	j["budget_ms"] = stats.budgetMs();
	j["cap"] = renderer->effectiveFrameRateLimit();
	j["focused"] = renderer->applicationFocused();

	j["sample"] = {
	  {        "render_fps",         s.render_fps},
	  {          "game_fps",           s.game_fps},
	  {         "tick_rate",          s.tick_rate},
	  {"skipped_per_second", s.skipped_per_second},
	  {    "repeated_ratio",     s.repeated_ratio},
	  {        "wait_ratio",         s.wait_ratio},
	  {         "upload_ms",          s.upload_ms},
	  {         "record_ms",          s.record_ms},
	  {         "submit_ms",          s.submit_ms},
	  {          "build_ms",           s.build_ms},
	  {      "slot_wait_ms",       s.slot_wait_ms},
	  {   "p99_interval_ms",    s.p99_interval_ms},
	  {   "max_interval_ms",    s.max_interval_ms}
	};

	json interval = json::array();
	json gpu = json::array();
	const int offset = stats.historyOffset();
	for (size_t i = 0; i < stats.filled(); ++i) {
		const auto index = static_cast<size_t>((static_cast<size_t>(offset) + i) % PerfStats::k_history);
		interval.push_back(stats.intervalHistory()[index]);
		gpu.push_back(stats.gpuHistory()[index]);
	}
	j["interval_history"] = std::move(interval);
	j["gpu_history"] = std::move(gpu);

	json phases = json::array();
	for (const PerfStats::Phase& phase : stats.phases()) {
		phases.push_back({
		  {"label",          phase.label},
      {   "ms",             phase.ms},
      {"color", colorOf(phase.color)}
		});
	}
	j["phases"] = std::move(phases);

	j["verdicts"] = json::array(
	    {verdictJson(stats.renderVerdict(has_gpu)), verdictJson(stats.gameVerdict()), verdictJson(PerfStats::shadowVerdict())}
	);

	j["graphics_avg"] = stats.graphicsAverage();
	j["graphics_baseline"] = stats.graphicsBaseline();
	j["passes"] = passesJson(stats);
	j["memory"] = memoryJson();
	j["scene"] = sceneJson();
	j["shadows"] = shadowsJson();
	j["quality"] = qualityJson();
	return j.dump();
}

void requestCustomPreset() {
	if (const ParamBase* preset = toast::params::Registry::get().find("renderer.quality.preset"); preset != nullptr) {
		VulkanRenderer::instance->requestSettingValue(
		    "renderer.quality.preset", Value {Scalar {static_cast<int64_t>(preset->options().size()) - 1}}
		);
	}
}

// the same as an edit in the performance window
void applyEdit(const SettingEdit& edit) {
	auto& registry = toast::params::Registry::get();
	ParamBase* param = registry.find(edit.path);
	if (param == nullptr) {
		return;
	}
	std::optional<Value> changed;
	switch (param->type()) {
		case Type::boolean: changed = Value {Scalar {edit.value != 0.0}}; break;
		case Type::integer: changed = Value {Scalar {static_cast<int64_t>(std::llround(edit.value))}}; break;
		case Type::floating: changed = Value {Scalar {edit.value}}; break;
		default: return;
	}
	if (edit.preset_driven && presetDrivenValue(edit.path).has_value()) {
		requestCustomPreset();
	}
	if (param->requiresRestart()) {
		registry.request(edit.path, *changed, toast::params::Layer::saved);
	} else {
		VulkanRenderer::instance->requestSettingValue(edit.path, *changed);
	}
	if (edit.commit && param->requiresRestart() && param->group() != nullptr) {
		registry.requestSaveGroup(std::string {param->group()->name()});
	}
}

}
#endif

void tick(float delta_seconds) {
#if defined(TOAST_DEV_TOOLS)
	if (!g_active.load(std::memory_order_relaxed)) {
		return;
	}
	if (!g_stats) {
		g_stats = std::make_unique<PerfStats>();
	}

	Pending pending;
	{
		std::scoped_lock lock(g_mutex);
		pending = std::exchange(g_pending, {});
	}
	if (pending.baseline.has_value()) {
		*pending.baseline ? g_stats->setBaseline() : g_stats->clearBaseline();
	}
	for (const SettingEdit& edit : pending.edits) {
		applyEdit(edit);
	}

	g_stats->update(std::max(delta_seconds, 0.0001f) * 1000.0f);

	constexpr auto k_publish_every = std::chrono::milliseconds(100);
	const auto now = std::chrono::steady_clock::now();
	const bool acted = pending.baseline.has_value() || !pending.edits.empty();
	if (!acted && now - g_last_publish < k_publish_every) {
		return;
	}
	g_last_publish = now;
	std::string text;
	try {
		text = snapshotJson(*g_stats);
	} catch (...) { text = R"({"available":false})"; }
	std::scoped_lock lock(g_mutex);
	g_snapshot = std::move(text);
#else
	(void)delta_seconds;
#endif
}

}

extern "C" {

void toast_renderer_perf_active(int on) noexcept {
#if defined(TOAST_DEV_TOOLS)
	renderer::perf_export::g_active.store(on != 0);
#else
	(void)on;
#endif
}

auto toast_renderer_perf_snapshot() noexcept -> const char* {
#if defined(TOAST_DEV_TOOLS)
	thread_local std::string text;
	std::scoped_lock lock(renderer::perf_export::g_mutex);
	text = renderer::perf_export::g_snapshot;
	return text.c_str();
#else
	return R"({"available":false,"disabled":true})";
#endif
}

void toast_renderer_perf_baseline(int set) noexcept {
#if defined(TOAST_DEV_TOOLS)
	std::scoped_lock lock(renderer::perf_export::g_mutex);
	renderer::perf_export::g_pending.baseline = set != 0;
#else
	(void)set;
#endif
}

void toast_renderer_perf_set_setting(const char* path, double value, int preset_driven, int commit) noexcept {
#if defined(TOAST_DEV_TOOLS)
	if (path == nullptr) {
		return;
	}
	try {
		std::scoped_lock lock(renderer::perf_export::g_mutex);
		renderer::perf_export::g_pending.edits.push_back({path, value, preset_driven != 0, commit != 0});
	} catch (...) {
		// out of memory, the edit is dropped
	}
#else
	(void)path;
	(void)value;
	(void)preset_driven;
	(void)commit;
#endif
}
}
