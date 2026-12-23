#include "fog_volume.hpp"

#include "renderer/vulkan_renderer.hpp"

namespace renderer {

void FogVolume::init() {
	renderer::registerFogVolumeProxy(this);
	m_registered_proxy = true;
}

void FogVolume::end() {
	if (!m_registered_proxy) {
		return;
	}

	renderer::unregisterFogVolumeProxy(this);
	m_registered_proxy = false;
}

void FogVolume::destroy() {
	end();
}

}
