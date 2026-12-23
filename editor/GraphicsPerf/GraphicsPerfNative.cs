/**
 * @file GraphicsPerfNative.cs
 * @author Xein
 * @date 14 Dec 2026
 */

using System.Runtime.InteropServices;
using System.Threading.Tasks;
using editor.Extensions;
using editor.Tools;

namespace editor.GraphicsPerf;

[UnmanagedFunctionPointer(CallingConvention.Cdecl)]
internal delegate void GraphicsSettingFn([MarshalAs(UnmanagedType.LPUTF8Str)] string path, double value, int presetDriven, int commit);

internal static class GraphicsPerfNative {
	private static readonly ToolNative s_native = new(() => Host, "graphics tool");

	public static IEditorHost? Host { get; set; }

	public static Task<GraphicsSnapshot?> ReadAsync() => s_native.JsonAsync<GraphicsSnapshot>("toast_renderer_perf_snapshot");

	public static void SetActive(bool on) => s_native.Flag("toast_renderer_perf_active", on);

	public static void SetBaseline(bool set) => s_native.Flag("toast_renderer_perf_baseline", set);

	public static void SetSetting(string path, double value, bool presetDriven, bool commit) =>
		s_native.Call<GraphicsSettingFn>("toast_renderer_perf_set_setting", fn => fn(path, value, presetDriven ? 1 : 0, commit ? 1 : 0));
}
