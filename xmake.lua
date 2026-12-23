--[[
 * @file xmake.lua
 * @author Xein
 * @date 12 Dec 2026
]]

set_project("mafia-voxels")
set_xmakever("3.0.0")
add_rules("mode.debug", "mode.releasedbg", "mode.release")

includes(path.join(os.getenv("TOAST_SDK"), "xmake"))

add_requires("vulkan-loader", "vulkan-headers", "vulkan-memory-allocator", "vulkan-memory-allocator-hpp")
add_requires("slang", { system = false }) -- slang is another thing on linux, skip system
add_requires("ktx", "stb", "tinygltf")
add_requires("imgui v1.92.9+b-docking", { configs = { vulkan = true } })

-- dlss for antialiasing
option("dlss", { default = true, showmenu = true, description = "Build with Nvidia DLSS" })

-- ffmpeg for videos on materials
option("video", { default = true, showmenu = true, description = "Play videos on materials" })
if has_config("video") then
	add_requires("ffmpeg")
end

-- the editor sdk turns on the voxel tools and the editor viewport
option("editor", { default = true, showmenu = true, description = "Build the editor tools when the editor SDK is found" })
local editor_include = has_config("editor") and toast_editor_include() or nil
if editor_include then
	add_requires("protobuf-cpp", { configs = { cxxflags = "/DTOAST_PROTOBUF_CXX20" } })
	add_requireconfs("protobuf-cpp.abseil", { configs = { cxx_standard = "20" } })
end

target("voxel", function ()
	add_rules("toast.extension")
	add_files("src/**.cpp")
	add_files("src/renderer/core/vma.cpp", "src/renderer/assets/stb_impl.cpp", "src/renderer/assets/gltf_importer.cpp", { pcxxheader = false })
	set_pcxxheader("src/renderer/pch.h")
	add_packages("vulkan-loader", "vulkan-headers", "vulkan-memory-allocator", "vulkan-memory-allocator-hpp", "slang", "ktx", "stb", "tinygltf", "imgui")
	add_includedirs("external/inc")
	if is_mode("debug", "releasedbg") then
		add_defines("TOAST_DEV_TOOLS")
	end
	if is_plat("windows") then
		add_syslinks("d3d11", "dxgi")
	end
	if has_config("dlss") then
		add_defines("TOAST_DLSS")
		local dlss_lib_dir = path.join("external", "lib", is_plat("windows") and "windows" or "linux", "x86_64", "release")
		add_linkdirs(dlss_lib_dir)
		-- always the release lib
		-- the engine links the release crt in every mode and nvsdk_ngx_d_dbg.lib is built against MDd
		if is_plat("windows") then
			add_links("nvsdk_ngx_d")
		else
			add_links("nvsdk_ngx")
			add_syslinks("dl", "stdc++")
		end
		-- ngx looks for the runtime next to the extension
		add_toast_bin_files(path.join(dlss_lib_dir, is_plat("windows") and "*.dll" or "*.so.*"))
	end
	if has_config("video") then
		add_defines("RENDERER_VIDEO")
		add_packages("ffmpeg")
	else
		remove_files("src/renderer/resources/video_decoder.cpp")
	end
	if editor_include then
		add_rules("protobuf.cpp")
		add_files("protos/voxel_editor_events.proto", "protos/render_events.proto")
		add_packages("protobuf-cpp")
		add_includedirs(editor_include)
	else
		add_defines("VOXEL_NO_EDITOR")
		remove_files("src/voxel/editor/**.cpp", "src/renderer/editor_viewport.cpp", "src/renderer/editor_render_events.cpp")
	end
end)

-- builds the public headers alone so a missing include in them shows up
target("renderer-consumer", function ()
	add_rules("toast.sdk")
	set_kind("object")
	set_default(false)
	set_group("tests")
	add_files("tests/consumer/consumer.cpp")
	add_packages("vulkan-headers", "vulkan-memory-allocator")
	add_includedirs("include")
	add_defines("VOXEL_API=")
end)
