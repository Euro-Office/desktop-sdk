/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include "cefprofilemigration.h"

#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

namespace
{
	// Profile data the old layout kept in the cache path that is worth
	// keeping. Caches (Cache, Code Cache, GPUCache, ...) are left behind,
	// Chromium rebuilds them.
	const wchar_t* const kProfileEntries[] = {
		L"Local Storage",
		L"Session Storage",
		L"IndexedDB",
		L"databases",
		L"WebStorage",
		L"Service Worker",
		L"File System",
		L"Cookies",
		L"Cookies-journal",
		L"Network Persistent State",
		L"TransportSecurity",
		L"Network", // Windows keeps the cookies here

	};
}

namespace NSCefProfileMigration
{
	int MigrateLegacyProfile(const std::wstring& rootCachePath)
	{
		if (rootCachePath.empty())
			return 0;

		std::error_code ec;
		const fs::path root(rootCachePath);
		const fs::path profile = root / L"Default";
		// Renamed to "Default" at the end, so an interrupted run is resumed.
		const fs::path staging = root / L"Default.migrating";

		if (fs::exists(profile, ec) || ec)
			return 0;

		const bool resuming = fs::exists(staging, ec);
		if (ec)
			return 0;
		if (!resuming)
		{
			// Nothing of the old layout: a fresh install, let Chromium create it.
			if (!fs::exists(root / L"Local Storage", ec) && !fs::exists(root / L"Cookies", ec) &&
				!fs::exists(root / L"Network", ec))
				return 0;

			if (!fs::create_directories(staging, ec) || ec)
				return 0;
#ifndef _WIN32
			fs::permissions(staging, fs::perms::owner_all, ec);
#endif
		}

		int moved = 0;
		for (const wchar_t* name : kProfileEntries)
		{
			const fs::path from = root / name;
			if (!fs::exists(from, ec))
				continue;
			// Same directory, so a rename: cheap, and atomic per entry.
			fs::rename(from, staging / name, ec);
			if (!ec)
				++moved;
		}

		// Even if an entry failed, else Chromium would create an empty "Default".
		fs::rename(staging, profile, ec);
		return moved;
	}
}
