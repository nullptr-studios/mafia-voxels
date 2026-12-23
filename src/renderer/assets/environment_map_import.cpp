#include "renderer/assets/environment_map.hpp"

#include <toast/assets/assets.hpp>

namespace renderer {

auto EnvironmentMap::import(assets::ImportContext& ctx, const ImportSettings& settings) -> assets::ImportResult {
	ctx.report(0.0F, "Importing environment map...");

	std::error_code ec;
	std::filesystem::create_directories(ctx.dest_dir, ec);
	const auto dest = ctx.dest_dir / ctx.source.filename();
	std::filesystem::copy_file(
	    ctx.source,
	    dest,
	    settings.overwrite ? std::filesystem::copy_options::overwrite_existing : std::filesystem::copy_options::skip_existing,
	    ec
	);
	if (ec) {
		return assets::ImportResult::failure("cannot copy " + ctx.source.string() + ": " + ec.message());
	}

	ctx.wrote(dest, "environment_map");
	ctx.report(1.0F, "Done");
	return assets::ImportResult::success();
}

}
