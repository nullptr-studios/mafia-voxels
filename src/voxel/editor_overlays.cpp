#include "voxel/editor_overlays.hpp"

namespace voxel {

auto editorOverlays() -> EditorOverlays& {
	static EditorOverlays overlays;
	return overlays;
}

}
