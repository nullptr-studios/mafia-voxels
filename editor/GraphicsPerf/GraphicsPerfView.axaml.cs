/**
 * @file GraphicsPerfView.axaml.cs
 * @author Xein
 * @date 15 Dec 2026
 */

using Avalonia.Controls;
using editor.Tools;

namespace editor.GraphicsPerf;

public partial class GraphicsPerfView : ToolView {
	public GraphicsPerfView() {
		InitializeComponent();
		if (!Design.IsDesignMode) DataContext = new GraphicsPerfViewModel();
	}
}
