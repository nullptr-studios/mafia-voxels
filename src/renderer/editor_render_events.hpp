/**
 * @file editor_render_events.hpp
 * @author Xein
 * @date 15 Dec 2026
 */

#pragma once

#include <string>
#include <toast/events/event.hpp>
#include <vector>

namespace event {

struct RenderPassEntry {
	std::string name;
	bool enabled = true;
};

struct RequestRenderPasses : Event<RequestRenderPasses> { };

struct RenderPassList : Event<RenderPassList> {
	std::vector<RenderPassEntry> passes;
};

struct SetRenderPassEnabled : Event<SetRenderPassEnabled> {
	std::string name;
	bool enabled = true;
};

}
