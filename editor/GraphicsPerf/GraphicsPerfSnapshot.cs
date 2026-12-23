/**
 * @file GraphicsPerfSnapshot.cs
 * @author Xein
 * @date 14 Dec 2026
 */

using System.Collections.Generic;
using System.Text.Json;
using editor.Tools;

namespace editor.GraphicsPerf;

internal sealed class GraphicsSnapshot {
	public bool Available { get; init; }
	public bool Disabled { get; init; }
	public bool Sampling { get; init; }
	public ulong Serial { get; init; }
	public bool HasGpu { get; init; }
	public bool GpuSupported { get; init; }
	public double IntervalMs { get; init; }
	public double GpuMs { get; init; }
	public double BudgetMs { get; init; }
	public double Cap { get; init; }
	public bool Focused { get; init; }
	public FrameSample Sample { get; init; } = new();
	public double[] IntervalHistory { get; init; } = [];
	public double[] GpuHistory { get; init; } = [];
	public List<PhaseRow> Phases { get; init; } = [];
	public List<VerdictRow> Verdicts { get; init; } = [];
	public double GraphicsAvg { get; init; }
	public double GraphicsBaseline { get; init; } = -1;
	public List<PassRow> Passes { get; init; } = [];
	public MemoryInfo Memory { get; init; } = new();
	public SceneInfo Scene { get; init; } = new();
	public ShadowsInfo Shadows { get; init; } = new();
	public QualityInfo Quality { get; init; } = new();

}

internal sealed class FrameSample {
	public double RenderFps { get; init; }
	public double GameFps { get; init; }
	public double TickRate { get; init; }
	public double SkippedPerSecond { get; init; }
	public double RepeatedRatio { get; init; }
	public double WaitRatio { get; init; }
	public double UploadMs { get; init; }
	public double RecordMs { get; init; }
	public double SubmitMs { get; init; }
	public double BuildMs { get; init; }
	public double SlotWaitMs { get; init; }
	public double P99IntervalMs { get; init; }
	public double MaxIntervalMs { get; init; }
}

internal sealed class PhaseRow {
	public string Label { get; init; } = "";
	public double Ms { get; init; }
	public int[] Color { get; init; } = [128, 128, 128];
}

internal sealed class VerdictRow {
	public string Label { get; init; } = "";
	public bool Bad { get; init; }
	public bool Warn { get; init; }
	public string Detail { get; init; } = "";
}

internal sealed class PassRow {
	public string Name { get; init; } = "";
	public int Depth { get; init; }
	public double GpuAvg { get; init; }
	public double GpuPeak { get; init; }
	public double CpuAvg { get; init; }
	public double Runs { get; init; }
	public double Presence { get; init; }
	public double Baseline { get; init; } = -1;

	public double PerFrame => GpuAvg * Presence;
}

// the render scale also says what it draws at
internal sealed class RenderScaleRow : SettingRow {
	public uint[] Render { get; init; } = [];
	public uint[] Output { get; init; } = [];
}

internal sealed class PoolInfo {
	public string Name { get; init; } = "";
	public bool Created { get; init; }
	public ulong Capacity { get; init; }
	public ulong Allocated { get; init; }
	public uint SlotsInUse { get; init; }
}

internal sealed class HeapInfo {
	public uint Index { get; init; }
	public bool DeviceLocal { get; init; }
	public ulong Size { get; init; }
	public ulong Usage { get; init; }
	public ulong Budget { get; init; }
	public ulong AllocationBytes { get; init; }
	public uint AllocationCount { get; init; }
	public uint BlockCount { get; init; }
	public ulong BlockBytes { get; init; }
}

internal sealed class UploadInfo {
	public uint SlotsInFlight { get; init; }
	public uint SlotCount { get; init; }
	public ulong BatchesInFlight { get; init; }
	public ulong WaitingJobs { get; init; }
	public ulong HostBytes { get; init; }
	public ulong HostBudget { get; init; }
}

internal sealed class VideoInfo {
	public ulong DecodedBytes { get; init; }
	public ulong BudgetBytes { get; init; }
	public ulong ReservedBytes { get; init; }
	public uint StreamingVideos { get; init; }
	public ulong StreamingBytes { get; init; }
}

internal sealed class ComputeInfo {
	public uint Family { get; init; }
	public ulong Submitted { get; init; }
	public ulong Completed { get; init; }
}

internal sealed class MemoryInfo {
	public ulong WorkingSet { get; init; }
	public ulong PeakWorkingSet { get; init; }
	public ulong Committed { get; init; }
	public ulong BytesPerBrick { get; init; }
	public List<PoolInfo> Pools { get; init; } = [];
	public List<SettingRow> Limits { get; init; } = [];
	public bool BudgetSupported { get; init; }
	public List<HeapInfo> Heaps { get; init; } = [];
	public UploadInfo Uploads { get; init; } = new();
	public VideoInfo Video { get; init; } = new();
	public ComputeInfo Compute { get; init; } = new();
}

internal sealed class ClipLevel {
	public bool Whole { get; init; }
	public uint Boxes { get; init; }
	public ulong Cells { get; init; }
	public ulong Largest { get; init; }
	public ulong Queued { get; init; }
}

internal sealed class ClipmapInfo {
	public uint Edits { get; init; }
	public uint EditBoxes { get; init; }
	public uint MaxBoxes { get; init; }
	public uint BodyBoxes { get; init; }
	public bool HistoryLost { get; init; }
	public List<ClipLevel> Levels { get; init; } = [];
}

internal sealed class SceneInfo {
	public bool Frame { get; init; }
	public ulong Meshes { get; init; }
	public ulong MeshesVisible { get; init; }
	public ulong MaterialRanges { get; init; }
	public ulong Voxels { get; init; }
	public ulong VoxelsVisible { get; init; }
	public ulong Lights { get; init; }
	public uint LightsSubmitted { get; init; }
	public ClipmapInfo? Clipmap { get; init; }
}

internal sealed class ShadowSlots {
	public uint SpotUsed { get; init; }
	public uint SpotBudget { get; init; }
	public uint SpotDenied { get; init; }
	public uint PointUsed { get; init; }
	public uint PointBudget { get; init; }
	public uint PointDenied { get; init; }
}

internal sealed class ShadowsInfo {
	public ShadowSlots? Slots { get; init; }
	public List<SettingRow> Settings { get; init; } = [];
}

internal sealed class QualityInfo {
	public List<SettingRow> Preset { get; init; } = [];
	public bool Tracing { get; init; }
	public string TracingReason { get; init; } = "";
	public bool HdrActive { get; init; }
	public bool? HdrDisplay { get; init; }
	public List<SettingRow> Hdr { get; init; } = [];
	public bool? HdrWanted { get; init; }
	public bool Custom { get; init; }
	public bool RtTier { get; init; }
	public bool RestartNeeded { get; init; }
	public RenderScaleRow? RenderScale { get; init; }
	public string? DlssUnavailable { get; init; }
	public List<SettingRow> Driven { get; init; } = [];
	public List<SettingRow> Always { get; init; } = [];
}
