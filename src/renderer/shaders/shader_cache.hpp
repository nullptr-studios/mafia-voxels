/**
 * @file shader_cache.hpp
 * @author Xein
 * @date 17 Jul 2026
 */

#pragma once

#include "renderer/assets/shader.hpp"
#include "renderer/gpu.hpp"
#include "renderer/shaders/shader_reflection.hpp"

#include <atomic>
#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <toast/assets/core_types.hpp>
#include <toast/events/event.hpp>
#include <toast/events/listener.hpp>
#include <toast/uid.hpp>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace renderer {

class ShaderCache {
public:
	struct Entry {
		std::vector<std::byte> spirv;
		ShaderReflection reflection;
		uint64_t hash = 0;
		std::string source_uri;
		std::vector<std::string> dependencies;
	};

	static void create();
	static void destroy();
	static auto get() -> ShaderCache&;

	struct StartupProgress {
		size_t total = 0;
		size_t finished = 0;
		std::vector<std::string> compiling;
		size_t compiled = 0;
	};

	void compileAllAtStartup(const std::function<void(const StartupProgress&)>& on_progress = {});

	auto acquire(toast::UID uid) -> std::shared_ptr<const Entry>;

	auto ensureCompiled(toast::UID uid) -> bool;

	auto onShaderSourceReloaded(toast::UID uid) -> bool;

	static auto fnv1a(const void* data, size_t size) -> uint64_t;

private:
	using EntryPtr = std::shared_ptr<const Entry>;

	ShaderCache();

	auto loadOrCompile(toast::UID uid) -> EntryPtr;
	auto compile(toast::UID uid, const std::string& source) -> EntryPtr;
	static auto loadFromDisk(toast::UID uid) -> EntryPtr;
	auto isDiskCacheFresh(toast::UID uid, uint64_t source_hash) -> bool;
	auto sourceOf(toast::UID uid) -> std::optional<std::string>;

	void loadHashIndexLocked();
	void saveHashIndexLocked();
	auto sourceHandleLocked(toast::UID uid) -> assets::Handle<Shader>&;

	std::mutex m_mutex;
	std::unordered_map<uint64_t, EntryPtr> m_entries;
	std::unordered_map<uint64_t, std::shared_future<EntryPtr>> m_in_flight;
	std::atomic<size_t> m_compiled_count {0};
	std::atomic<size_t> m_module_count {0};
	std::mutex m_active_mutex;
	std::vector<std::string> m_active_compiles;
	std::unordered_map<uint64_t, assets::Handle<Shader>> m_sources;
	std::unordered_map<uint64_t, std::unordered_set<uint64_t>> m_reverse_deps;
	nlohmann::json m_hash_index;
	bool m_hash_index_loaded = false;

	event::Listener m_listener;
};

}
