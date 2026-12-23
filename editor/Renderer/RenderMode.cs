/**
 * @file RenderMode.cs
 * @author Xein
 * @date 15 Dec 2026
 */

namespace editor.Renderer;

// same order as the debug views the renderer reports
public enum RenderMode { Lit, ClusterHeatmap, Albedo, Normal, MetallicRoughness, Ambient, SpecularIbl, SpecularIblMip0, Reflection, ReflectionProbes, ProbeCapture, ProbeCubemap, NormalBuffer, RoughnessBuffer, SsrOnly, AmbientOcclusion, IrradianceVolumes, TracedShadowsOnly, TracedShadows, ShadowTerm, VoxelSteps, VoxelTraversal, VoxelBricks, VoxelVolumes, VoxelMaterials, VoxelPaletteId, MotionVectors }
