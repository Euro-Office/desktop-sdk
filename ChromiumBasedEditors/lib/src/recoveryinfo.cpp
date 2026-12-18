/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include "recoveryinfo.h"

#include <cwctype>
#include <filesystem>
#include <system_error>

#include "../../../../core/DesktopEditor/common/File.h"
#include "../../../../core/DesktopEditor/common/StringBuilder.h"
#include "../../../../core/DesktopEditor/xml/include/xmlutils.h"

namespace fs = std::filesystem;

namespace
{
	const wchar_t* const c_sFileName = L"/asc_name.info";

	int64_t ReadInt64(XmlUtils::CXmlNode& oNode, const wchar_t* sName)
	{
		std::wstring sValue = oNode.GetAttribute(sName);
		if (sValue.empty())
		{
			return 0;
		}

		try
		{
			return std::stoll(sValue);
		}
		catch (...)
		{
			return 0;
		}
	}
}

namespace NSRecoveryInfo
{
	std::wstring CanonicalPath(const std::wstring& path)
	{
		if (path.empty())
		{
			return L"";
		}

		std::error_code ec;
		fs::path p = fs::absolute(fs::path(path), ec);
		if (ec)
		{
			p = fs::path(path);
		}

		fs::path canonical = fs::weakly_canonical(p, ec);
		if (ec)
		{
			canonical = p.lexically_normal();
		}

		return canonical.generic_wstring();
	}

	bool SamePath(const std::wstring& a, const std::wstring& b)
	{
		if (a.empty() || b.empty())
		{
			return false;
		}

#ifdef _WIN32
		if (a.length() != b.length())
		{
			return false;
		}

		for (size_t i = 0; i < a.length(); ++i)
		{
			if (std::towlower(a[i]) != std::towlower(b[i]))
			{
				return false;
			}
		}
		return true;
#else
		return a == b;
#endif
	}

	CFileStamp Stamp(const std::wstring& path)
	{
		CFileStamp stamp;
		if (path.empty())
		{
			return stamp;
		}

		std::error_code ec;
		fs::path p(path);
		if (!fs::is_regular_file(p, ec) || ec)
		{
			return stamp;
		}

		uintmax_t size = fs::file_size(p, ec);
		if (ec)
		{
			return stamp;
		}

		fs::file_time_type time = fs::last_write_time(p, ec);
		if (ec)
		{
			return stamp;
		}

		stamp.exists = true;
		stamp.size = static_cast<int64_t>(size);
		stamp.mtime = static_cast<int64_t>(time.time_since_epoch().count());
		return stamp;
	}

	bool Write(const std::wstring& recoveryDir, int type, const std::wstring& name, const std::wstring& originalPath)
	{
		std::wstring sFile = recoveryDir + c_sFileName;
		if (NSFile::CFileBinary::Exists(sFile))
		{
			NSFile::CFileBinary::Remove(sFile);
		}

		NSStringUtils::CStringBuilder oBuilder;
		oBuilder.WriteString(L"<?xml version=\"1.0\" encoding=\"utf-8\"?><info type=\"" + std::to_wstring(type) + L"\" name=\"");
		oBuilder.WriteEncodeXmlString(name);
		oBuilder.WriteString(L"\"");

		// A file inside the recovery folder itself (a cloud document opened as local)
		// is no original to come back to.
		std::wstring sPath = CanonicalPath(originalPath);
		std::wstring sDir = CanonicalPath(recoveryDir) + L"/";
		if (sPath.compare(0, sDir.length(), sDir) == 0)
		{
			sPath.clear();
		}

		if (!sPath.empty())
		{
			CFileStamp stamp = Stamp(sPath);

			oBuilder.WriteString(L" path=\"");
			oBuilder.WriteEncodeXmlString(sPath);
			oBuilder.WriteString(L"\"");

			if (stamp.exists)
			{
				oBuilder.WriteString(L" size=\"" + std::to_wstring(stamp.size) + L"\"");
				oBuilder.WriteString(L" mtime=\"" + std::to_wstring(stamp.mtime) + L"\"");
			}
		}

		oBuilder.WriteString(L" />");
		return NSFile::CFileBinary::SaveToFile(sFile, oBuilder.GetData(), true);
	}

	bool Read(const std::wstring& recoveryDir, CNameInfo& info)
	{
		info = CNameInfo();

		std::wstring sFile = recoveryDir + c_sFileName;
		if (!NSFile::CFileBinary::Exists(sFile))
		{
			return false;
		}

		XmlUtils::CXmlNode oNode;
		if (!oNode.FromXmlFile(sFile))
		{
			return false;
		}

		info.type = oNode.ReadAttributeInt(L"type");
		info.name = oNode.GetAttribute(L"name");
		info.originalPath = oNode.GetAttribute(L"path");

		if (!info.originalPath.empty() && !oNode.GetAttribute(L"size").empty())
		{
			info.original.exists = true;
			info.original.size = ReadInt64(oNode, L"size");
			info.original.mtime = ReadInt64(oNode, L"mtime");
		}

		return true;
	}

	bool ChangedOnDisk(const CNameInfo& info)
	{
		if (info.originalPath.empty())
		{
			return false;
		}

		CFileStamp current = Stamp(info.originalPath);
		if (current.exists != info.original.exists)
		{
			return true;
		}

		if (!current.exists)
		{
			return false;
		}

		return current.size != info.original.size || current.mtime != info.original.mtime;
	}
}
