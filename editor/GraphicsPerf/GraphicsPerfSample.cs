/**
 * @file GraphicsPerfSample.cs
 * @author Xein
 * @date 15 Dec 2026
 */

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json;
using editor.Tools;

namespace editor.GraphicsPerf;

// made up numbers that show every part of the panel at once, held steady so the layout does not jump while styling it
internal static class GraphicsPerfSample {
	private const ulong MiB = 1024UL * 1024UL;

	private static readonly (string Name, int Depth, double Gpu, double Peak, double Cpu, double Runs, double Presence, double Baseline)[] s_passes = [
		("Shadows", 0, 1.10, 1.30, 0.08, 1, 1, 1.05),
		("Spot shadows", 1, 0.70, 0.90, 0.05, 6, 1, 0.70),
		("Point shadows", 1, 0.40, 1.40, 0.03, 2, 0.6, 0.30),
		("Geometry", 0, 2.40, 2.60, 0.21, 1, 1, 2.50),
		("Voxels", 1, 1.60, 1.70, 0.12, 1, 1, 1.62),
		("Meshes", 1, 0.80, 0.90, 0.09, 1, 1, -1),
		("Lighting", 0, 1.90, 2.10, 0.06, 1, 1, 1.40),
		("Radiance clipmap", 1, 1.20, 3.10, 0.04, 1, 0.8, 0.80),
		("Post", 0, 0.60, 0.65, 0.03, 1, 1, 0.61),
		("Bloom", 1, 0.25, 0.27, 0.01, 1, 1, 0.25),
		("Debug overlay", 0, 0.001, 0.002, 0.001, 0, 0, -1),
		("UI", 0, 0.20, 0.22, 0.05, 1, 1, 0.21)
	];

	private static readonly (string Label, double Ms)[] s_phases = [("Upload", 0.6), ("Record", 1.4), ("Submit", 0.3), ("Present", 0.4), ("Wait", 9.8)];

	public static GraphicsSnapshot Make(int frame, bool baseline, IReadOnlyDictionary<string, double> values) {
		var random = new Random(frame);
		var budget = 1000.0 / 60.0;
		var intervals = new double[FrameGraph.HistoryLength];
		var gpus = new double[FrameGraph.HistoryLength];
		for (var i = 0; i < intervals.Length; i++) {
			var t = (frame * 6) + i;
			// mostly on budget with a slow wave and a few hitches so every bar color shows
			var hitch = t % 83 == 0 ? 2.1 : t % 37 == 0 ? 1.25 : 1.0;
			intervals[i] = budget * (0.95 + (0.08 * Math.Sin(t * 0.07)) + (0.04 * random.NextDouble())) * hitch;
			gpus[i] = 7.2 + (1.5 * Math.Sin(t * 0.05)) + random.NextDouble();
		}

		var interval = intervals[^1];
		var serial = (ulong)(frame / 5);
		var passes = s_passes.Select(p => new PassRow {
			Name = p.Name,
			Depth = p.Depth,
			GpuAvg = p.Gpu * (0.97 + (0.06 * random.NextDouble())),
			GpuPeak = p.Peak,
			CpuAvg = p.Cpu,
			Runs = p.Runs,
			Presence = p.Presence,
			Baseline = baseline ? p.Baseline : -1
		}).ToList();

		return new GraphicsSnapshot {
			Available = true,
			Serial = serial,
			HasGpu = true,
			GpuSupported = true,
			IntervalMs = interval,
			GpuMs = gpus[^1],
			BudgetMs = budget,
			Cap = 60,
			Focused = false,
			Sample = new FrameSample {
				RenderFps = 1000.0 / interval,
				GameFps = 59.6,
				TickRate = 120,
				SkippedPerSecond = 0.4,
				RepeatedRatio = 0.03,
				WaitRatio = 0.41,
				UploadMs = 0.6,
				RecordMs = 1.4,
				SubmitMs = 0.3,
				BuildMs = 2.2,
				SlotWaitMs = 0.8,
				P99IntervalMs = intervals.Order().ElementAt((int)(intervals.Length * 0.99)),
				MaxIntervalMs = intervals.Max()
			},
			IntervalHistory = intervals,
			GpuHistory = gpus,
			Phases = s_phases.Select(p => new PhaseRow { Label = p.Label, Ms = p.Ms * (0.9 + (0.2 * random.NextDouble())) }).ToList(),
			Verdicts = [
				new VerdictRow { Label = "ok", Detail = "on budget, GPU bound" },
				new VerdictRow { Label = "slow", Warn = true, Detail = "3% of frames drawn twice" },
				new VerdictRow { Label = "full", Bad = true, Detail = "2 visible lights cast no shadow" }
			],
			GraphicsAvg = passes.Where(p => p.Depth == 0).Sum(p => p.PerFrame) + 0.35,
			GraphicsBaseline = baseline ? 6.9 : -1,
			Passes = passes,
			Memory = new MemoryInfo {
				WorkingSet = 2380 * MiB,
				PeakWorkingSet = 2710 * MiB,
				Committed = 3140 * MiB,
				BytesPerBrick = 4096,
				Pools = [
					new PoolInfo { Name = "Color", Created = true, Capacity = 262144, Allocated = 196000 + ((ulong)frame % 50 * 1200), SlotsInUse = 241000 },
					new PoolInfo { Name = "Normal", Created = true, Capacity = 131072, Allocated = 41000, SlotsInUse = 52000 },
					new PoolInfo { Name = "Emissive", Created = false }
				],
				Limits = [Slider("memory.brick_budget", "Brick pool budget MiB", "Memory the voxel bricks may use", 256, 4096, 1024, true, values, restart: true)],
				BudgetSupported = false,
				Heaps = [
					new HeapInfo { Index = 0, DeviceLocal = true, Size = 8192 * MiB, Usage = 5800 * MiB, Budget = 7400 * MiB, AllocationBytes = 5100 * MiB, AllocationCount = 1840, BlockCount = 41, BlockBytes = 5400 * MiB },
					new HeapInfo { Index = 1, DeviceLocal = false, Size = 16384 * MiB, Usage = 410 * MiB, Budget = 12000 * MiB, AllocationBytes = 380 * MiB, AllocationCount = 212, BlockCount = 6, BlockBytes = 512 * MiB }
				],
				Uploads = new UploadInfo { SlotsInFlight = 2, SlotCount = 3, BatchesInFlight = 4, WaitingJobs = 11, HostBytes = 38 * MiB, HostBudget = 64 * MiB },
				Video = new VideoInfo { DecodedBytes = 92 * MiB, BudgetBytes = 128 * MiB, ReservedBytes = 16 * MiB, StreamingVideos = 1, StreamingBytes = 24 * MiB },
				Compute = new ComputeInfo { Family = 2, Submitted = 18000 + (ulong)frame, Completed = 17998 + (ulong)frame }
			},
			Scene = new SceneInfo {
				Frame = true,
				Meshes = 1840,
				MeshesVisible = 612,
				MaterialRanges = 94,
				Voxels = 320,
				VoxelsVisible = 141,
				Lights = 38,
				LightsSubmitted = 52,
				Clipmap = new ClipmapInfo {
					Edits = 46,
					EditBoxes = 16,
					MaxBoxes = 16,
					BodyBoxes = 5,
					HistoryLost = true,
					Levels = [
						new ClipLevel { Boxes = 9, Cells = 18432, Largest = 4096, Queued = 2 },
						new ClipLevel { Boxes = 5, Cells = 9216, Largest = 2048, Queued = 0 },
						new ClipLevel { Whole = true, Boxes = 1, Cells = 262144, Largest = 262144, Queued = 1 },
						new ClipLevel { Boxes = 0, Cells = 0, Largest = 0, Queued = 0 }
					]
				}
			},
			Shadows = new ShadowsInfo {
				Slots = new ShadowSlots { SpotUsed = 8, SpotBudget = 8, SpotDenied = 2, PointUsed = 3, PointBudget = 4, PointDenied = 0 },
				Settings = [
					Slider("shadows.spot_budget", "Spot shadow budget", "Spot lights that may cast a shadow at once", 0, 32, 8, true, values),
					Slider("shadows.point_budget", "Point shadow budget", "Each point light costs six spot lights", 0, 16, 4, true, values),
					Choice("shadows.resolution", "Resolution", "Texels per shadow map side", ["512", "1024", "2048", "4096"], 2, values),
					Bool("shadows.soft", "Soft edges", "Filtered edges, four times the samples", true, values)
				]
			},
			Quality = new QualityInfo {
				Preset = [Choice("quality.preset", "Preset", "", ["Low", "Medium", "High", "Ultra", "Ultra RT", "Custom"], 4, values)],
				Tracing = false,
				TracingReason = "the device has no ray query support",
				HdrActive = false,
				Hdr = [Bool("display.hdr", "HDR output", "Use the display's HDR mode when it has one", true, values, restart: true)],
				HdrWanted = true,
				HdrDisplay = false,
				DlssUnavailable = "DLSS is not available: built without DLSS",
				Custom = false,
				RtTier = true,
				RestartNeeded = true,
				RenderScale = new RenderScaleRow {
					Path = "quality.render_scale",
					Name = "Render scale",
					Description = "Fraction of the window drawn, the rest is upscaled",
					Type = "float",
					Value = Number(values.GetValueOrDefault("quality.render_scale", 0.75)),
					Min = Number(0.1),
					Max = Number(1.0),
					Render = [1920, 1080],
					Output = [2560, 1440]
				},
				Driven = [
					Bool("quality.ssao", "Ambient occlusion", "Darkens creases and contact points", true, values, preset: true),
					Slider("quality.gi_bounces", "Light bounces", "Indirect light bounces in the radiance clipmap", 0, 4, 2, true, values, preset: true),
					Choice("quality.texture_filter", "Texture filter", "", ["Nearest", "Bilinear", "Anisotropic 4x", "Anisotropic 16x"], 3, values, preset: true),
					Slider("quality.lod_bias", "Detail distance", "", 0.25, 2.0, 1.0, false, values, preset: true)
				],
				Always = [
					Bool("display.vsync", "Vertical sync", "", true, values),
					Number("display.frame_cap", "Frame cap", "0 is uncapped", 60, values),
					Choice("quality.antialiasing", "Anti-aliasing", "DLSS on NVIDIA RTX GPUs, TAA everywhere else. Needs TAA on", ["TAA", "DLSS"], 1, values),
					new SettingRow { Path = "debug.views", Name = "Debug views", Type = "array", Value = Json("[]") }
				]
			}
		};
	}

	private static JsonElement Json(string text) {
		using var doc = JsonDocument.Parse(text);
		return doc.RootElement.Clone();
	}

	private static JsonElement Number(double value) => Json(value.ToString(Format.Inv));

	private static SettingRow Slider(string path, string name, string description, double min, double max, double value, bool integer,
		IReadOnlyDictionary<string, double> values, bool restart = false, bool preset = false) => new() {
		Path = path,
		Name = name,
		Description = description,
		Restart = restart,
		PresetDriven = preset,
		Type = integer ? "int" : "float",
		Value = Number(values.GetValueOrDefault(path, value)),
		Min = Number(min),
		Max = Number(max)
	};

	private static SettingRow Choice(string path, string name, string description, string[] options, int value, IReadOnlyDictionary<string, double> values,
		bool preset = false) => new() {
		Path = path,
		Name = name,
		Description = description,
		PresetDriven = preset,
		Type = "int",
		Options = options,
		Value = Number(values.GetValueOrDefault(path, value))
	};

	private static SettingRow Bool(string path, string name, string description, bool value, IReadOnlyDictionary<string, double> values, bool restart = false,
		bool preset = false) => new() {
		Path = path,
		Name = name,
		Description = description,
		Restart = restart,
		PresetDriven = preset,
		Type = "bool",
		Value = Json(values.TryGetValue(path, out var v) ? (v != 0 ? "true" : "false") : value ? "true" : "false")
	};

	private static SettingRow Number(string path, string name, string description, double value, IReadOnlyDictionary<string, double> values) => new() {
		Path = path,
		Name = name,
		Description = description,
		Type = "int",
		Value = Number(values.GetValueOrDefault(path, value))
	};
}
