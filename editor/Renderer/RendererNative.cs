/**
 * @file RendererNative.cs
 * @author Xein
 * @date 15 Dec 2026
 */

using System;
using System.IO;
using System.Runtime.InteropServices;
using editor.Assets;
using editor.Engine;
using editor.Extensions;

namespace editor.Renderer;

[UnmanagedFunctionPointer(CallingConvention.Cdecl)]
internal delegate void RendererVoidFn();

[UnmanagedFunctionPointer(CallingConvention.Cdecl)]
internal delegate uint RendererCountFn();

[UnmanagedFunctionPointer(CallingConvention.Cdecl)]
internal delegate int RendererQueryFn();

[UnmanagedFunctionPointer(CallingConvention.Cdecl)]
internal delegate void RendererFlagFn(int on);

internal static class RendererNative {
	private const string DebugWindowsPath = "cache://tools/show_debug_windows";

	public static IEditorHost? Host { get; set; }

	public static event Action? DebugWindowsChanged;

	public static bool ShowDebugWindows { get; private set; } = LoadShowDebugWindows();

	private static T? Export<T>(string name) where T : Delegate => ToastEngine.IsEngineReady ? Host?.Export<T>(name) : null;

	public static void BakeReflectionProbes() => Export<RendererVoidFn>("toast_renderer_bake_reflection_probes")?.Invoke();
	public static void BakeIrradianceVolumes() => Export<RendererVoidFn>("toast_renderer_bake_irradiance_volumes")?.Invoke();
	public static uint StaleReflectionProbes => Export<RendererCountFn>("toast_renderer_stale_reflection_probes")?.Invoke() ?? 0;
	public static uint StaleIrradianceVolumes => Export<RendererCountFn>("toast_renderer_stale_irradiance_volumes")?.Invoke() ?? 0;
	public static uint IrradianceProbeCount => Export<RendererCountFn>("toast_renderer_irradiance_probe_count")?.Invoke() ?? 0;
	public static bool SupportsRayTracing => (Export<RendererQueryFn>("toast_renderer_supports_ray_tracing")?.Invoke() ?? 0) != 0;

	public static void ApplyDebugWindows() => Export<RendererFlagFn>("toast_renderer_set_show_debug_windows")?.Invoke(ShowDebugWindows ? 1 : 0);

	public static void SetShowDebugWindows(bool visible) {
		if (ShowDebugWindows == visible) return;
		ShowDebugWindows = visible;
		ApplyDebugWindows();
		try {
			var path = ProjectContext.Resolve(DebugWindowsPath);
			Directory.CreateDirectory(Path.GetDirectoryName(path)!);
			File.WriteAllText(path, visible ? "1" : "0");
		} catch {
		}
		DebugWindowsChanged?.Invoke();
	}

	private static bool LoadShowDebugWindows() {
		try {
			var path = ProjectContext.Resolve(DebugWindowsPath);
			return !File.Exists(path) || File.ReadAllText(path).Trim() != "0";
		} catch {
			return true;
		}
	}
}
