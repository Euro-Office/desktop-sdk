/*
 * SPDX-FileCopyrightText: Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#ifndef OPEN_BINARY_AS_NEW_H
#define OPEN_BINARY_AS_NEW_H

#include <string>

// AscDesktopEditor.OpenBinaryAsNewFile/OpenWorkbook open an editor binary in a new
// tab: the renderer writes it as EditorForAsLocal.bin into the document's folder, and
// the browser copies that folder for the new tab (CCefViewEditor::OpenCopyAsRecoverFile).
// Kept free of CEF headers so it can be tested alone.
namespace NSOpenBinaryAsNew
{
	const std::wstring c_sUrlPrefix = L"ascdesktop://open_binary_as_new/";

	// Encrypted documents set their folder with SetCryptDocumentFolder; local
	// documents only report it through LocalFileRecoverFolder.
	inline std::wstring GetDocumentFolder(const std::wstring& sCryptFolder, const std::wstring& sLocalFolder)
	{
		return sCryptFolder.empty() ? sLocalFolder : sCryptFolder;
	}

	// The tab url has to differ per call: desktop-apps brings an open tab with the
	// same url to the front instead of opening a new one.
	inline std::wstring GetUrl(int nParentId, int nCounter)
	{
		return c_sUrlPrefix + std::to_wstring(nParentId) + L"/" + std::to_wstring(nCounter);
	}

	inline bool IsUrl(const std::wstring& sUrl)
	{
		return 0 == sUrl.find(c_sUrlPrefix);
	}

	// Id of the view the binary comes from, or -1
	inline int GetParentId(const std::wstring& sUrl)
	{
		if (!IsUrl(sUrl))
			return -1;

		std::wstring::size_type nStart = c_sUrlPrefix.length();
		std::wstring::size_type nEnd = sUrl.find(L'/', nStart);
		std::wstring sId = sUrl.substr(nStart, (std::wstring::npos == nEnd) ? std::wstring::npos : nEnd - nStart);
		if (sId.empty() || std::wstring::npos != sId.find_first_not_of(L"0123456789"))
			return -1;

		try
		{
			return std::stoi(sId);
		}
		catch (...)
		{
			return -1;
		}
	}
}

#endif // OPEN_BINARY_AS_NEW_H
