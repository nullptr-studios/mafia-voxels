/**
 * @file perf_window.hpp
 * @author dario
 * @date 09/10/2026
 */

#pragma once

#if defined(TOAST_DEV_TOOLS)

#include "renderer/passes/debug/perf_stats.hpp"

namespace renderer {

class PerfWindow {
public:
	void draw();

private:
	void drawSummary(bool has_gpu);
	void drawFrameGraph(float width, float height);
	void drawPhaseBar(float width, float height) const;
	void drawFrameTab();
	void drawGpuTab();
	static void drawMemoryTab();
	static void drawSceneTab();
	static void drawShadowsTab();
	void drawQualityTab();

	PerfStats m_stats;
	float m_graph_scale_ms = 0.0f;

	bool m_expanded = false;
	bool m_apply_expanded_size = false;
	float m_expanded_width = 0.0f;
	float m_expanded_height = 0.0f;
	float m_window_x = 0.0f;
	float m_window_y = 0.0f;
	bool m_hide_idle_passes = true;
	float m_render_scale_edit = 1.0f;
	bool m_render_scale_editing = false;
};

}

#endif
