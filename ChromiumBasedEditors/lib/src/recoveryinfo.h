/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#ifndef APPLICATION_RECOVERY_INFO_H
#define APPLICATION_RECOVERY_INFO_H

#include <cstdint>
#include <string>

// The asc_name.info file of a recovery folder (data/recover/DE_xxxxxx): which
// document the folder belongs to. Besides the format and the file name it
// records the original file's path, size and modification time, so that
// opening that file again can find the folder and tell whether the file has
// changed on disk since Euro-Office last opened or saved it.
//
// Folders written by older versions have no path, size or time; they keep
// working as entries of the "Recover files" list only.

namespace NSRecoveryInfo
{
	struct CFileStamp
	{
		bool exists = false;
		int64_t size = 0;
		int64_t mtime = 0; // std::filesystem::file_time_type ticks
	};

	struct CNameInfo
	{
		int type = 0;
		std::wstring name;         // file name inside the recovery folder
		std::wstring originalPath; // canonical, '/' separators; empty if not recorded
		CFileStamp original;       // the original file when last opened or saved
	};

	// Absolute path with '/' separators, "." and ".." removed and symlinks
	// resolved as far as the path exists. Empty for an empty path.
	std::wstring CanonicalPath(const std::wstring& path);

	// Whether two canonical paths name the same file (case-insensitive on Windows).
	bool SamePath(const std::wstring& a, const std::wstring& b);

	CFileStamp Stamp(const std::wstring& path);

	// Writes recoveryDir/asc_name.info. originalPath may be empty (a new
	// document that was never saved); then only type and name are written.
	bool Write(const std::wstring& recoveryDir, int type, const std::wstring& name, const std::wstring& originalPath);

	bool Read(const std::wstring& recoveryDir, CNameInfo& info);

	// Whether the original file differs from what was recorded: missing, or a
	// different size or modification time. False if no path was recorded.
	bool ChangedOnDisk(const CNameInfo& info);
}

#endif // APPLICATION_RECOVERY_INFO_H
