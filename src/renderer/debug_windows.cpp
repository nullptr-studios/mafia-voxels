#include "renderer/debug_windows.hpp"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <vector>

namespace renderer {

namespace {

struct Entry {
	DebugWindowHandle handle;
	DebugWindowFn draw;
};

std::mutex g_mutex;
std::vector<Entry> g_windows;
std::atomic<DebugWindowHandle> g_next {1};

}

auto addDebugWindow(DebugWindowFn draw) -> DebugWindowHandle {
#if defined(TOAST_DEV_TOOLS)
	if (draw == nullptr) {
		return 0;
	}
	const DebugWindowHandle handle = g_next.fetch_add(1);
	std::scoped_lock lock(g_mutex);
	g_windows.push_back({handle, draw});
	return handle;
#else
	(void)draw;
	return 0;
#endif
}

void removeDebugWindow(DebugWindowHandle handle) {
	std::scoped_lock lock(g_mutex);
	std::erase_if(g_windows, [handle](const Entry& entry) { return entry.handle == handle; });
}

void drawDebugWindows(void* imgui_context) {
	std::vector<Entry> windows;
	{
		std::scoped_lock lock(g_mutex);
		windows = g_windows;
	}
	for (const Entry& window : windows) {
		window.draw(imgui_context);
	}
}

}
