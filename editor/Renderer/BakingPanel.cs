/**
 * @file BakingPanel.cs
 * @author Xein
 * @date 15 Dec 2026
 */

using System;
using Avalonia.Controls;
using Avalonia.Threading;

namespace editor.Renderer;

// the baking card on the renderer settings page
internal sealed class BakingPanel : Border {
	private readonly DispatcherTimer m_timer = new() { Interval = TimeSpan.FromSeconds(1.0) };
	private readonly TextBlock m_staleProbes = Hint("Some reflection probes are stale");
	private readonly TextBlock m_staleVolumes = Hint("Some irradiance volumes are stale");
	private readonly TextBlock m_noRayQuery = Hint("This device has no ray query, so traced shadows do nothing");
	private readonly TextBlock m_status = Hint(string.Empty);

	public BakingPanel() {
		Classes.Add("card");
		Margin = new Avalonia.Thickness(0, 0, 0, 8);

		var probes = new Button { Content = "Reflection probes" };
		probes.Classes.AddRange(["btn", "compact-control"]);
		probes.Click += (_, _) => {
			RendererNative.BakeReflectionProbes();
			m_status.Text = "Baking reflection probes";
		};

		var volumes = new Button { Content = "Irradiance volumes" };
		volumes.Classes.AddRange(["btn", "compact-control"]);
		volumes.Click += (_, _) => {
			RendererNative.BakeIrradianceVolumes();
			var count = RendererNative.IrradianceProbeCount;
			m_status.Text = count > 0 ? $"Baking {count} irradiance probes" : "No irradiance volumes registered in this scene";
		};

		var title = new TextBlock { Text = "Baking" };
		title.Classes.AddRange(["group", "compact-text"]);

		Child = new StackPanel {
			Spacing = 4,
			Children = {
				title,
				new StackPanel { Orientation = Avalonia.Layout.Orientation.Horizontal, Spacing = 4, Children = { probes, volumes } },
				m_staleProbes,
				m_staleVolumes,
				m_noRayQuery,
				m_status
			}
		};

		m_timer.Tick += (_, _) => Refresh();
		AttachedToVisualTree += (_, _) => {
			m_noRayQuery.IsVisible = !RendererNative.SupportsRayTracing;
			Refresh();
			m_timer.Start();
		};
		DetachedFromVisualTree += (_, _) => m_timer.Stop();
	}

	private void Refresh() {
		m_staleProbes.IsVisible = RendererNative.StaleReflectionProbes > 0;
		m_staleVolumes.IsVisible = RendererNative.StaleIrradianceVolumes > 0;
		m_status.IsVisible = !string.IsNullOrEmpty(m_status.Text);
	}

	private static TextBlock Hint(string text) {
		var hint = new TextBlock { Text = text, IsVisible = false };
		hint.Classes.AddRange(["hint", "compact-text"]);
		return hint;
	}
}
