/**
 * @file PaletteTool.cs
 * @author Xein
 * @date 09 Dec 2026
 */

using System.Collections.Generic;
using System.Threading.Tasks;
using Avalonia.Controls;
using editor.Assets.Types;
using editor.Extensions;

namespace editor.Palette;

public sealed class PaletteTool : ToastTool {
	private PaletteViewModel? m_viewModel;
	private ToastAsset? m_pending;

	public override string Id => "palette";
	public override IReadOnlyList<string> AssetTypes => ["voxel_palette"];
	public override string Title => "Palette Editor";
	public override string Icon => "Brush";

	public override Control CreateView() {
		m_viewModel = new PaletteViewModel { Id = Id, Title = Title, CanPin = false, CanFloat = false };
		var view = new PaletteView { DataContext = m_viewModel };
		if (m_pending is { } pending) {
			m_pending = null;
			OpenAsset(pending);
		}

		return view;
	}

	public override void OpenAsset(ToastAsset asset) {
		if (m_viewModel is null) {
			m_pending = asset;
			return;
		}

		if (asset.Definition is not BaseAsset definition) return;
		m_viewModel.OpenFile(asset.Uid, asset.VirtualPath, definition, asset.ContentSourcePath);
	}

	public override ToastDocument? Document => m_viewModel is { CurrentPath.Length: > 0 } vm ? new ToastDocument(vm.CurrentPath, vm.CurrentUid) : null;
	public override editor.Workspace.IAutosavable? Autosavable => m_viewModel;
	public override bool IsDirty => m_viewModel?.IsDirty ?? false;
	public override Task<bool> ConfirmClose() => m_viewModel?.ConfirmCloseCurrentAsync() ?? Task.FromResult(true);
	public override Task Save() => m_viewModel?.SaveCommand.ExecuteAsync(null) ?? Task.CompletedTask;

	public override string? SaveState() => m_viewModel is { CurrentPath.Length: > 0 } vm ? vm.CurrentUid + "|" + vm.CurrentPath : null;

	public override void RestoreState(string? state) {
		if (state is null || m_viewModel is null) return;
		var split = state.IndexOf('|');
		if (split < 0 || editor.Assets.AssetDatabase.TryResolve(state[..split], out _, out _) is false) return;
		m_viewModel.OpenFile(state[..split], state[(split + 1)..], null!);
	}
}
