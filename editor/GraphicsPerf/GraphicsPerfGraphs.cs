/**
 * @file GraphicsPerfGraphs.cs
 * @author Xein
 * @date 15 Dec 2026
 */

using System;
using System.Collections.Generic;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Media;
using editor.Tools;

namespace editor.GraphicsPerf;

// frame times as bars colored by the budget, the gpu time as a line over them
public sealed class FrameGraph : Control {
	public const int HistoryLength = 240;

	public static readonly StyledProperty<double[]?> IntervalsProperty = AvaloniaProperty.Register<FrameGraph, double[]?>(nameof(Intervals));
	public static readonly StyledProperty<double[]?> GpuTimesProperty = AvaloniaProperty.Register<FrameGraph, double[]?>(nameof(GpuTimes));
	public static readonly StyledProperty<double> BudgetProperty = AvaloniaProperty.Register<FrameGraph, double>(nameof(Budget));
	public static readonly StyledProperty<double> GpuMsProperty = AvaloniaProperty.Register<FrameGraph, double>(nameof(GpuMs));
	public static readonly StyledProperty<double> P99Property = AvaloniaProperty.Register<FrameGraph, double>(nameof(P99));
	public static readonly StyledProperty<IBrush?> FillProperty = AvaloniaProperty.Register<FrameGraph, IBrush?>(nameof(Fill));
	public static readonly StyledProperty<IBrush?> GoodBrushProperty = AvaloniaProperty.Register<FrameGraph, IBrush?>(nameof(GoodBrush));
	public static readonly StyledProperty<IBrush?> WarnBrushProperty = AvaloniaProperty.Register<FrameGraph, IBrush?>(nameof(WarnBrush));
	public static readonly StyledProperty<IBrush?> BadBrushProperty = AvaloniaProperty.Register<FrameGraph, IBrush?>(nameof(BadBrush));
	public static readonly StyledProperty<IBrush?> GpuBrushProperty = AvaloniaProperty.Register<FrameGraph, IBrush?>(nameof(GpuBrush));
	public static readonly StyledProperty<IBrush?> HoverBrushProperty = AvaloniaProperty.Register<FrameGraph, IBrush?>(nameof(HoverBrush));
	public static readonly StyledProperty<IBrush?> BudgetBrushProperty = AvaloniaProperty.Register<FrameGraph, IBrush?>(nameof(BudgetBrush));
	public static readonly StyledProperty<IBrush?> LabelBrushProperty = AvaloniaProperty.Register<FrameGraph, IBrush?>(nameof(LabelBrush));

	private double m_scale;
	private int m_hovered = -1;

	static FrameGraph() {
		AffectsRender<FrameGraph>(IntervalsProperty, GpuTimesProperty, BudgetProperty, GpuMsProperty, P99Property, FillProperty, GoodBrushProperty, WarnBrushProperty,
			BadBrushProperty, GpuBrushProperty, HoverBrushProperty, BudgetBrushProperty, LabelBrushProperty);
	}

	public FrameGraph() {
		ToolTip.SetShowDelay(this, 0);
		ToolTip.SetPlacement(this, PlacementMode.Pointer);
	}

	public double[]? Intervals { get => GetValue(IntervalsProperty); set => SetValue(IntervalsProperty, value); }
	public double[]? GpuTimes { get => GetValue(GpuTimesProperty); set => SetValue(GpuTimesProperty, value); }
	public double Budget { get => GetValue(BudgetProperty); set => SetValue(BudgetProperty, value); }
	public double GpuMs { get => GetValue(GpuMsProperty); set => SetValue(GpuMsProperty, value); }
	public double P99 { get => GetValue(P99Property); set => SetValue(P99Property, value); }
	public IBrush? Fill { get => GetValue(FillProperty); set => SetValue(FillProperty, value); }
	public IBrush? GoodBrush { get => GetValue(GoodBrushProperty); set => SetValue(GoodBrushProperty, value); }
	public IBrush? WarnBrush { get => GetValue(WarnBrushProperty); set => SetValue(WarnBrushProperty, value); }
	public IBrush? BadBrush { get => GetValue(BadBrushProperty); set => SetValue(BadBrushProperty, value); }
	public IBrush? GpuBrush { get => GetValue(GpuBrushProperty); set => SetValue(GpuBrushProperty, value); }
	public IBrush? HoverBrush { get => GetValue(HoverBrushProperty); set => SetValue(HoverBrushProperty, value); }
	public IBrush? BudgetBrush { get => GetValue(BudgetBrushProperty); set => SetValue(BudgetBrushProperty, value); }
	public IBrush? LabelBrush { get => GetValue(LabelBrushProperty); set => SetValue(LabelBrushProperty, value); }

	private double[] Interval => Intervals ?? [];

	protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change) {
		base.OnPropertyChanged(change);
		if (change.Property != IntervalsProperty) return;
		// snaps to a round step over the slow frames so the scale holds still while they wobble
		m_scale = Format.NiceScale(new[] { P99, Budget * 1.3, GpuMs * 1.3, 1.0 }.Max());
		UpdateTip();
	}

	private double BarWidth => Bounds.Width / HistoryLength;

	private double FirstX => Bounds.Width - (BarWidth * Interval.Length);

	private int IndexAt(double x) {
		if (Interval.Length == 0 || x < FirstX) return -1;
		return Math.Min((int)((x - FirstX) / BarWidth), Interval.Length - 1);
	}

	protected override void OnPointerMoved(PointerEventArgs e) {
		base.OnPointerMoved(e);
		m_hovered = IndexAt(e.GetPosition(this).X);
		UpdateTip();
		InvalidateVisual();
	}

	protected override void OnPointerExited(PointerEventArgs e) {
		base.OnPointerExited(e);
		m_hovered = -1;
		UpdateTip();
		InvalidateVisual();
	}

	private void UpdateTip() {
		if (m_hovered < 0 || m_hovered >= Interval.Length) {
			ToolTip.SetTip(this, null);
			return;
		}

		var gpu = GpuTimes is { } times && m_hovered < times.Length ? times[m_hovered] : 0;
		ToolTip.SetTip(this, $"Frame {Format.F(Interval[m_hovered], "0.00")} ms\nGPU   {Format.F(gpu, "0.00")} ms");
	}

	public override void Render(DrawingContext context) {
		var width = Bounds.Width;
		var height = Bounds.Height;
		using var clip = context.PushClip(new RoundedRect(new Rect(0, 0, width, height), 3));
		context.DrawRectangle(Fill, null, new Rect(0, 0, width, height));
		if (m_scale <= 0) return;

		double Y(double ms) => height - (Math.Clamp(ms / m_scale, 0.0, 1.0) * height);
		var interval = Interval;
		var gpuTimes = GpuTimes ?? [];
		var bar = BarWidth;
		var first = FirstX;
		var points = new List<Point>(interval.Length);
		// bars snap to whole pixels and share their edges, so no seams show between them
		using (context.PushRenderOptions(new RenderOptions { EdgeMode = EdgeMode.Aliased })) {
			for (var i = 0; i < interval.Length; i++) {
				var x0 = Math.Floor(first + (bar * i));
				var x1 = Math.Max(Math.Floor(first + (bar * (i + 1))), x0 + 1.0);
				var ms = interval[i];
				var top = Math.Round(Y(ms));
				var brush = Levels.Of(ms, Budget * 1.05, Budget * 1.5) switch { Level.Bad => BadBrush, Level.Warn => WarnBrush, _ => GoodBrush };
				context.DrawRectangle(brush, null, new Rect(x0, top, x1 - x0, height - top));
				if (i == m_hovered) context.DrawRectangle(HoverBrush, null, new Rect(x0, 0, x1 - x0, height));
			}
		}

		for (var i = 0; i < interval.Length && i < gpuTimes.Length; i++) points.Add(new Point(first + (bar * (i + 0.5)), Y(gpuTimes[i])));

		if (points.Count > 1 && GpuMs > 0 && GpuBrush is { } gpu) {
			var pen = new Pen(gpu, 2.0);
			for (var i = 1; i < points.Count; i++) context.DrawLine(pen, points[i - 1], points[i]);
		}

		var budgetY = Y(Budget);
		if (Budget > 0 && Budget <= m_scale && BudgetBrush is { } budgetBrush) context.DrawLine(new Pen(budgetBrush), new Point(0, budgetY), new Point(width, budgetY));

		Format.Label(context, $"{Format.F(m_scale, "0.##")} ms", 1, Fill, LabelBrush);
		Format.Label(context, "0", height - 1, Fill, LabelBrush, below: true);
	}
}
