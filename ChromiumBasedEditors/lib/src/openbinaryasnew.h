/*
 * SPDX-FileCopyrightText: Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#ifndef OPEN_BINARY_AS_NEW_H
#define OPEN_BINARY_AS_NEW_H

#include <string>
#include <vector>

#include "../../../../core/DesktopEditor/common/File.h"
#include "../../../../core/DesktopEditor/common/Directory.h"

// AscDesktopEditor.OpenBinaryAsNewFile/OpenWorkbook open an editor binary in a new
// tab: the renderer writes it to the document's folder (WriteBinary), and the browser
// copies that folder for the new tab and puts the binary in it (InstallBinary, from
// CCefViewEditor::OpenCopyAsRecoverFile). Kept free of CEF headers so it can be
// tested alone.
namespace NSOpenBinaryAsNew
{
	const std::wstring c_sUrlPrefix = L"ascdesktop://open_binary_as_new/";

	// Encrypted documents set their folder with SetCryptDocumentFolder; local
	// documents only report it through LocalFileRecoverFolder.
	inline std::wstring GetDocumentFolder(const std::wstring& sCryptFolder, const std::wstring& sLocalFolder)
	{
		return sCryptFolder.empty() ? sLocalFolder : sCryptFolder;
	}

	// Binaries waiting for their tab
	inline std::wstring GetBinariesFolder(const std::wstring& sFolder)
	{
		return sFolder + L"/openasnew";
	}

	inline std::wstring GetBinaryPath(const std::wstring& sFolder, int nBinary)
	{
		return GetBinariesFolder(sFolder) + L"/" + std::to_wstring(nBinary) + L".bin";
	}

	inline long GetSize(const std::wstring& sFile)
	{
		NSFile::CFileBinary oFile;
		return oFile.OpenFile(sFile) ? oFile.GetFileSize() : 0;
	}

	// Return whether it's gone, e.g. a file in use can't be removed on Windows
	inline bool RemoveFile(const std::wstring& sFile)
	{
		if (NSFile::CFileBinary::Exists(sFile))
			NSFile::CFileBinary::Remove(sFile);
		return !NSFile::CFileBinary::Exists(sFile);
	}

	inline bool RemoveFolder(const std::wstring& sFolder)
	{
		if (NSDirectory::Exists(sFolder))
			NSDirectory::DeleteDirectory(sFolder);
		return !NSDirectory::Exists(sFolder);
	}

	// Creates the folder sFolder, with a number after its name if that name is taken:
	// GetTempFileName only looks for files, so on Windows it can return the name of
	// another document's recovery folder. Returns an empty string on failure.
	inline std::wstring CreateNewFolder(const std::wstring& sFolder)
	{
		if (sFolder.empty())
			return L"";

		std::wstring sNewFolder = sFolder;
		for (int i = 1; NSDirectory::Exists(sNewFolder) || NSFile::CFileBinary::Exists(sNewFolder); ++i)
			sNewFolder = sFolder + L"_" + std::to_wstring(i);

		return NSDirectory::CreateDirectory(sNewFolder) ? sNewFolder : L"";
	}

	// Returns the number of the written binary, or 0 if it couldn't be written. Each
	// call gets its own file, since the tab of an earlier call may not have read its
	// binary yet.
	inline int WriteBinary(const std::wstring& sFolder, const std::string& sBase64)
	{
		if (sFolder.empty())
			return 0;

		BYTE* pData = NULL;
		int nLen = 0;
		if (!NSFile::CBase64Converter::Decode(sBase64.c_str(), (int)sBase64.length(), pData, nLen))
			return 0;

		static int nLastBinary = 0;
		std::wstring sFile;
		if (nLen > 0 && NSDirectory::CreateDirectory(GetBinariesFolder(sFolder)))
		{
			do
			{
				sFile = GetBinaryPath(sFolder, ++nLastBinary);
			}
			while (NSFile::CFileBinary::Exists(sFile));

			NSFile::CFileBinary oFile;
			if (oFile.CreateFileW(sFile))
			{
				oFile.WriteFile(pData, (DWORD)nLen);
				oFile.CloseFile();
			}
		}
		RELEASEARRAYOBJECTS(pData);

		if (sFile.empty())
			return 0;

		// WriteFile doesn't report a full disk
		if (GetSize(sFile) != nLen)
		{
			RemoveFile(sFile);
			return 0;
		}
		return nLastBinary;
	}

	// Makes sNewFolder, a copy of the document's folder sFolder, the folder of a
	// document with the binary as its content. If that fails sNewFolder becomes an empty
	// folder, or an empty string if there is none, so that the tab can't open the whole
	// source document.
	inline bool InstallBinary(const std::wstring& sFolder, std::wstring& sNewFolder, int nBinary)
	{
		const std::wstring sEditorBin = sNewFolder + L"/Editor.bin";
		RemoveFile(sNewFolder + L"/EditorForCompare.bin");
		RemoveFolder(sNewFolder + L"/openaslocal");
		RemoveFolder(GetBinariesFolder(sNewFolder));

		// The source's content and its unsaved changes, which the binary already has if
		// they concern it. The editor would use either if it was still there.
		const bool bIsRemovedBin = RemoveFile(sEditorBin);
		const bool bIsRemovedChanges = RemoveFolder(sNewFolder + L"/changes");

		const std::wstring sFile = GetBinaryPath(sFolder, nBinary);
		const long nSize = GetSize(sFile);
		if (bIsRemovedBin && bIsRemovedChanges && nSize > 0)
			NSFile::CFileBinary::Copy(sFile, sEditorBin);
		RemoveFile(sFile);

		if (bIsRemovedBin && bIsRemovedChanges && nSize > 0 && GetSize(sEditorBin) == nSize)
			return true;

		// Another folder if something in this one can't be removed
		RemoveFolder(sNewFolder);
		sNewFolder = CreateNewFolder(sNewFolder);
		return false;
	}

	// nTab has to differ per call: desktop-apps brings an open tab with the same url to
	// the front instead of opening a new one.
	inline std::wstring GetUrl(int nParentId, int nTab, int nBinary)
	{
		return c_sUrlPrefix + std::to_wstring(nParentId) + L"/" + std::to_wstring(nTab) + L"/" + std::to_wstring(nBinary);
	}

	inline bool IsUrl(const std::wstring& sUrl)
	{
		return 0 == sUrl.find(c_sUrlPrefix);
	}

	// Reads the id of the view the binary comes from and the binary's number
	inline bool ParseUrl(const std::wstring& sUrl, int& nParentId, int& nBinary)
	{
		if (!IsUrl(sUrl))
			return false;

		std::vector<int> arNumbers;
		std::wstring::size_type nStart = c_sUrlPrefix.length();
		while (std::wstring::npos != nStart)
		{
			std::wstring::size_type nEnd = sUrl.find(L'/', nStart);
			std::wstring sNumber = sUrl.substr(nStart, (std::wstring::npos == nEnd) ? std::wstring::npos : nEnd - nStart);
			if (sNumber.empty() || std::wstring::npos != sNumber.find_first_not_of(L"0123456789"))
				return false;

			try
			{
				arNumbers.push_back(std::stoi(sNumber));
			}
			catch (...)
			{
				return false;
			}
			nStart = (std::wstring::npos == nEnd) ? nEnd : nEnd + 1;
		}

		if (3 != arNumbers.size() || 0 == arNumbers[2])
			return false;

		nParentId = arNumbers[0];
		nBinary = arNumbers[2];
		return true;
	}
}

#endif // OPEN_BINARY_AS_NEW_H
