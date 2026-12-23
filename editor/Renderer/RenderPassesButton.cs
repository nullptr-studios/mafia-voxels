/**
 * @file RenderPassesButton.cs
 * @author Xein
 * @date 15 Dec 2026
 */

using Avalonia;
using Avalonia.Controls;
using Avalonia.Media;
using editor.Engine;
using Lucide.Avalonia;
using Proto.Events;

namespace editor.Renderer;

// workspace toolbar flyout that turns render passes on and off
internal sealed class RenderPassesButton : Button {
	private readonly StackPanel m_list = new() { Spacing = 4 };
	private readonly TextBlock m_empty = new() { Text = "No passes reported", FontStyle = FontStyle.Italic };
	private Listener? m_listener;
	private bool m_syncing;

	protected override System.Type StyleKeyOverride => typeof(Button);

	public RenderPassesButton() {
		Classes.Add("compact-control");
		CornerRadius = new Avalonia.CornerRadius(6);
		if (Application.Current?.TryFindResource("Bg3", out var bg) == true && bg is IBrush brush) Background = brush;
		if (Application.Current?.TryFindResource("TextMuted", out var muted) == true && muted is IBrush mutedBrush) m_empty.Foreground = mutedBrush;
		Content = new LucideIcon { Kind = LucideIconKind.Eye, Size = 16, StrokeWidth = 2.5 };
		ToolTip.SetTip(this, "Toggle render passes visibility");

		var title = new TextBlock { Text = "Render Passes", FontWeight = FontWeight.Bold, Margin = new Avalonia.Thickness(0, 0, 0, 4) };
		var flyout = new Flyout { Placement = PlacementMode.Bottom, Content = new StackPanel { MinWidth = 180, Spacing = 4, Children = { title, m_list, m_empty } } };
		flyout.Opening += (_, _) => Events.Send(new RequestRenderPasses());
		Flyout = flyout;

		AttachedToVisualTree += (_, _) => {
			m_listener = new Listener();
			m_listener.SubscribeOnUiThread<RenderPassList>(Sync);
		};
		DetachedFromVisualTree += (_, _) => {
			m_listener?.Dispose();
			m_listener = null;
		};
	}

	private void Sync(RenderPassList list) {
		m_syncing = true;
		m_list.Children.Clear();
		foreach (var pass in list.Passes) {
			var name = pass.Name;
			var box = new CheckBox { Content = name, IsChecked = pass.Enabled };
			box.IsCheckedChanged += (_, _) => {
				if (!m_syncing) Events.Send(new SetRenderPassEnabled { Name = name, Enabled = box.IsChecked == true });
			};
			m_list.Children.Add(box);
		}
		m_empty.IsVisible = list.Passes.Count == 0;
		m_syncing = false;
	}
}
