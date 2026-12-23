/**
 * @file GraphicsPerfTool.cs
 * @author Xein
 * @date 14 Dec 2026
 */

using Avalonia.Controls;
using editor.Extensions;

namespace editor.GraphicsPerf;

public sealed class GraphicsPerfTool : ToastTool {
	public override string Id => "renderer.perf";
	public override string Title => "Graphics profiler";
	public override string Icon => "Gauge";
	public override ToolPlacement Placement => ToolPlacement.Side;

	public override Control CreateView() => new GraphicsPerfView();
}
