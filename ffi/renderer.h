/**
 * @file renderer.h
 * @author Xein
 * @date 07 Dec 2026
 */

#pragma once

#include <stdint.h>

#ifdef _WIN32
#define TOAST_RENDERER_C_API __declspec(dllexport)
#else
#define TOAST_RENDERER_C_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
#define TOAST_RENDERER_NOEXCEPT noexcept
extern "C" {
#else
#define TOAST_RENDERER_NOEXCEPT
#endif

TOAST_RENDERER_C_API void toast_renderer_bake_reflection_probes(void) TOAST_RENDERER_NOEXCEPT;

TOAST_RENDERER_C_API void toast_renderer_bake_irradiance_volumes(void) TOAST_RENDERER_NOEXCEPT;

TOAST_RENDERER_C_API uint32_t toast_renderer_stale_reflection_probes(void) TOAST_RENDERER_NOEXCEPT;

TOAST_RENDERER_C_API uint32_t toast_renderer_stale_irradiance_volumes(void) TOAST_RENDERER_NOEXCEPT;

TOAST_RENDERER_C_API uint32_t toast_renderer_irradiance_probe_count(void) TOAST_RENDERER_NOEXCEPT;

TOAST_RENDERER_C_API int32_t toast_renderer_supports_ray_tracing(void) TOAST_RENDERER_NOEXCEPT;

TOAST_RENDERER_C_API void toast_renderer_set_show_debug_windows(int visible) TOAST_RENDERER_NOEXCEPT;

TOAST_RENDERER_C_API void toast_renderer_perf_active(int on) TOAST_RENDERER_NOEXCEPT;

TOAST_RENDERER_C_API const char* toast_renderer_perf_snapshot(void) TOAST_RENDERER_NOEXCEPT;

TOAST_RENDERER_C_API void toast_renderer_perf_baseline(int set) TOAST_RENDERER_NOEXCEPT;

TOAST_RENDERER_C_API void toast_renderer_perf_set_setting(const char* path, double value, int preset_driven, int commit) TOAST_RENDERER_NOEXCEPT;

#ifdef __cplusplus
}
#endif
