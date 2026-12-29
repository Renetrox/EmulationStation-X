#pragma once

#include "utils/FileSystemUtil.h"
#include <string>

namespace ScraperStorage
{
	// Match Skyscraper's EmulationStation output directories. Its <image>
	// points into screenshots even when the configured artwork is a mix.
	inline std::string mediaFolder(const std::string& field)
	{
		if (field == "image" || field == "screenshot") return "screenshots";
		if (field == "boxart" || field == "cover" || field == "thumbnail") return "covers";
		if (field == "marquee") return "marquees";
		if (field == "wheel") return "wheels";
		if (field == "video") return "videos";
		if (field == "texture") return "textures";
		if (field == "fanart") return "fanart";
		if (field == "manual") return "manuals";
		if (field == "boxback") return "backcovers";
		return "";
	}

	inline std::string mediaPath(const std::string& home, const std::string& romRoot,
		const std::string& system, const std::string& gamePath,
		const std::string& field, const std::string& extension, bool portable)
	{
		using namespace Utils::FileSystem;
		const std::string stem = getStem(gamePath);
		if (!portable)
			return home + "/.emulationstation/downloaded_images/" + system + "/" + stem + "-" + field + extension;

		const std::string root = getGenericPath(romRoot);
		const std::string game = getGenericPath(gamePath);
		const std::string folder = mediaFolder(field);
		const std::string prefix = root == "/" ? root : root + "/";
		if (root.empty() || folder.empty() || stem.empty() || stem == "." || stem == ".." ||
			game.compare(0, prefix.size(), prefix) != 0)
			return "";

		// Keep nested ROMs separated. Do not follow a relative path that
		// could escape the system's media directory.
		const std::string relative = game.substr(prefix.size());
		for (const auto& segment : getPathList(relative))
			if (segment == "." || segment == "..") return "";

		const auto slash = relative.find_last_of('/');
		const std::string subdirectory = slash == std::string::npos ? "" : relative.substr(0, slash + 1);
		return prefix + "media/" + folder + "/" + subdirectory + stem + extension;
	}

	// Skyscraper normally generates PNG while the native provider may
	// return JPEG, so reuse either format when overwrite is disabled.
	inline std::string existingMedia(const std::string& path, const std::string& field)
	{
		using namespace Utils::FileSystem;
		if (isRegularFile(path)) return path;
		const std::string base = getParent(path) + "/" + getStem(path);
		const char* imageExts[] = { ".png", ".jpg", ".jpeg", ".webp" };
		const char* videoExts[] = { ".mp4", ".mkv", ".avi", ".webm" };
		if (field == "video")
		{
			for (auto ext : videoExts)
				if (isRegularFile(base + ext)) return base + ext;
		}
		else
		{
			for (auto ext : imageExts)
				if (isRegularFile(base + ext)) return base + ext;
		}
		return "";
	}

}
