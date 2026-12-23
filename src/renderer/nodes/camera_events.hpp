/**
 * @file camera_events.hpp
 * @author Xein
 * @date 22 Jul 2026
 */

#pragma once
#include "renderer/fwd.hpp"

#include <toast/events/event.hpp>
#include <toast/world/box.hpp>

namespace event {

struct SetActiveCamera : public Event<SetActiveCamera> {
	toast::Box<renderer::Camera> camera;
};

}
