/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#ifndef FILE_SNAPSHOT_H
#define FILE_SNAPSHOT_H

#include <cstdint>
#include <filesystem>
#include <string>

namespace NSSystem
{
	// The document's file as we opened or last saved it, to notice before the
	// next save that another program changed it (Euro-Office/DesktopEditors#425).
	class CFileSnapshot
	{
	private:
		struct CState
		{
			std::uintmax_t m_nSize = 0;
			std::filesystem::file_time_type m_oTime;
		};

		std::wstring m_sFile;
		CState m_oState;
		std::string m_sHash;

	public:
		// Call it before reading the content for SetHash: a change in between is
		// then noticed, while the other way around it would be overwritten.
		void Take(const std::wstring& sFile);
		void SetHash(const std::string& sHash);

		// After saving: the file with the size and hash of oSaved, what we wrote to
		// it. If another program changed it since, the size on disk isn't ours.
		void TakeSaved(const std::wstring& sFile, const CFileSnapshot& oSaved);

		// False also for a file that is gone (saving creates it again) and for one
		// the snapshot isn't of.
		// shortcut: other content with the same size and time isn't noticed, compare
		// the hash every time if that turns out to happen
		bool IsChanged(const std::wstring& sFile);

		// SHA-256 of the content; empty for an empty file and for one we can't read
		static std::string GetHash(const std::wstring& sFile);

	private:
		static bool GetState(const std::wstring& sFile, CState& oState);
	};
}

#endif // FILE_SNAPSHOT_H
