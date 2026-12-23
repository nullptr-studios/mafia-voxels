#include "voxel/assets/vox_import.hpp"

namespace voxel {

using voxel::BrickPool;
using voxel::k_brick_dim;
using voxel::k_palette_size;
using voxel::LatticeOrientation;
using voxel::LatticePlacement;
using voxel::PaletteEntry;
using voxel::Volume;

auto voxOrientationFromByte(u8 rotation) -> std::optional<LatticeOrientation> {
	const u8 row_x = rotation & 0x03u;
	const u8 row_y = (rotation >> 2) & 0x03u;
	if (row_x > 2 || row_y > 2 || row_x == row_y) {
		return std::nullopt;
	}

	LatticeOrientation out;
	out.source = {row_x, row_y, static_cast<u8>(3u - row_x - row_y)};
	out.flip = {((rotation >> 4) & 1u) != 0, ((rotation >> 5) & 1u) != 0, ((rotation >> 6) & 1u) != 0};
	return out;
}

auto voxOrientationToByte(const LatticeOrientation& orientation) -> u8 {
	auto out = static_cast<u8>(orientation.source[0] | (orientation.source[1] << 2));
	for (u32 axis = 0; axis < 3; ++axis) {
		if (orientation.flip[axis]) {
			out |= static_cast<u8>(1u << (4 + axis));
		}
	}
	return out;
}

auto composeVoxTransforms(const VoxTransform& parent, const VoxTransform& local) -> VoxTransform {
	VoxTransform out;
	for (u32 axis = 0; axis < 3; ++axis) {
		const u8 through = parent.orientation.source[axis];
		out.orientation.source[axis] = local.orientation.source[through];
		out.orientation.flip[axis] = parent.orientation.flip[axis] != local.orientation.flip[through];

		const i32 along = local.translation[through];
		out.translation[axis] = parent.translation[axis] + (parent.orientation.flip[axis] ? -along : along);
	}
	return out;
}

auto voxPlacementOf(const VoxTransform& world, glm::uvec3 model_dims) -> LatticePlacement {
	LatticePlacement out;
	out.orientation = world.orientation;
	for (u32 axis = 0; axis < 3; ++axis) {
		const auto size = static_cast<i32>(model_dims[world.orientation.source[axis]]);
		out.offset[axis] =
		    world.orientation.flip[axis] ? world.translation[axis] + ((size + 1) / 2) : world.translation[axis] - (size / 2);
	}
	return out;
}

auto flattenVoxScene(const VoxScene& scene) -> std::vector<VoxPlacement> {
	std::vector<VoxPlacement> out;

	if (scene.nodes.empty()) {
		out.reserve(scene.models.size());
		for (u32 i = 0; i < scene.models.size(); ++i) {
			out.push_back(VoxPlacement {.model = i, .placement = voxPlacementOf(VoxTransform {}, scene.models[i].dims)});
		}
		return out;
	}

	struct Pending {
		u32 node = 0;
		VoxTransform world;
		std::string name;
		bool hidden = false;
	};

	std::vector<Pending> stack;
	stack.push_back(Pending {});
	while (!stack.empty()) {
		const Pending current = stack.back();
		stack.pop_back();

		const VoxNode& node = scene.nodes[current.node];
		const VoxTransform world = composeVoxTransforms(current.world, node.local);
		const std::string name = node.name.empty() ? current.name : node.name;
		const bool hidden = current.hidden || node.hidden;

		if (node.model.has_value()) {
			out.push_back(
			    VoxPlacement {
			      .model = *node.model,
			      .name = name,
			      .hidden = hidden,
			      .placement = voxPlacementOf(world, scene.models[*node.model].dims),
			    }
			);
		}

		for (usize i = node.children.size(); i-- > 0;) {
			stack.push_back(Pending {.node = node.children[i], .world = world, .name = name, .hidden = hidden});
		}
	}
	return out;
}

auto buildVoxVolume(const VoxModel& model, BrickPool& pool) -> std::optional<Volume> {
	ZoneScoped;

	const glm::uvec3 bricks = (model.dims + (k_brick_dim - 1u)) / k_brick_dim;
	Volume volume(pool, glm::max(bricks, glm::uvec3(1)));
	for (const VoxVoxel& voxel : model.voxels) {
		const glm::ivec3 at(voxel.x, voxel.y, voxel.z);
		volume.setVoxel(at, voxel.palette_index);
		if (volume.materialAt(at) != voxel.palette_index) {
			return std::nullopt;
		}
	}
	return {std::move(volume)};
}

namespace {

class VoxReader {
public:
	explicit VoxReader(std::span<const u8> data) : m_data(data) { }

	[[nodiscard]]
	auto remaining() const -> usize {
		return m_data.size() - m_offset;
	}

	[[nodiscard]]
	auto offset() const -> usize {
		return m_offset;
	}

	void seek(usize offset) { m_offset = offset; }

	void skip(usize bytes) {
		require(bytes);
		m_offset += bytes;
	}

	[[nodiscard]]
	auto readU8() -> u8 {
		require(1);
		return m_data[m_offset++];
	}

	[[nodiscard]]
	auto readI32() -> i32 {
		require(4);
		i32 value = 0;
		std::memcpy(&value, m_data.data() + m_offset, 4);
		m_offset += 4;
		return value;
	}

	[[nodiscard]]
	auto tag() -> std::array<char, 4> {
		require(4);
		std::array<char, 4> out {};
		std::memcpy(out.data(), m_data.data() + m_offset, 4);
		m_offset += 4;
		return out;
	}

	[[nodiscard]]
	auto string() -> std::string {
		const i32 length = readI32();
		if (length < 0) {
			throw std::runtime_error(".vox: a string of negative length");
		}
		require(static_cast<usize>(length));
		std::string out(reinterpret_cast<const char*>(m_data.data() + m_offset), static_cast<usize>(length));
		m_offset += static_cast<usize>(length);
		return out;
	}

	[[nodiscard]]
	auto dict() -> std::unordered_map<std::string, std::string> {
		const i32 count = readI32();
		if (count < 0) {
			throw std::runtime_error(".vox: a dictionary of negative size");
		}

		std::unordered_map<std::string, std::string> out;
		for (i32 i = 0; i < count; ++i) {
			std::string key = string();
			out.insert_or_assign(std::move(key), string());
		}
		return out;
	}

private:
	void require(usize bytes) const {
		if (remaining() < bytes) {
			throw std::runtime_error(".vox: truncated - a chunk claims more data than the file holds");
		}
	}

	std::span<const u8> m_data;
	usize m_offset = 0;
};

using VoxDict = std::unordered_map<std::string, std::string>;

[[nodiscard]]
auto voxDictInt(const VoxDict& dict, const std::string& key, i32 fallback) -> i32 {
	const auto found = dict.find(key);
	if (found == dict.end()) {
		return fallback;
	}
	try {
		return std::stoi(found->second);
	} catch (const std::exception&) { return fallback; }
}

[[nodiscard]]
auto voxDictFloat(const VoxDict& dict, const std::string& key, f32 fallback) -> f32 {
	const auto found = dict.find(key);
	if (found == dict.end()) {
		return fallback;
	}
	try {
		return std::stof(found->second);
	} catch (const std::exception&) { return fallback; }
}

[[nodiscard]]
auto voxDictTranslation(const VoxDict& dict) -> glm::ivec3 {
	const auto found = dict.find("_t");
	if (found == dict.end()) {
		return glm::ivec3(0);
	}

	glm::ivec3 out(0);
	usize cursor = 0;
	for (int axis = 0; axis < 3; ++axis) {
		while (cursor < found->second.size() && found->second[cursor] == ' ') {
			++cursor;
		}
		if (cursor >= found->second.size()) {
			return out;
		}

		usize consumed = 0;
		try {
			out[axis] = std::stoi(found->second.substr(cursor), &consumed);
		} catch (const std::exception&) { return out; }
		cursor += consumed;
	}
	return out;
}

[[nodiscard]]
auto voxByteFromUnit(f32 value) -> u8 {
	return static_cast<u8>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
}

struct VoxMaterial {
	f32 roughness = 1.0f;
	f32 metallic = 0.0f;
	f32 reflectivity = 0.0f;
	f32 emission = 0.0f;
	f32 opacity = 1.0f;
	f32 ior = 0.0f;
	bool transparent = false;
};

}

auto importVox(std::span<const u8> data) -> VoxScene {
	ZoneScoped;

	VoxReader reader(data);
	if (reader.remaining() < 8) {
		throw std::runtime_error(".vox: too short to be a .vox file");
	}

	const std::array<char, 4> magic = reader.tag();
	if (std::memcmp(magic.data(), "VOX ", 4) != 0) {
		throw std::runtime_error(".vox: not a .vox file");
	}
	const i32 version = reader.readI32();
	if (version != 150 && version != 200) {
		throw std::runtime_error(".vox: version " + std::to_string(version) + " is not supported (this build reads 150 and 200)");
	}

	const std::array<char, 4> main = reader.tag();
	if (std::memcmp(main.data(), "MAIN", 4) != 0) {
		throw std::runtime_error(".vox: the first chunk must be MAIN");
	}
	const i32 main_content = reader.readI32();
	const i32 main_children = reader.readI32();
	if (main_content < 0 || main_children < 0) {
		throw std::runtime_error(".vox: MAIN declares a negative size");
	}
	reader.skip(static_cast<usize>(main_content));

	VoxScene scene;
	bool has_rgba = false;
	std::array<u8, 256> imap {};
	bool has_imap = false;
	std::unordered_map<u32, VoxMaterial> materials;

	struct RawNode {
		VoxNode node;
		std::vector<i32> child_ids;
		bool is_child = false;
	};

	std::unordered_map<i32, RawNode> raw_nodes;
	std::vector<i32> node_order;

	const auto raw_node_for = [&raw_nodes, &node_order](i32 id) -> RawNode& {
		if (!raw_nodes.contains(id)) {
			node_order.push_back(id);
		}
		return raw_nodes[id];
	};

	const usize end = reader.offset() + static_cast<usize>(main_children);
	if (end > data.size()) {
		throw std::runtime_error(".vox: MAIN claims more children than the file holds");
	}

	while (reader.offset() < end) {
		const std::array<char, 4> id = reader.tag();
		const i32 content = reader.readI32();
		const i32 children = reader.readI32();
		if (content < 0 || children < 0) {
			throw std::runtime_error(".vox: a chunk declares a negative size");
		}
		const usize after = reader.offset() + static_cast<usize>(content) + static_cast<usize>(children);
		if (after > end) {
			throw std::runtime_error(".vox: a chunk runs past the end of MAIN");
		}

		const auto is = [&id](const char* name) { return std::memcmp(id.data(), name, 4) == 0; };

		if (is("SIZE")) {
			const i32 x = reader.readI32();
			const i32 y = reader.readI32();
			const i32 z = reader.readI32();
			if (x <= 0 || y <= 0 || z <= 0 || std::cmp_greater(x, k_vox_max_dim) || std::cmp_greater(y, k_vox_max_dim) ||
			    std::cmp_greater(z, k_vox_max_dim)) {
				throw std::runtime_error(
				    ".vox: a model is " + std::to_string(x) + "x" + std::to_string(y) + "x" + std::to_string(z) +
				    ", outside MagicaVoxel's own 1 to 256 per axis"
				);
			}
			scene.models.push_back(VoxModel {.dims = glm::uvec3(x, y, z)});
		} else if (is("XYZI")) {
			if (scene.models.empty()) {
				throw std::runtime_error(".vox: an XYZI chunk with no SIZE before it");
			}
			VoxModel& model = scene.models.back();
			if (!model.voxels.empty()) {
				throw std::runtime_error(".vox: two XYZI chunks for one SIZE");
			}

			const i32 count = reader.readI32();
			if (count < 0) {
				throw std::runtime_error(".vox: a negative voxel count");
			}
			model.voxels.reserve(static_cast<usize>(count));
			for (i32 i = 0; i < count; ++i) {
				VoxVoxel voxel;
				voxel.x = reader.readU8();
				voxel.y = reader.readU8();
				voxel.z = reader.readU8();
				voxel.palette_index = reader.readU8();
				if (voxel.x >= model.dims.x || voxel.y >= model.dims.y || voxel.z >= model.dims.z) {
					throw std::runtime_error(".vox: a voxel lies outside the model its SIZE declared");
				}
				if (voxel.palette_index == voxel::k_empty_palette_index) {
					continue;
				}
				model.voxels.push_back(voxel);
			}
		} else if (is("RGBA")) {
			// entry i is palette index i plus one
			for (u32 i = 0; i < k_palette_size; ++i) {
				const u8 r = reader.readU8();
				const u8 g = reader.readU8();
				const u8 b = reader.readU8();
				const u8 a = reader.readU8();
				if (i + 1 >= k_palette_size) {
					continue;
				}

				PaletteEntry& entry = scene.palette.entries[i + 1];
				entry.albedo_r = r;
				entry.albedo_g = g;
				entry.albedo_b = b;
				if (a < 255) {
					entry.alpha = a;
				}
			}
			has_rgba = true;
		} else if (is("IMAP")) {
			for (u8& value : imap) {
				value = reader.readU8();
			}
			has_imap = true;
		} else if (is("MATL")) {
			const i32 index = reader.readI32();
			const VoxDict attributes = reader.dict();
			if (index < 1 || std::cmp_greater_equal(index, k_palette_size)) {
				scene.warnings.emplace_back("a MATL chunk names palette index " + std::to_string(index) + ", which cannot exist");
			} else {
				const auto found_type = attributes.find("_type");
				const std::string type = found_type != attributes.end() ? found_type->second : "_diffuse";

				VoxMaterial material;
				if (type == "_metal" || type == "_blend") {
					material.roughness = voxDictFloat(attributes, "_rough", 1.0f);
					material.metallic = voxDictInt(attributes, "_plastic", 0) != 0 ? 0.0f : voxDictFloat(attributes, "_metal", 0.0f);
					material.reflectivity = 1.0f;
				} else if (type == "_glass") {
					material.roughness = voxDictFloat(attributes, "_rough", 1.0f);
					material.reflectivity = 1.0f;
				}
				// _flux multiplies the emission by 2^flux
				material.emission = voxDictFloat(attributes, "_emit", 0.0f) * std::pow(2.0f, voxDictFloat(attributes, "_flux", 0.0f));
				// _trans is the 0.99 transparency slider and _alpha what older files wrote
				if (attributes.contains("_trans")) {
					material.opacity = 1.0f - voxDictFloat(attributes, "_trans", 0.0f);
				} else {
					material.opacity = voxDictFloat(attributes, "_alpha", 1.0f);
				}
				material.transparent = type == "_glass" || material.opacity < 1.0f;
				// _ri is the index itself and _ior what older files wrote as the index minus one
				if (attributes.contains("_ri")) {
					material.ior = voxDictFloat(attributes, "_ri", 0.0f);
				} else if (attributes.contains("_ior")) {
					material.ior = 1.0f + voxDictFloat(attributes, "_ior", 0.0f);
				}
				materials.insert_or_assign(static_cast<u32>(index), material);
			}
		} else if (is("nTRN")) {
			const i32 node_id = reader.readI32();
			const VoxDict attributes = reader.dict();
			const i32 child_id = reader.readI32();
			(void)reader.readI32();    // reserved -1
			(void)reader.readI32();    // layer
			const i32 frames = reader.readI32();
			if (frames < 1) {
				throw std::runtime_error(".vox: an nTRN chunk with no frames");
			}

			RawNode& raw = raw_node_for(node_id);
			const auto name = attributes.find("_name");
			if (name != attributes.end()) {
				raw.node.name = name->second;
			}
			raw.node.hidden = voxDictInt(attributes, "_hidden", 0) != 0;

			for (i32 i = 0; i < frames; ++i) {
				const VoxDict frame = reader.dict();
				if (i != 0) {
					continue;
				}

				raw.node.local.translation = voxDictTranslation(frame);
				const auto rotation = frame.find("_r");
				if (rotation != frame.end()) {
					const std::optional<LatticeOrientation> decoded = voxOrientationFromByte(static_cast<u8>(voxDictInt(frame, "_r", 0)));
					if (decoded.has_value()) {
						raw.node.local.orientation = *decoded;
					} else {
						scene.warnings.push_back(
						    "node " + std::to_string(node_id) + " carries rotation byte " + rotation->second +
						    ", which is not one of the 48 lattice orientations; placed unrotated"
						);
					}
				}
			}
			if (frames > 1) {
				scene.warnings.push_back(
				    "node " + std::to_string(node_id) + " has " + std::to_string(frames) + " transform frames; only the first is imported"
				);
			}

			raw.child_ids.push_back(child_id);
			raw_node_for(child_id).is_child = true;
		} else if (is("nGRP")) {
			const i32 node_id = reader.readI32();
			(void)reader.dict();
			const i32 count = reader.readI32();
			if (count < 0) {
				throw std::runtime_error(".vox: an nGRP chunk with a negative child count");
			}

			RawNode& raw = raw_node_for(node_id);
			for (i32 i = 0; i < count; ++i) {
				const i32 child_id = reader.readI32();
				raw.child_ids.push_back(child_id);
				raw_node_for(child_id).is_child = true;
			}
		} else if (is("nSHP")) {
			const i32 node_id = reader.readI32();
			(void)reader.dict();
			const i32 count = reader.readI32();
			// we should suppport files without models so we can get the palette from it -x
			// if (count < 1) {
			//	throw std::runtime_error(".vox: an nSHP chunk with no models");
			//}

			RawNode& raw = raw_node_for(node_id);
			for (i32 i = 0; i < count; ++i) {
				const i32 model_id = reader.readI32();
				(void)reader.dict();
				if (model_id < 0 || std::cmp_greater_equal(model_id, scene.models.size())) {
					throw std::runtime_error(
					    ".vox: a shape references model " + std::to_string(model_id) + ", which the file does not hold"
					);
				}
				if (i == 0) {
					raw.node.model = static_cast<u32>(model_id);
				}
			}
			if (count > 1) {
				scene.warnings.push_back(
				    "node " + std::to_string(node_id) + " holds " + std::to_string(count) + " model frames; only the first is imported"
				);
			}
		} else if (is("PACK") || is("LAYR") || is("rOBJ") || is("rCAM") || is("NOTE")) {
		} else {
			scene.warnings.push_back(
			    "unknown chunk '" + std::string(id.data(), 4) + "' skipped, which is how a newer MagicaVoxel adds things"
			);
		}

		reader.seek(after);
	}

	for (const VoxModel& model : scene.models) {
		if (model.voxels.empty()) {
			scene.warnings.emplace_back("a model holds no voxels");
		}
	}

	if (!has_rgba) {
		for (u32 i = 1; i < k_palette_size; ++i) {
			scene.palette.entries[i].albedo_r = 200;
			scene.palette.entries[i].albedo_g = 200;
			scene.palette.entries[i].albedo_b = 200;
		}
		scene.warnings.emplace_back("the file carries no RGBA palette chunk; every entry imported as light grey");
	}

	// max_emissive must be known before writing emissive bytes
	f32 brightest = 0.0f;
	for (const auto& [index, material] : materials) {
		brightest = std::max(brightest, material.emission);
	}
	scene.palette.max_emissive = brightest > 0.0f ? brightest : 1.0f;

	std::array<bool, k_palette_size> empty {};
	for (u32 i = 1; i < k_palette_size; ++i) {
		const PaletteEntry& entry = scene.palette.entries[i];
		empty[i] = has_rgba && entry.albedo_r == 0 && entry.albedo_g == 0 && entry.albedo_b == 0;
	}

	for (u32 i = 1; i < k_palette_size; ++i) {
		if (!empty[i]) {
			scene.palette.entries[i].roughness = voxByteFromUnit(VoxMaterial {}.roughness);
		}
	}

	for (const auto& [index, material] : materials) {
		if (empty[index]) {
			continue;
		}
		PaletteEntry& entry = scene.palette.entries[index];
		entry.roughness = voxByteFromUnit(material.roughness);
		entry.metallic = voxByteFromUnit(material.metallic);
		entry.reflectivity = voxByteFromUnit(material.reflectivity);
		entry.emissive = voxByteFromUnit(material.emission / scene.palette.max_emissive);
		if (material.transparent) {
			entry.alpha = std::min(entry.alpha, voxByteFromUnit(material.opacity));
		}
		if (material.ior > 1.0f) {
			entry.ior = voxel::iorByte(material.ior);
		}
	}

	for (u32 i = 1; i < k_palette_size; ++i) {
		if (empty[i]) {
			scene.palette.entries[i] = PaletteEntry {};
		}
	}

	std::array<u8, 256> id_of_internal {};
	for (u32 i = 0; i < 256; ++i) {
		id_of_internal[i] = static_cast<u8>(i);
	}
	if (has_imap) {
		std::array<bool, 256> seen {};
		bool is_permutation = true;
		for (u8 value : imap) {
			is_permutation = is_permutation && !seen[value];
			seen[value] = true;
		}

		if (is_permutation) {
			for (u32 slot = 0; slot < 256; ++slot) {
				id_of_internal[imap[slot]] = static_cast<u8>((slot + 1) & 255u);
			}
		} else {
			scene.warnings.emplace_back("the IMAP chunk is not a permutation of 0..255; the palette order was left as stored");
		}
	}

	if (has_imap) {
		const auto internal_entries = scene.palette.entries;
		for (u32 i = 1; i < k_palette_size; ++i) {
			scene.palette.entries[i] = PaletteEntry {};
		}
		for (u32 i = 1; i < k_palette_size; ++i) {
			scene.palette.entries[id_of_internal[i]] = internal_entries[i];
		}
		for (VoxModel& model : scene.models) {
			for (VoxVoxel& voxel : model.voxels) {
				voxel.palette_index = id_of_internal[voxel.palette_index];
			}
		}
	}

	if (!node_order.empty()) {
		std::vector<i32> roots;
		for (i32 id : node_order) {
			if (!raw_nodes[id].is_child) {
				roots.push_back(id);
			}
		}
		if (roots.size() != 1) {
			throw std::runtime_error(".vox: its scene graph has " + std::to_string(roots.size()) + " roots; it must have exactly one");
		}

		std::unordered_map<i32, u32> remap;
		remap.insert_or_assign(roots[0], 0u);
		scene.nodes.emplace_back();
		for (i32 id : node_order) {
			if (!remap.contains(id)) {
				remap.insert_or_assign(id, static_cast<u32>(scene.nodes.size()));
				scene.nodes.emplace_back();
			}
		}

		for (const auto& [id, raw] : raw_nodes) {
			VoxNode& node = scene.nodes[remap.at(id)];
			node = raw.node;
			node.children.reserve(raw.child_ids.size());
			for (i32 child_id : raw.child_ids) {
				const auto found = remap.find(child_id);
				if (found == remap.end()) {
					throw std::runtime_error(
					    ".vox: node " + std::to_string(id) + " references node " + std::to_string(child_id) +
					    ", which the file does not hold"
					);
				}
				node.children.push_back(found->second);
			}
		}
	}

	return scene;
}

}
