/**
 * @file render_events.hpp
 * @author Xein
 * @date 30 Nov 2026
 * @api VOXEL_API
 */

#pragma once

#include <string>
#include <toast/events/event.hpp>
#include <toast/types.hpp>
#include <utility>

namespace event {

struct SetRenderMode : Event<SetRenderMode> {
	u32 mode;

	explicit SetRenderMode(u32 mode) : mode(mode) { }
};

struct CaptureFrame : Event<CaptureFrame> { };

struct SetDetailTexturePreview : Event<SetDetailTexturePreview> {
	std::string uid;

	explicit SetDetailTexturePreview(std::string uid) : uid(std::move(uid)) { }
};

}
