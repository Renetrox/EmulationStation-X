#pragma once

#include "MetaData.h"
#include "utils/FileSystemUtil.h"
#include <pugixml.hpp>
#include <chrono>
#include <cstdio>
#include <string>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace GamelistStorage
{
	// Preserve metadata outside ES-X's editable schema, e.g. Skyscraper's
	// fanart/manual tags, and attributes on existing game nodes.
	inline void updateEntry(pugi::xml_node node, const MetaDataList& metadata,
		const std::string& gamePath, const std::string& romRoot)
	{
		for (const auto& decl : metadata.getMDD())
			while (node.remove_child(decl.key.c_str())) {}
		metadata.appendToXML(node, true, romRoot);
		node.child("path").text().set(Utils::FileSystem::createRelativePath(
			gamePath, romRoot, false, true).c_str());
	}

	// Write beside the destination and replace it only after serialization
	// succeeds. An interrupted or failed write cannot truncate the old XML.
	inline bool savePortable(const pugi::xml_document& doc, const std::string& path)
	{
		using namespace Utils::FileSystem;
		// Do not silently replace an existing user-managed symlink.
		if (isSymlink(path)) return false;
		const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
		const std::string temp = path + ".esx-tmp-" + std::to_string(stamp);
		if (isSymlink(temp) || isRegularFile(temp) || isDirectory(temp)) return false;

		bool saved = doc.save_file(temp.c_str());
		if (saved)
		{
#if defined(_WIN32)
			saved = MoveFileExA(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
			saved = std::rename(temp.c_str(), path.c_str()) == 0;
#endif
		}
		if (!saved) std::remove(temp.c_str());
		return saved;
	}
}
