/**
 * @file editor_render_events.cpp
 * @author Xein
 * @date 15 Dec 2026
 */

#include "renderer/editor_render_events.hpp"

#include "render_events.pb.h"

#include <toast/events/proto_event.hpp>

namespace event {

template<>
struct ProtoTraits<RequestRenderPasses> {
	using Proto = proto::events::RequestRenderPasses;
	using Event = RequestRenderPasses;

	static auto toProto(const Event& /*e*/) -> Proto { return Proto {}; }

	static auto fromProto(const Proto& /*p*/) -> Event { return Event {}; }
};

TOAST_PROTO_EVENT(RequestRenderPasses);

template<>
struct ProtoTraits<RenderPassList> {
	using Proto = proto::events::RenderPassList;
	using Event = RenderPassList;

	static auto toProto(const Event& e) -> Proto {
		Proto p;
		for (const RenderPassEntry& pass : e.passes) {
			auto* out = p.add_passes();
			out->set_name(pass.name);
			out->set_enabled(pass.enabled);
		}
		return p;
	}

	static auto fromProto(const Proto& p) -> Event {
		Event e;
		for (const auto& pass : p.passes()) {
			e.passes.push_back({.name = pass.name(), .enabled = pass.enabled()});
		}
		return e;
	}
};

TOAST_PROTO_EVENT(RenderPassList);

template<>
struct ProtoTraits<SetRenderPassEnabled> {
	using Proto = proto::events::SetRenderPassEnabled;
	using Event = SetRenderPassEnabled;

	static auto toProto(const Event& e) -> Proto {
		Proto p;
		p.set_name(e.name);
		p.set_enabled(e.enabled);
		return p;
	}

	static auto fromProto(const Proto& p) -> Event {
		Event e;
		e.name = p.name();
		e.enabled = p.enabled();
		return e;
	}
};

TOAST_PROTO_EVENT(SetRenderPassEnabled);

}
