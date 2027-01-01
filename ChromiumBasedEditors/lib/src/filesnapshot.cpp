/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include "./filesnapshot.h"

#include <system_error>

#include "../../../../core/DesktopEditor/common/File.h"
#include "../../../../core/DesktopEditor/xmlsec/src/include/CertificateCommon.h"

namespace NSSystem
{
	void CFileSnapshot::Take(const std::wstring& sFile)
	{
		m_sFile = GetState(sFile, m_oState) ? sFile : L"";
		m_sHash = "";
	}

	void CFileSnapshot::SetHash(const std::string& sHash)
	{
		m_sHash = sHash;
	}

	void CFileSnapshot::TakeSaved(const std::wstring& sFile, const CFileSnapshot& oSaved)
	{
		Take(sFile);
		m_oState.m_nSize = oSaved.m_oState.m_nSize;
		m_sHash = oSaved.m_sHash;
	}

	bool CFileSnapshot::IsChanged(const std::wstring& sFile)
	{
		CState oState;
		if (m_sFile.empty() || m_sFile != sFile || !GetState(sFile, oState))
			return false;

		if (oState.m_nSize == m_oState.m_nSize && oState.m_oTime == m_oState.m_oTime)
			return false;

		// Sync clients touch files without changing them, so the content decides
		const std::string sHash = GetHash(sFile);

		// Something touched the file and we can't read it to see what: better to ask
		// than to overwrite a change without a word
		const bool bIsUnreadable = sHash.empty() && 0 != oState.m_nSize;
		if (bIsUnreadable || sHash != m_sHash)
			return true;

		m_oState = oState;
		return false;
	}

	std::string CFileSnapshot::GetHash(const std::wstring& sFile)
	{
		ICertificate* pCert = NSCertificate::CreateInstance();
		std::string sHash = pCert->GetHash(sFile, OOXML_HASH_ALG_SHA256);
		delete pCert;
		return sHash;
	}

	bool CFileSnapshot::GetState(const std::wstring& sFile, CState& oState)
	{
#ifdef _WIN32
		const std::filesystem::path oPath(CorrectPathW(sFile));
#else
		const std::filesystem::path oPath(U_TO_UTF8(sFile));
#endif
		std::error_code oError;
		oState.m_nSize = std::filesystem::file_size(oPath, oError);
		if (oError)
			return false;

		oState.m_oTime = std::filesystem::last_write_time(oPath, oError);
		return !oError;
	}
}
