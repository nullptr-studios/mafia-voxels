#include "renderer/pass_flush.hpp"
#include "renderer/pass_names.hpp"
#include "renderer/pass_registry.hpp"

#include <algorithm>
#include <atomic>
#include <toast/module.hpp>

namespace renderer {

namespace {
std::atomic<void (*)()> g_retired_flush {nullptr};
}

auto orthographicUnsupported(std::string_view pass_name) -> bool {
	return pass_name == pass_names::k_ssr || pass_name == pass_names::k_traced_specular;
}

void setRetiredPassFlush(void (*flush)()) {
	g_retired_flush.store(flush);
}

namespace {

std::atomic<PassRegistry*> g_registry {nullptr};

template<class T>
constexpr auto kindName() -> const char* {
	if constexpr (std::is_same_v<T, IRenderPass>) {
		return "render";
	} else if constexpr (std::is_same_v<T, IPostProcessPass>) {
		return "post_process";
	} else {
		return "compute";
	}
}

}

PassRegistry::PassRegistry() {
	m_render_snapshot = std::make_shared<const std::vector<Entry<IRenderPass>>>();
	m_post_snapshot = std::make_shared<const std::vector<Entry<IPostProcessPass>>>();
	m_compute_snapshot = std::make_shared<const std::vector<Entry<IComputePass>>>();

	toast::onModuleUnload("renderer passes", 50, [](toast::ModuleId module) {
		if (auto* registry = PassRegistry::current()) {
			registry->removeModule(module);
			// the code of the passes is about to be unloaded
			if (auto* flush = g_retired_flush.load()) {
				flush();
			}
		}
	});
}

PassRegistry::~PassRegistry() {
	if (current() == this) {
		install(nullptr);
	}
}

void PassRegistry::install(PassRegistry* registry) noexcept {
	g_registry.store(registry, std::memory_order_release);
}

auto PassRegistry::current() noexcept -> PassRegistry* {
	return g_registry.load(std::memory_order_acquire);
}

template<class T>
void PassRegistry::publish(const std::vector<Entry<T>>& list, Snapshot<T>& snapshot) {
	snapshot = std::make_shared<const std::vector<Entry<T>>>(list);
}

template<class T>
auto PassRegistry::insert(std::vector<Entry<T>>& list, Snapshot<T>& snapshot, std::unique_ptr<T> pass, i32 order) -> PassHandle {
	if (!pass) {
		return {};
	}
	std::scoped_lock lock(m_mutex);
	Entry<T> entry {
	  .id = m_next_id++,
	  .module = toast::currentModule(),
	  .order = order,
	  .sequence = m_next_sequence++,
	  .pass = std::move(pass),
	};
	const u64 id = entry.id;
	const auto position =
	    std::upper_bound(list.begin(), list.end(), entry, [](const Entry<T>& a, const Entry<T>& b) { return a.order < b.order; });
	list.insert(position, std::move(entry));
	publish(list, snapshot);
	return PassHandle {id};
}

auto PassRegistry::add(std::unique_ptr<IRenderPass> pass, i32 order) -> PassHandle {
	return insert(m_render, m_render_snapshot, std::move(pass), order);
}

auto PassRegistry::add(std::unique_ptr<IPostProcessPass> pass, i32 order) -> PassHandle {
	return insert(m_post, m_post_snapshot, std::move(pass), order);
}

auto PassRegistry::add(std::unique_ptr<IComputePass> pass, i32 order) -> PassHandle {
	return insert(m_compute, m_compute_snapshot, std::move(pass), order);
}

void PassRegistry::setRetireSink(std::function<void(std::shared_ptr<void>)> sink) {
	std::scoped_lock lock(m_mutex);
	m_retire = std::move(sink);
}

void PassRegistry::remove(PassHandle handle) {
	if (!handle) {
		return;
	}
	// destroy removed passes after unlock since a destructor may call back
	std::vector<std::shared_ptr<void>> dropped;
	std::function<void(std::shared_ptr<void>)> sink;
	{
		std::scoped_lock lock(m_mutex);
		const auto drop = [&](auto& list, auto& snapshot) {
			const auto it = std::find_if(list.begin(), list.end(), [&](const auto& e) { return e.id == handle.id; });
			if (it == list.end()) {
				return false;
			}
			dropped.push_back(it->pass);
			list.erase(it);
			publish(list, snapshot);
			return true;
		};
		(void)(drop(m_render, m_render_snapshot) || drop(m_post, m_post_snapshot) || drop(m_compute, m_compute_snapshot));
		sink = m_retire;
	}
	if (sink) {
		for (auto& pass : dropped) {
			sink(std::move(pass));
		}
	}
}

void PassRegistry::removeAll() {
	std::vector<std::shared_ptr<void>> dropped;
	{
		std::scoped_lock lock(m_mutex);
		for (auto& e : m_render) {
			dropped.push_back(e.pass);
		}
		for (auto& e : m_post) {
			dropped.push_back(e.pass);
		}
		for (auto& e : m_compute) {
			dropped.push_back(e.pass);
		}
		m_render.clear();
		m_post.clear();
		m_compute.clear();
		publish(m_render, m_render_snapshot);
		publish(m_post, m_post_snapshot);
		publish(m_compute, m_compute_snapshot);
	}
}

void PassRegistry::removeModule(toast::ModuleId module) {
	std::vector<std::shared_ptr<void>> dropped;
	std::function<void(std::shared_ptr<void>)> sink;
	{
		std::scoped_lock lock(m_mutex);
		const auto drop = [&](auto& list, auto& snapshot) {
			const auto first = std::stable_partition(list.begin(), list.end(), [&](const auto& e) { return e.module != module; });
			if (first == list.end()) {
				return;
			}
			for (auto it = first; it != list.end(); ++it) {
				dropped.push_back(it->pass);
			}
			list.erase(first, list.end());
			publish(list, snapshot);
		};
		drop(m_render, m_render_snapshot);
		drop(m_post, m_post_snapshot);
		drop(m_compute, m_compute_snapshot);
		sink = m_retire;
	}
	if (sink) {
		for (auto& pass : dropped) {
			sink(std::move(pass));
		}
	}
}

auto PassRegistry::renderPasses() const -> Snapshot<IRenderPass> {
	std::scoped_lock lock(m_mutex);
	return m_render_snapshot;
}

auto PassRegistry::postProcessPasses() const -> Snapshot<IPostProcessPass> {
	std::scoped_lock lock(m_mutex);
	return m_post_snapshot;
}

auto PassRegistry::computePasses() const -> Snapshot<IComputePass> {
	std::scoped_lock lock(m_mutex);
	return m_compute_snapshot;
}

auto PassRegistry::list() const -> std::vector<PassInfo> {
	std::scoped_lock lock(m_mutex);
	std::vector<PassInfo> out;
	const auto collect = [&](const auto& entries, auto tag) {
		using T = typename decltype(tag)::type;
		for (const auto& e : entries) {
			bool enabled = true;
			if constexpr (!std::is_same_v<T, IComputePass>) {
				enabled = e.pass->isEnabled();
			}
			out.push_back({.name = std::string(e.pass->name()), .kind = kindName<T>(), .enabled = enabled, .order = e.order});
		}
	};
	collect(m_render, std::type_identity<IRenderPass> {});
	collect(m_post, std::type_identity<IPostProcessPass> {});
	collect(m_compute, std::type_identity<IComputePass> {});
	return out;
}

auto PassRegistry::setEnabled(std::string_view name, bool enabled) -> bool {
	std::scoped_lock lock(m_mutex);
	bool found = false;
	for (const auto& e : m_render) {
		if (e.pass->name() == name) {
			e.pass->setEnabled(enabled);
			found = true;
		}
	}
	for (const auto& e : m_post) {
		if (e.pass->name() == name) {
			e.pass->setEnabled(enabled);
			found = true;
		}
	}
	return found;
}

auto addPass(std::unique_ptr<IRenderPass> pass, i32 order) -> PassHandle {
	auto* registry = PassRegistry::current();
	return registry ? registry->add(std::move(pass), order) : PassHandle {};
}

auto addPass(std::unique_ptr<IPostProcessPass> pass, i32 order) -> PassHandle {
	auto* registry = PassRegistry::current();
	return registry ? registry->add(std::move(pass), order) : PassHandle {};
}

auto addPass(std::unique_ptr<IComputePass> pass, i32 order) -> PassHandle {
	auto* registry = PassRegistry::current();
	return registry ? registry->add(std::move(pass), order) : PassHandle {};
}

void removePass(PassHandle handle) {
	if (auto* registry = PassRegistry::current()) {
		registry->remove(handle);
	}
}

auto listPasses() -> std::vector<PassInfo> {
	auto* registry = PassRegistry::current();
	return registry ? registry->list() : std::vector<PassInfo> {};
}

auto setPassEnabled(std::string_view name, bool enabled) -> bool {
	auto* registry = PassRegistry::current();
	return registry && registry->setEnabled(name, enabled);
}

}
