/**
 * @file GraphicsPerfViewModel.cs
 * @author Xein
 * @date 15 Dec 2026
 */

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using CommunityToolkit.Mvvm.Input;
using editor.Tools;
using static editor.Tools.Format;

namespace editor.GraphicsPerf;

// descending first, then ascending, then back to the frame's order
public sealed class PassSort : ISortState {
	private string m_column = "";
	private bool m_ascending;

	public string? Column => Sorted ? m_column : null;
	public bool Ascending => m_ascending;
	public bool Sorted => m_column.Length > 0;

	public event Action? Changed;

	public void Toggle(string column) {
		if (m_column != column) {
			m_column = column;
			m_ascending = false;
		} else if (!m_ascending) {
			m_ascending = true;
		} else {
			m_column = "";
		}

		Changed?.Invoke();
	}

	internal IEnumerable<int> Apply(IEnumerable<int> order, IReadOnlyList<PassRow> passes) {
		if (!Sorted) return order;
		double Key(int i) {
			var pass = passes[i];
			return m_column switch {
				"Peak" => pass.GpuPeak,
				"Cpu" => pass.CpuAvg,
				"Runs" => pass.Runs * pass.Presence,
				"Change" => pass.Baseline >= 0 ? pass.PerFrame - pass.Baseline : pass.PerFrame,
				_ => pass.PerFrame
			};
		}

		return m_ascending ? order.OrderBy(Key) : order.OrderByDescending(Key);
	}
}

public sealed record FramePhase(int Index, string Label, string Ms, Share Share);

public sealed record PassItem(string Name, int ColorIndex, bool Dim, string Tip, string PerFrame, Leveled Peak, string Cpu, Leveled Runs, Leveled Change) {
	public Level Shade => Dim ? Level.Muted : Level.None;
}

public sealed record PoolItem(bool Created, string Missing, Share Fill);

public sealed record HeapItem(string Title, string Total, Share Usage, string Allocations, string Blocks);

public sealed record ClipRow(string Level, string Boxes, string Cells, string Largest, string Queued);


public sealed partial class GraphicsPerfViewModel : ToolViewModel {
	public const int FrameTab = 0, GpuTab = 1, MemoryTab = 2, SceneTab = 3, ShadowsTab = 4, QualityTab = 5;

	private readonly Dictionary<string, double> m_sampleValues = [];
	private GraphicsSnapshot? m_snap;
	private int m_sampleFrame;
	private bool m_sampleBaseline;
	private ulong m_frameSerial = ulong.MaxValue;
	private ulong m_gpuSerial = ulong.MaxValue;
	private bool m_hideIdle = true;

	public GraphicsPerfViewModel() {
		Message = "Sampling...";
		PassSort.Changed += RebuildPasses;
	}

	public Leveled Fps { get; private set; } = new("");
	public List<Stat> FrameStats { get; private set; } = [];
	public List<Stat> CostStats { get; private set; } = [];
	public double[] IntervalHistory { get; private set; } = [];
	public double[] GpuHistory { get; private set; } = [];
	public double BudgetMs { get; private set; }
	public double GpuMs { get; private set; }
	public double P99Ms { get; private set; }
	public List<Segment> PhaseSegments { get; private set; } = [];
	public double FrameMs { get; private set; }
	public string FrameTime { get; private set; } = "";
	public List<Verdict> Verdicts { get; private set; } = [];

	public List<FramePhase> FramePhases { get; private set; } = [];
	public List<Row> GameThread { get; private set; } = [];

	public string GpuEmpty { get; private set; } = "";
	public bool HasPasses => GpuEmpty.Length == 0;
	public string GraphicsQueue { get; private set; } = "";
	public bool HasBaseline { get; private set; }
	public Leveled BaselineDelta { get; private set; } = new("");
	public string BaselineText { get; private set; } = "";
	public List<Segment> PassSegments { get; private set; } = [];
	public double GraphicsMs { get; private set; }
	public List<PassItem> Passes { get; private set; } = [];
	public PassSort PassSort { get; } = new();

	public bool HideIdle {
		get => m_hideIdle;
		set {
			if (SetProperty(ref m_hideIdle, value)) RebuildPasses();
		}
	}

	public string RamInUse { get; private set; } = "";
	public string RamPeak { get; private set; } = "";
	public string Committed { get; private set; } = "";
	public List<PoolItem> Pools { get; private set; } = [];
	public SettingsList Limits { get; } = new() { Tips = SettingTip };
	public bool HeapsEstimated { get; private set; }
	public List<HeapItem> Heaps { get; private set; } = [];
	public List<Row> Uploads { get; private set; } = [];
	public Share Staging { get; private set; } = new(0, "");
	public Share VideoCache { get; private set; } = new(0, "");
	public string VideoNote { get; private set; } = "";
	public List<Row> Compute { get; private set; } = [];
	public string Tickets { get; private set; } = "";

	public bool HasFrame { get; private set; }
	public List<Row> Scene { get; private set; } = [];
	public bool HasClipmap { get; private set; }
	public string ClipEdits { get; private set; } = "";
	public bool ClipFull { get; private set; }
	public bool HistoryLost { get; private set; }
	public List<ClipRow> ClipLevels { get; private set; } = [];

	public bool HasSlots { get; private set; }
	public List<Share> Slots { get; private set; } = [];
	public SettingsList ShadowSettings { get; } = new() { Tips = SettingTip };

	public SettingsList Preset { get; } = new() { Tips = SettingTip };
	public Leveled Tracing { get; private set; } = new("");
	public string TracingReason { get; private set; } = "";
	public SettingsList Hdr { get; } = new() { Tips = SettingTip };
	public List<string> QualityWarnings { get; private set; } = [];
	public bool HasQualityWarnings => QualityWarnings.Count > 0;
	public SettingsList RenderScale { get; } = new(applyOnRelease: true) { Tips = SettingTip };
	public SettingsList Driven { get; } = new() { Tips = SettingTip };
	public SettingsList Always { get; } = new() { Tips = SettingTip };

	// the renderer only collects while the panel is on screen
	protected override void OnActiveChanged(bool active) => GraphicsPerfNative.SetActive(active);

	protected override void OnSampleChanged() {
		m_frameSerial = ulong.MaxValue;
		m_gpuSerial = ulong.MaxValue;
	}

	protected override void OnTabChanged() => Rebuild();

	private GraphicsSnapshot MakeSample() => GraphicsPerfSample.Make(m_sampleFrame++, m_sampleBaseline, m_sampleValues);

	protected override async Task Refresh() {
		if (UseSample) {
			Apply(MakeSample());
			return;
		}

		var snap = await GraphicsPerfNative.ReadAsync();
		if (!UseSample) Apply(snap);
	}

	// the section and the restart label already say what the shared descriptions spell out
	private static string SettingTip(string description) => Regex.Replace(description, @"\.?\s*Custom preset only\.?$", "");

	private void SendSetting(SettingViewModel setting, double value, bool commit) {
		if (UseSample) m_sampleValues[setting.Path] = value;
		else GraphicsPerfNative.SetSetting(setting.Path, value, setting.PresetDriven || setting.ApplyOnRelease, commit);
	}

	[RelayCommand]
	private void SetBaseline() => Baseline(true);

	[RelayCommand]
	private void ClearBaseline() => Baseline(false);

	private void Baseline(bool set) {
		if (UseSample) m_sampleBaseline = set;
		else GraphicsPerfNative.SetBaseline(set);
	}

	private void Apply(GraphicsSnapshot? snap) {
		m_snap = snap;
		Rebuild();
	}

	private void Rebuild() {
		var snap = m_snap;
		if (snap is null || !snap.Available || snap.Sampling) {
			HasData = false;
			Message = snap is { Disabled: true } ? "The renderer was built without development tools" : snap is { Sampling: true } ? "Sampling..." : "Waiting for the renderer";
			NotifyAll();
			return;
		}

		HasData = true;
		BuildSummary(snap);
		// frame and gpu numbers are averages over half a second, rebuilt when a new average lands
		switch (SelectedTab) {
			case FrameTab when snap.Serial != m_frameSerial:
				m_frameSerial = snap.Serial;
				BuildFrame(snap);
				break;
			case GpuTab when snap.Serial != m_gpuSerial:
				m_gpuSerial = snap.Serial;
				BuildGpu(snap);
				break;
			case MemoryTab: BuildMemory(snap); break;
			case SceneTab: BuildScene(snap); break;
			case ShadowsTab: BuildShadows(snap); break;
			case QualityTab: BuildQuality(snap); break;
		}

		NotifyAll();
	}

	private void BuildSummary(GraphicsSnapshot snap) {
		var s = snap.Sample;
		Fps = new Leveled($"{F(s.RenderFps, "0.0")} fps", Levels.Of(snap.IntervalMs, snap.BudgetMs * 1.05, snap.BudgetMs * 1.5));
		FrameStats = [
			new Stat(null, $"{F(snap.IntervalMs, "0.00")} ms"),
			new Stat("p99", $"{F(s.P99IntervalMs, "0.0")} ms"),
			new Stat("max", $"{F(s.MaxIntervalMs, "0.0")} ms"),
		];
		CostStats = [
			new Stat("GPU", snap.HasGpu ? $"{F(snap.GpuMs, "0.00")} ms" : "n/a", null, snap.HasGpu ? Level.Accent : Level.None),
			new Stat("CPU", $"{F(s.UploadMs + s.RecordMs + s.SubmitMs, "0.00")} ms"),
			new Stat("budget", $"{F(snap.BudgetMs, "0.0")} ms"),
			snap.Cap > 0 ? new Stat("cap", $"{F(snap.Cap, "0")} fps", snap.Focused ? null : "unfocused") : new Stat(null, "uncapped"),
		];

		IntervalHistory = snap.IntervalHistory;
		GpuHistory = snap.GpuHistory;
		BudgetMs = snap.BudgetMs;
		GpuMs = snap.GpuMs;
		P99Ms = s.P99IntervalMs;
		PhaseSegments = snap.Phases.Select((p, i) => new Segment(p.Label, p.Ms, i)).ToList();
		FrameMs = snap.IntervalMs;
		FrameTime = $"{F(snap.IntervalMs, "0.00")} ms";

		string[] headings = ["Render", "Game", "Shadow"];
		Verdicts = snap.Verdicts.Take(headings.Length)
			.Select((v, i) => new Verdict(headings[i], v.Label, Levels.Of(v.Bad, v.Warn), v.Detail))
			.ToList();
	}

	private void BuildFrame(GraphicsSnapshot snap) {
		var s = snap.Sample;
		FramePhases = snap.Phases.Select((phase, i) => {
			var fraction = snap.IntervalMs > 0 ? Math.Clamp(phase.Ms / snap.IntervalMs, 0.0, 1.0) : 0.0;
			return new FramePhase(i, phase.Label, $"{F(phase.Ms, "0.00")} ms", new Share(fraction, $"{F(fraction * 100.0, "0")}%"));
		}).ToList();
		GameThread = [
			new Row("Ticks", $"{F(s.TickRate, "0")} /s"),
			new Row("Frames built", $"{F(s.GameFps, "0.0")} /s  {F(s.BuildMs, "0.00")} ms each"),
			new Row("Slot wait", $"{F(s.SlotWaitMs, "0.00")} ms  {F(s.WaitRatio * 100.0, "0")}% of the time"),
			new Row("Repeated draws", $"{F(s.RepeatedRatio * 100.0, "0")}%"),
			new Row("Skipped builds", $"{F(s.SkippedPerSecond, "0.0")} /s")
		];
	}

	private void BuildGpu(GraphicsSnapshot snap) {
		GpuEmpty = !snap.GpuSupported ? "This device has no timestamp queries" : snap.Passes.Count == 0 ? "No GPU timings yet" : "";
		if (GpuEmpty.Length > 0) {
			Passes = [];
			return;
		}

		HasBaseline = snap.GraphicsBaseline >= 0;
		GraphicsQueue = $"Graphics queue {F(snap.GraphicsAvg, "0.00")} ms/frame";
		if (HasBaseline) {
			var delta = snap.GraphicsAvg - snap.GraphicsBaseline;
			BaselineDelta = new Leveled($"{(delta >= 0 ? "+" : "")}{F(delta, "0.00")} ms", delta <= 0 ? Level.Good : Level.Bad);
			BaselineText = $"vs baseline {F(snap.GraphicsBaseline, "0.00")}";
		}

		var segments = new List<Segment>();
		var scoped = 0.0;
		foreach (var pass in snap.Passes.Where(p => p.Depth == 0)) {
			segments.Add(new Segment(pass.Name, pass.PerFrame, segments.Count));
			scoped += pass.PerFrame;
		}

		segments.Add(new Segment("Unscoped", Math.Max(0.0, snap.GraphicsAvg - scoped), -1));
		PassSegments = segments;
		GraphicsMs = snap.GraphicsAvg;
		RebuildPasses();
	}

	private static bool Idle(PassRow pass) => pass.PerFrame < 0.005 && pass.CpuAvg * pass.Presence < 0.005;

	private void RebuildPasses() {
		if (m_snap is not { } snap || snap.Passes.Count == 0) return;
		var hasBaseline = snap.GraphicsBaseline >= 0;

		// a pass takes the color of the top level scope it runs in
		var colors = new int[snap.Passes.Count];
		var scope = -1;
		var scopes = 0;
		var scoped = 0.0;
		for (var i = 0; i < snap.Passes.Count; i++) {
			if (snap.Passes[i].Depth == 0) {
				scope = scopes++;
				scoped += snap.Passes[i].PerFrame;
			}

			colors[i] = scope;
		}

		var order = Enumerable.Range(0, snap.Passes.Count).Where(i => !m_hideIdle || !Idle(snap.Passes[i]));
		var items = new List<PassItem>();
		foreach (var i in PassSort.Apply(order, snap.Passes)) {
			var pass = snap.Passes[i];
			var indent = PassSort.Sorted ? "" : new string(' ', pass.Depth * 6);
			var tip = $"{pass.Name}\n" +
			          $"GPU:   {F(pass.GpuAvg, "0.000")} ms\n" +
			          $"Peak:  {F(pass.GpuPeak, "0.000")} ms\n" +
			          $"CPU:   {F(pass.CpuAvg, "0.000")} ms\n" +
			          $"Runs:  {F(pass.Runs, "0.0")} times in {F(pass.Presence * 100.0, "0")}% of frames";
			var spiky = pass.GpuPeak > 0.25 && pass.GpuPeak > pass.GpuAvg * 2.0;
			var runs = pass.Presence <= 0 ? new Leveled("not run", Level.Muted)
				: pass.Presence < 0.995 ? new Leveled($"{F(pass.Runs, "0")} @ {F(pass.Presence * 100.0, "0")}%")
				: new Leveled(F(pass.Runs, "0"));
			var change = new Leveled("");
			if (hasBaseline) {
				var delta = pass.PerFrame - pass.Baseline;
				change = pass.Baseline < 0 ? new Leveled("new", Level.Warn)
					: Math.Abs(delta) < 0.02 ? new Leveled("=", Level.Muted)
					: new Leveled($"{(delta >= 0 ? "+" : "")}{F(delta, "0.00")}", delta < 0 ? Level.Good : Level.Bad);
			}

			items.Add(new PassItem(indent + pass.Name, colors[i], Idle(pass) || pass.Presence <= 0, tip, F(pass.PerFrame, "0.00"),
				new Leveled(F(pass.GpuPeak, "0.00"), spiky ? Level.Warn : Level.Muted), F(pass.CpuAvg * pass.Presence, "0.00"), runs, change));
		}

		var unscoped = Math.Max(0.0, snap.GraphicsAvg - scoped);
		if (!PassSort.Sorted && unscoped >= 0.01) {
			items.Add(new PassItem("Unscoped", -1, true, "GPU time outside every scope", F(unscoped, "0.00"), new Leveled(""), "", new Leveled(""), new Leveled("")));
		}

		Passes = items;
		OnPropertyChanged(nameof(Passes));
	}

	private void BuildMemory(GraphicsSnapshot snap) {
		var m = snap.Memory;
		RamInUse = $"{F(MiB(m.WorkingSet), "0")} MiB";
		RamPeak = $"peak {F(MiB(m.PeakWorkingSet), "0")} MiB";
		Committed = m.Committed > 0 ? $"{F(MiB(m.Committed), "0")} MiB" : "";
		Pools = m.Pools.Select(pool => {
			if (!pool.Created) return new PoolItem(false, $"{pool.Name} pool not created yet", new Share(0, ""));
			var fill = pool.Capacity > 0 ? (double)pool.Allocated / pool.Capacity : 0.0;
			var mib = $"{F(MiB(pool.Allocated * m.BytesPerBrick), "0")} / {F(MiB(pool.Capacity * m.BytesPerBrick), "0")} MiB";
			var tip = $"{pool.Name} pool\n{mib}\n{pool.Allocated} / {pool.Capacity} bricks\n" +
			          $"{F(MiB((double)pool.SlotsInUse * m.BytesPerBrick), "0")} MiB touched ({pool.SlotsInUse} slots)";
			return new PoolItem(true, "", new Share(fill, $"{pool.Name} {mib}", Levels.Of(fill, 0.75, 0.9, Level.Info), tip));
		}).ToList();
		Limits.Set(m.Limits, SendSetting);

		HeapsEstimated = !m.BudgetSupported;
		Heaps = m.Heaps.Select(heap => {
			var fraction = heap.Budget > 0 ? Math.Clamp((double)heap.Usage / heap.Budget, 0.0, 1.0) : 0.0;
			var packing = heap.BlockBytes > 0 ? (double)heap.AllocationBytes / heap.BlockBytes * 100.0 : 0.0;
			return new HeapItem($"Heap {heap.Index} {(heap.DeviceLocal ? "device local" : "host")}", $"{F(MiB(heap.Size), "0")} MiB total",
				new Share(fraction, $"{F(MiB(heap.Usage), "0")} / {F(MiB(heap.Budget), "0")} MiB", Levels.Of(fraction, 0.75, 0.9, Level.Info)),
				$"engine {F(MiB(heap.AllocationBytes), "0.0")} MiB in {heap.AllocationCount} allocations",
				$"{heap.BlockCount} blocks of {F(MiB(heap.BlockBytes), "0.0")} MiB ({F(packing, "0")}% packed)");
		}).ToList();

		var u = m.Uploads;
		Uploads = [
			new Row("Transfer slots", $"{u.SlotsInFlight} / {u.SlotCount} in flight"),
			new Row("Batches pending", $"{u.BatchesInFlight}"),
			new Row("Jobs waiting", $"{u.WaitingJobs}")
		];
		Staging = new Share(u.HostBudget > 0 ? (double)u.HostBytes / u.HostBudget : 0.0, $"staging {F(MiB(u.HostBytes), "0.0")} / {F(MiB(u.HostBudget), "0")} MiB");
		var v = m.Video;
		VideoCache = new Share(v.BudgetBytes > 0 ? (double)v.DecodedBytes / v.BudgetBytes : 0.0,
			$"video cache {F(MiB(v.DecodedBytes), "0.0")} / {F(MiB(v.BudgetBytes), "0")} MiB ({F(MiB(v.ReservedBytes), "0.0")} reserved)");
		VideoNote = v.StreamingVideos > 0 ? $"{v.StreamingVideos} video(s) over budget, streaming through {F(MiB(v.StreamingBytes), "0.0")} MiB of buffers" : "";

		var c = m.Compute;
		Compute = [
			new Row("Queue family", $"{c.Family}"),
			new Row("Jobs in flight", $"{(c.Submitted > c.Completed ? c.Submitted - c.Completed : 0)}")
		];
		Tickets = $"Tickets: {c.Submitted} submitted, {c.Completed} completed";
	}

	private void BuildScene(GraphicsSnapshot snap) {
		var s = snap.Scene;
		HasFrame = s.Frame;
		if (!s.Frame) return;
		Scene = [
			new Row("Mesh instances", $"{s.MeshesVisible} visible of {s.Meshes}"),
			new Row("Material ranges", $"{s.MaterialRanges}"),
			new Row("Voxel volumes", $"{s.VoxelsVisible} visible of {s.Voxels}"),
			new Row("Lights", $"{s.Lights} of {s.LightsSubmitted} submitted")
		];
		HasClipmap = s.Clipmap is not null;
		if (s.Clipmap is not { } clip) return;
		ClipEdits = $"{clip.Edits} edits in {clip.EditBoxes} of {clip.MaxBoxes} boxes, {clip.BodyBoxes} body boxes";
		ClipFull = clip.EditBoxes >= clip.MaxBoxes;
		HistoryLost = clip.HistoryLost;
		ClipLevels = clip.Levels.Select((level, i) =>
			new ClipRow($"l{i}{(level.Whole ? " whole" : "")}", $"{level.Boxes}", $"{level.Cells}", $"{level.Largest}", $"{level.Queued}")).ToList();
	}

	private void BuildShadows(GraphicsSnapshot snap) {
		HasSlots = snap.Shadows.Slots is not null;
		if (snap.Shadows.Slots is { } slots) {
			// lights that wanted a slot count too, so an overshoot reads past the budget
			Share Slot(string label, uint used, uint budget, uint denied) {
				var wanted = used + denied;
				var level = denied == 0 ? Level.Info : wanted > budget * 2 ? Level.Bad : Level.Warn;
				return new Share(budget > 0 ? Math.Clamp((double)wanted / budget, 0.0, 1.0) : 1.0, $"{label} {wanted} of {budget}", level);
			}

			Slots = [Slot("Spot", slots.SpotUsed, slots.SpotBudget, slots.SpotDenied), Slot("Point", slots.PointUsed, slots.PointBudget, slots.PointDenied)];
		}

		ShadowSettings.Set(snap.Shadows.Settings, SendSetting);
	}

	private void BuildQuality(GraphicsSnapshot snap) {
		var q = snap.Quality;
		Preset.Set(q.Preset, SendSetting);
		Tracing = new Leveled($"Ray tracing {(q.Tracing ? "in use" : "not in use")}", q.Tracing ? Level.Good : Level.Warn);
		TracingReason = q.TracingReason;
		// a display without hdr cannot take it, its settings read off and stay locked
		var display = q.HdrDisplay ?? true;
		Hdr.Set(q.Hdr, SendSetting, display);
		if (!display) {
			foreach (var item in Hdr.Items.OfType<BoolSetting>()) item.Show(false);
		}

		var warnings = new List<string>();
		if (display && q.HdrWanted == false && q.HdrActive) warnings.Add("Restart needed to go back to SDR");
		if (q.RestartNeeded) warnings.Add("Restart needed");
		if (q.RtTier && !q.Tracing) warnings.Add("RT preset runs its non RT tier because ray tracing is not enabled");
		else if (!q.Custom && !q.RtTier && q.Tracing) warnings.Add("Non RT preset with ray tracing still on");
		QualityWarnings = warnings;

		if (q.RenderScale is { } scale) {
			RenderScale.Set([scale], SendSetting);
			RenderScale.Items[0].Note = scale.Render.Length == 2 && scale.Output.Length == 2 ? $"{scale.Render[0]}x{scale.Render[1]} of {scale.Output[0]}x{scale.Output[1]}" : null;
		} else {
			RenderScale.Set([], SendSetting);
		}

		Driven.Set(q.Driven, SendSetting);
		Always.Set(q.Always, SendSetting);
		foreach (var item in Driven.Items.Concat(Always.Items)) item.Warning = item.Path == "quality.antialiasing" ? q.DlssUnavailable : null;
	}
}
