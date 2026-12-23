/**
 * @file PaletteExtension.cs
 * @author Xein
 * @date 09 Dec 2026
 */

using editor.Assets.Types;
using editor.DetailTextureEditor;
using editor.GraphicsPerf;
using editor.Renderer;
using editor.Extensions;
using editor.VoxelEditor;

namespace editor.Palette;

public sealed class PaletteExtension : IEditorExtension {
	public void Register(IEditorHost host) {
		host.AddAssetType(new VoxelPaletteAsset());
		host.AddToastTool(new PaletteTool());
		GraphicsPerfNative.Host = host;
		host.AddToastTool(new GraphicsPerfTool());
		host.AddEditorOpener("DetailTextureEditor", asset => DetailTextureEditorWindow.Open(asset.Uid));
		host.AddDynamicSchema(new editor.Assets.MaterialSchema());
		VoxelEditorActions.Register(host);
		RendererNative.Host = host;
		RendererNative.ApplyDebugWindows();
		// a native hot reload makes a new renderer, which starts with its debug windows shown; Register doesn't
		// run again for it, so the toolbar's choice is sent once more after every reload
		editor.Engine.ExtensionEvents.Changed += RendererNative.ApplyDebugWindows;
		host.AddToolbarItem("renderer.passes", () => new RenderPassesButton(), -10);
		host.AddToolbarItem("renderer.debug_windows", () => new DebugWindowsToggle());
		host.AddSettingsPanel("renderer", () => new BakingPanel());
		// a voxel model slot also takes a prefab
		host.AddAssetCompatibility("voxel_model", "node");
	}

	public void Unregister() {
		editor.Engine.ExtensionEvents.Changed -= RendererNative.ApplyDebugWindows;
		VoxelEditorActions.Unregister();
		GraphicsPerfNative.Host = null;
		RendererNative.Host = null;
	}
}
