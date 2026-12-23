/**
 * @file gizmo_draw_exchange.hpp
 * @author Xein
 * @date 21 Dec 2026
 *
 * @brief Hands the editor's gizmo draw list from the main thread to the gizmo pass.
 */

#pragma once

#include <atomic>
#include <editor/gizmo_draw_list.hpp>
#include <mutex>
#include <utility>

namespace renderer {

/**
 * @brief Carries the editor's gizmo draw list from the main thread to the render thread.
 *
 * The editor calls `EditorViewport::setGizmoDrawList()` on the main thread with
 * a list that is only valid during the call. publish() copies it, and the
 * gizmo pass picks up the newest copy with acquire() on the render thread.
 *
 * Three lists change hands, so neither thread copies while holding the lock:
 * - the main thread copies into its own staging list, then swaps it with the
 *   shared one under the mutex
 * - the render thread swaps the shared list with its own under the mutex, only
 *   when a new one arrived, and draws from its own list for the rest of the frame
 *
 * The lists keep their capacity as they swap, so a steady gizmo allocates nothing.
 */
class GizmoDrawExchange {
public:
	/**
	 * @brief Copies this frame's list for the render thread. Main thread only.
	 * @param list  The gizmo to draw, or null to draw none. Only read during the call.
	 */
	void publish(const editor::GizmoDrawList* list) {
		if (list != nullptr) {
			m_staging.lines.assign(list->lines.begin(), list->lines.end());
			m_staging.triangles.assign(list->triangles.begin(), list->triangles.end());
			m_staging.labels.assign(list->labels.begin(), list->labels.end());
		} else {
			m_staging.clear();
		}
		const std::lock_guard lock(m_mutex);
		std::swap(m_staging, m_shared);
		m_fresh = true;
	}

	/**
	 * @brief The newest list the main thread published. Render thread only.
	 *
	 * Returns the same list again until the next publish().
	 *
	 * @return The list to draw. Valid until the next acquire().
	 */
	auto acquire() -> const editor::GizmoDrawList& {
		const std::lock_guard lock(m_mutex);
		if (m_fresh) {
			std::swap(m_shared, m_render);
			m_fresh = false;
		}
		return m_render;
	}

	/**
	 * @brief Says whether the gizmo pass can draw, so the editor falls back to debug lines when it can't.
	 * @param ready  True once the pass has its shader.
	 */
	void setReady(bool ready) noexcept { m_ready.store(ready, std::memory_order_release); }

	/**
	 * @brief Tells whether a gizmo pass is there to draw what is published.
	 * @return True once the pass called setReady(true).
	 */
	[[nodiscard]]
	auto ready() const noexcept -> bool {
		return m_ready.load(std::memory_order_acquire);
	}

private:
	std::mutex m_mutex;
	editor::GizmoDrawList m_staging;    // main thread only
	editor::GizmoDrawList m_shared;     // guarded by m_mutex
	bool m_fresh = false;               // guarded by m_mutex
	editor::GizmoDrawList m_render;     // render thread only
	std::atomic_bool m_ready {false};
};

}
