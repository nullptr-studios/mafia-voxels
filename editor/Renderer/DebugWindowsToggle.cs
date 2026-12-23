/**
 * @file DebugWindowsToggle.cs
 * @author Xein
 * @date 15 Dec 2026
 */

using Avalonia.Controls.Primitives;
using Lucide.Avalonia;

namespace editor.Renderer;

// workspace toolbar switch for the renderer debug windows
internal sealed class DebugWindowsToggle : ToggleButton {
	protected override System.Type StyleKeyOverride => typeof(ToggleButton);

	public DebugWindowsToggle() {
		Classes.AddRange(["tool", "blue", "compact-control"]);
		CornerRadius = new Avalonia.CornerRadius(6);
		Content = new LucideIcon { Kind = LucideIconKind.AppWindow, Size = 16, StrokeWidth = 2.5 };
		Avalonia.Controls.ToolTip.SetTip(this, "Show the renderer debug windows");
		IsChecked = RendererNative.ShowDebugWindows;
		IsCheckedChanged += (_, _) => RendererNative.SetShowDebugWindows(IsChecked == true);
		AttachedToVisualTree += (_, _) => RendererNative.DebugWindowsChanged += Sync;
		DetachedFromVisualTree += (_, _) => RendererNative.DebugWindowsChanged -= Sync;
	}

	private void Sync() => IsChecked = RendererNative.ShowDebugWindows;
}
