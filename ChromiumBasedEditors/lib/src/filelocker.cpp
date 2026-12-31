/*
 * Copyright (C) Ascensio System SIA, 2009-2026
 *
 * This program is a free software product. You can redistribute it and/or
 * modify it under the terms of the GNU Affero General Public License (AGPL)
 * version 3 as published by the Free Software Foundation, together with the
 * additional terms provided in the LICENSE file.
 *
 * This program is distributed WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. For
 * details, see the GNU AGPL at: https://www.gnu.org/licenses/agpl-3.0.html
 *
 * You can contact Ascensio System SIA by email at info@onlyoffice.com
 * or by postal mail at 20A-6 Ernesta Birznieka-Upisha Street, Riga,
 * LV-1050, Latvia, European Union.
 *
 * The interactive user interfaces in modified versions of the Program
 * are required to display Appropriate Legal Notices in accordance with
 * Section 5 of the GNU AGPL version 3.
 *
 * No trademark rights are granted under this License.
 *
 * All non-code elements of the Product, including illustrations,
 * icon sets, and technical writing content, are licensed under the
 * Creative Commons Attribution-ShareAlike 4.0 International License:
 * https://creativecommons.org/licenses/by-sa/4.0/legalcode
 *
 * This license applies only to such non-code elements and does not
 * modify or replace the licensing terms applicable to the Program's
 * source code, which remains licensed under the GNU Affero General
 * Public License v3.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 */

/*
 * SPDX-FileCopyrightText: Euro-Office contributors
 * Modified by Euro-Office contributors, see MODIFICATIONS.txt
 */

#include "./filelocker.h"
#include <map>
#include <mutex>
#include <chrono>
#include <sstream>
#include <iomanip>
#include <vector>
#include <cwctype>

#ifdef _WIN32
#include <windows.h>

#if defined(CreateFile)
#undef CreateFile
#endif

#if defined(CopyFile)
#undef CopyFile
#endif

#if defined(DeleteFile)
#undef DeleteFile
#endif

#else
#include <unistd.h>
#include <fcntl.h>
#include <pwd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <limits.h>

#ifndef HOST_NAME_MAX
#define HOST_NAME_MAX 1000
#endif
#endif

#include "../../../../core/DesktopEditor/common/SystemUtils.h"
#include "../../../../core/DesktopEditor/common/StringBuilder.h"
#include "../../../../core/DesktopEditor/common/StringExt.h"

#if defined(_LINUX) && !defined(_MAC)
#include <gio/gio.h>
#define LOCKER_USE_GIO
#endif

namespace NSSystem
{
	// LibreOffice escapes ',', ';' and '\' in lock file fields with a '\'
	static void EscapeLockField(std::string& field)
	{
		// backslash first, so the ones added below aren't doubled
		NSStringUtils::string_replaceA(field, "\\", "\\\\");
		NSStringUtils::string_replaceA(field, ",", "\\,");
		NSStringUtils::string_replaceA(field, ";", "\\;");
	}

	// Drops the '\' that EscapeLockField put before a character
	static std::string UnescapeLockField(const std::string& field)
	{
		std::string result;
		for (std::string::size_type pos = 0; pos < field.length(); ++pos)
		{
			if (field[pos] == '\\' && pos + 1 < field.length())
				++pos;
			result += field[pos];
		}
		return result;
	}

	// Lock files are written by other apps and users: drop the spaces around a name
	static std::wstring TrimOwnerName(std::wstring name)
	{
		NSStringExt::LTrim(name, L" \t\r\n");
		NSStringExt::RTrim(name, L" \t\r\n");
		return name;
	}

	static std::string::size_type FindLockFieldEnd(const std::string& content, char separator, std::string::size_type pos)
	{
		for (; pos < content.length(); ++pos)
		{
			if (content[pos] == '\\')
				++pos;
			else if (content[pos] == separator)
				return pos;
		}
		return std::string::npos;
	}

	CLockFileLibre::CLockFileLibre(const std::wstring& document, LockFileAccess access, const std::wstring& fullName)
		: CLockFile(PathNextTo(document, access, L".~lock." + DocumentName(document, access) + L"#"), access)
	{
		Generate(fullName);
	}

	void CLockFileLibre::Generate(const std::wstring& sFullName)
	{
		m_user = U_TO_UTF8(LoginName());
		m_full_name = sFullName.empty() ? m_user : U_TO_UTF8(sFullName);

		if (true)
		{
#ifdef _WIN32
			wchar_t hostname[MAX_COMPUTERNAME_LENGTH + 1];
			DWORD hostname_len = MAX_COMPUTERNAME_LENGTH + 1;

			if (GetComputerNameExW(ComputerNamePhysicalDnsFullyQualified, hostname, &hostname_len))
			{
				m_host = NSFile::CUtf8Converter::GetUtf8StringFromUnicode2(hostname, hostname_len);
			}
			else if (GetComputerNameW(hostname, &hostname_len))
			{
				m_host = NSFile::CUtf8Converter::GetUtf8StringFromUnicode2(hostname, hostname_len);
			}
			else
			{
				m_host = "Unknown";
			}
#else
			char hostname[HOST_NAME_MAX + 1];

			if (gethostname(hostname, sizeof(hostname)) == 0)
			{
				hostname[HOST_NAME_MAX] = '\0';
				m_host = std::string(hostname);
			}
			else
			{
				m_host = "Unknown";
			}
#endif
		}

		if (true)
		{
			auto now = std::chrono::system_clock::now();
			std::time_t time_t = std::chrono::system_clock::to_time_t(now);
			std::tm utc_tm = {};

#ifdef _WIN32
			gmtime_s(&utc_tm, &time_t);
#else
			gmtime_r(&time_t, &utc_tm);

#endif
			std::ostringstream stream;
			stream << std::setfill('0')
				<< std::setw(2) << utc_tm.tm_mday << "."
				<< std::setw(2) << (utc_tm.tm_mon + 1) << "."
				<< (utc_tm.tm_year + 1900) << " "
				<< std::setw(2) << utc_tm.tm_hour << ":"
				<< std::setw(2) << utc_tm.tm_min;

			m_date = stream.str();
		}

		if (true)
		{
			std::wstring user_dir = NSSystemUtils::GetAppDataDir();
			m_user_dir = U_TO_UTF8(user_dir);

#ifdef _WIN32
			NSStringUtils::string_replaceA(m_user_dir, "\\", "/");
#endif
		}

		EscapeLockField(m_full_name);
		EscapeLockField(m_user);
		EscapeLockField(m_host);
		EscapeLockField(m_date);
		EscapeLockField(m_user_dir);
	}

	namespace
	{
		// Writes a lock file; with LockFileWrite::CreateNew fails if it already exists
		// (atomically, so two apps can't both create it). Hidden on Windows and macOS.
		bool WriteLockFile(const std::wstring& path, const BYTE* data, size_t size, LockFileAccess access, LockFileWrite mode)
		{
			if (LockFileAccess::Gio == access)
			{
#ifdef LOCKER_USE_GIO
				std::string sPathA = U_TO_UTF8(path);
				GFile* file = g_file_new_for_commandline_arg(sPathA.c_str());

				GError* error = NULL;
				GFileOutputStream* outputStream = (LockFileWrite::CreateNew == mode)
					? g_file_create(file, G_FILE_CREATE_NONE, NULL, &error)
					: g_file_replace(file, NULL, FALSE, G_FILE_CREATE_NONE, NULL, &error);
				bool result = false;
				if (outputStream)
				{
					gsize bytesWritten = 0;
					result = g_output_stream_write_all(G_OUTPUT_STREAM(outputStream), data, size, &bytesWritten, NULL, &error);
					if (!g_output_stream_close(G_OUTPUT_STREAM(outputStream), NULL, NULL))
						result = false;
					g_object_unref(outputStream);
				}
				if (error)
					g_error_free(error);
				g_object_unref(file);
				return result;
#else
				return false;
#endif
			}

#ifdef _WIN32
			// Passing FILE_ATTRIBUTE_HIDDEN also lets CREATE_ALWAYS overwrite an existing hidden file
			// (with normal attributes it fails with ERROR_ACCESS_DENIED)
			std::wstring sPath = CorrectPathW(path);
			HANDLE hFile = CreateFileW(sPath.c_str(), GENERIC_WRITE, 0, NULL,
									   (LockFileWrite::CreateNew == mode) ? CREATE_NEW : CREATE_ALWAYS,
									   FILE_ATTRIBUTE_HIDDEN, NULL);
			if (INVALID_HANDLE_VALUE == hFile)
				return false;

			DWORD dwWritten = 0;
			bool result = (TRUE == ::WriteFile(hFile, data, (DWORD)size, &dwWritten, NULL)) && (dwWritten == (DWORD)size);
			CloseHandle(hFile);
			return result;
#else
			std::string sPathA = U_TO_UTF8(path);
			int flags = O_WRONLY | O_CREAT | ((LockFileWrite::CreateNew == mode) ? O_EXCL : O_TRUNC);
			int fd = open(sPathA.c_str(), flags, 0666);
			if (-1 == fd)
				return false;

#ifdef _MAC
			// Finder hides dot files, but not "~$" owner files
			struct stat st;
			if (0 == fstat(fd, &st))
				fchflags(fd, st.st_flags | UF_HIDDEN);
#endif

			bool result = true;
			size_t written = 0;
			while (written < size)
			{
				ssize_t n = write(fd, data + written, size - written);
				if (n <= 0)
				{
					result = false;
					break;
				}
				written += (size_t)n;
			}
			if (0 != close(fd))
				result = false;
			return result;
#endif
		}

		// Checking, reading and removing go through GIO too: for a document that isn't
		// a file:// URI (e.g. smb://) local file calls can't reach the lock file
		bool LockFileExists(const std::wstring& path, LockFileAccess access)
		{
			if (LockFileAccess::Gio == access)
			{
#ifdef LOCKER_USE_GIO
				GFile* file = g_file_new_for_commandline_arg(U_TO_UTF8(path).c_str());
				const bool result = g_file_query_exists(file, NULL);
				g_object_unref(file);
				return result;
#endif
			}
			return NSFile::CFileBinary::Exists(path);
		}

		bool ReadLockFile(const std::wstring& path, LockFileAccess access, std::string& content)
		{
			if (LockFileAccess::Gio == access)
			{
#ifdef LOCKER_USE_GIO
				GFile* file = g_file_new_for_commandline_arg(U_TO_UTF8(path).c_str());
				char* data = NULL;
				gsize size = 0;
				const bool result = g_file_load_contents(file, NULL, &data, &size, NULL, NULL);
				if (result)
					content.assign(data, size);
				g_free(data);
				g_object_unref(file);
				return result;
#endif
			}
#ifdef _WIN32
			// Excel and PowerPoint hold their owner file open with delete access. Opening it
			// then needs FILE_SHARE_DELETE, which fopen and _wfsopen can't pass.
			HANDLE hFile = CreateFileW(CorrectPathW(path).c_str(), GENERIC_READ,
									   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
			if (INVALID_HANDLE_VALUE == hFile)
				return false;

			content.clear();
			char buffer[1024];
			DWORD dwRead = 0;
			BOOL bRead = FALSE;
			while ((bRead = ::ReadFile(hFile, buffer, sizeof(buffer), &dwRead, NULL)) && dwRead > 0)
				content.append(buffer, dwRead);
			CloseHandle(hFile);
			return TRUE == bRead;
#else
			return NSFile::CFileBinary::ReadAllTextUtf8A(path, content);
#endif
		}

		// Opens a file for writing and keeps it open until the result is reset; null if it can't.
		// Child processes don't inherit it: one would keep the file from being removed.
		std::shared_ptr<void> KeepLockFileOpen(const std::wstring& path, LockFileAccess access)
		{
			// Not supported: the path is a URI (e.g. smb://), which local file calls can't open
			if (LockFileAccess::Gio == access)
				return nullptr;

#ifdef _WIN32
			HANDLE hFile = CreateFileW(CorrectPathW(path).c_str(), GENERIC_WRITE,
									   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
			if (INVALID_HANDLE_VALUE == hFile)
				return nullptr;
			return std::shared_ptr<void>(hFile, CloseHandle);
#else
			const int fd = open(U_TO_UTF8(path).c_str(), O_WRONLY | O_CLOEXEC);
			if (-1 == fd)
				return nullptr;
			return std::shared_ptr<void>(nullptr, [fd](void*) { close(fd); });
#endif
		}

		void RemoveLockFile(const std::wstring& path, LockFileAccess access)
		{
			if (LockFileAccess::Gio == access)
			{
#ifdef LOCKER_USE_GIO
				GFile* file = g_file_new_for_commandline_arg(U_TO_UTF8(path).c_str());
				g_file_delete(file, NULL, NULL);
				g_object_unref(file);
				return;
#endif
			}
			NSFile::CFileBinary::Remove(path);
		}
	}

	CLockFile::CLockFile(const std::wstring& path, LockFileAccess access) : m_sPath(path), m_eAccess(access)
	{
	}

	const std::wstring& CLockFile::GetPath() const
	{
		return m_sPath;
	}

	bool CLockFile::Exists() const
	{
		return LockFileExists(m_sPath, m_eAccess);
	}

	bool CLockFile::Write(LockFileWrite mode)
	{
		const std::string content = Serialize();
		if (m_sPath.empty() || content.empty())
			return false;
		if (!WriteLockFile(m_sPath, (const BYTE*)content.c_str(), content.length(), m_eAccess, mode))
			return false;
		m_sWritten = content;
		return true;
	}

	std::shared_ptr<void> CLockFile::KeepOpen() const
	{
		return KeepLockFileOpen(m_sPath, m_eAccess);
	}

	void CLockFile::Release()
	{
		std::string current;
		if (!m_sWritten.empty() && ReadLockFile(m_sPath, m_eAccess, current) && current == m_sWritten)
			RemoveLockFile(m_sPath, m_eAccess);
		m_sWritten.clear();
	}

	std::wstring CLockFile::DocumentName(const std::wstring& document, LockFileAccess access)
	{
		std::wstring sFilename = NSFile::GetFileName(document);
		if (LockFileAccess::Gio == access)
		{
#ifdef LOCKER_USE_GIO
			std::string fileA = U_TO_UTF8(document);
			GFile* file = g_file_new_for_commandline_arg(fileA.c_str());
			if (file)
			{
				GError* error = NULL;
				GFileInfo* info = g_file_query_info(file,
													G_FILE_ATTRIBUTE_STANDARD_DISPLAY_NAME ","
													G_FILE_ATTRIBUTE_STANDARD_NAME,
													G_FILE_QUERY_INFO_NONE,
													NULL, &error);

				if (info && !error)
				{
					const char* displayName = g_file_info_get_display_name(info);
					if (displayName)
					{
						std::string result = displayName;
						sFilename = UTF8_TO_U(result);
					}
					g_object_unref(info);
				}

				if (error)
					g_error_free(error);

				g_object_unref(file);
			}
#endif
		}
		return sFilename;
	}

	std::wstring CLockFile::PathNextTo(const std::wstring& document, LockFileAccess access, const std::wstring& name)
	{
		if (LockFileAccess::Gio == access)
		{
#ifdef LOCKER_USE_GIO
			std::wstring path;
			GFile* file = g_file_new_for_commandline_arg(U_TO_UTF8(document).c_str());
			GFile* parent = g_file_get_parent(file);
			if (parent)
			{
				GFile* child = g_file_get_child_for_display_name(parent, U_TO_UTF8(name).c_str(), NULL);
				if (child)
				{
					char* uri = g_file_get_uri(child);
					path = UTF8_TO_U(std::string(uri));
					g_free(uri);
					g_object_unref(child);
				}
				g_object_unref(parent);
			}
			g_object_unref(file);
			if (!path.empty())
				return path;
#endif
		}
		return NSFile::GetDirectoryName(document) + L"/" + name;
	}

	std::wstring CLockFile::LoginName()
	{
#ifdef _WIN32
		wchar_t user_name[1000];
		DWORD user_name_len = 1000;
		if (!GetUserNameW(user_name, &user_name_len))
			return L"";
		return std::wstring(user_name, user_name_len - 1);	// the length counts the terminating null
#else
		return NSSystemUtils::GetEnvVariable(L"USER");
#endif
	}

	std::string CLockFileLibre::Serialize() const
	{
		return m_full_name + "," + m_user + "," + m_host + "," + m_date + "," + m_user_dir + ";";
	}

	void CLockFileLibre::Load()
	{
		// a field the file lacks must not keep our value
		m_full_name.clear();
		m_user.clear();
		m_host.clear();
		m_date.clear();
		m_user_dir.clear();

		std::string content;
		if (ReadLockFile(m_sPath, m_eAccess, content))
		{
			std::string::size_type pos1 = 0;

			std::string::size_type pos2 = FindLockFieldEnd(content, ',', pos1);
			if (std::string::npos != pos2)
			{
				m_full_name = content.substr(pos1, pos2 - pos1);
				pos1 = pos2 + 1;
			}

			pos2 = FindLockFieldEnd(content, ',', pos1);
			if (std::string::npos != pos2)
			{
				m_user = content.substr(pos1, pos2 - pos1);
				pos1 = pos2 + 1;
			}

			pos2 = FindLockFieldEnd(content, ',', pos1);
			if (std::string::npos != pos2)
			{
				m_host = content.substr(pos1, pos2 - pos1);
				pos1 = pos2 + 1;
			}

			pos2 = FindLockFieldEnd(content, ',', pos1);
			if (std::string::npos != pos2)
			{
				m_date = content.substr(pos1, pos2 - pos1);
				pos1 = pos2 + 1;
			}

			pos2 = FindLockFieldEnd(content, ';', pos1);
			if (std::string::npos != pos2)
			{
				m_user_dir = content.substr(pos1, pos2 - pos1);
			}
		}
	}

	bool CLockFileLibre::IsEqual(const CLockFileLibre& lock) const
	{
		// m_full_name is left out on purpose: renaming yourself in the app
		// must not turn your own lock into someone else's
		if (m_user != lock.m_user)
			return false;

		if (m_host != lock.m_host)
			return false;

		if (m_user_dir != lock.m_user_dir)
			return false;

		return true;
	}

	LockFileOwner CLockFileLibre::GetOwner() const
	{
		if (!Exists())
			return LockFileOwner::None;

		CLockFileLibre existing(*this);
		existing.Load();
		return IsEqual(existing) ? LockFileOwner::Us : LockFileOwner::SomeoneElse;
	}

	std::wstring CLockFileLibre::GetFullName() const
	{
		if (!Exists())
			return L"";

		CLockFileLibre existing(*this);
		existing.Load();
		const std::wstring name = TrimOwnerName(UTF8_TO_U(UnescapeLockField(existing.m_full_name)));
		return name.empty() ? TrimOwnerName(UTF8_TO_U(UnescapeLockField(existing.m_user))) : name;
	}

	LockFileOwner CLockFileLibre::Take()
	{
		if (Write(LockFileWrite::CreateNew))
			return LockFileOwner::Us;

		// Couldn't create it. If it isn't there, no lock file can be written here
		// (e.g. a read-only folder): lock without one, as before.
		const LockFileOwner owner = GetOwner();
		// Our own old one (e.g. left by a crash): bring it up to date
		if (LockFileOwner::Us == owner)
			Write(LockFileWrite::Replace);
		return owner;
	}
	namespace
	{
		// Formats that both Euro-Office saves back in place and LibreOffice writes
		// owner files for, by the Microsoft Office application that opens them
		MSOAppType GetMSOAppType(const std::wstring& document)
		{
			std::wstring name = NSFile::GetFileName(document);
			std::wstring::size_type posDot = name.rfind(L'.');
			if (std::wstring::npos == posDot)
				return MSOAppType::None;

			std::wstring ext = name.substr(posDot + 1);
			for (wchar_t& c : ext)
				c = (wchar_t)std::towlower(c);

			if (L"docx" == ext || L"rtf" == ext || L"odt" == ext)
				return MSOAppType::Word;
			if (L"xlsx" == ext || L"ods" == ext)
				return MSOAppType::Excel;
			if (L"pptx" == ext || L"odp" == ext)
				return MSOAppType::PowerPoint;
			return MSOAppType::None;
		}

		// Owner files store UTF-16 units (wchar_t is UTF-32 outside Windows)
		std::vector<unsigned short> ToUtf16(const std::wstring& text)
		{
			unsigned int length = 0;
			std::unique_ptr<unsigned short[]> text16(NSStringExt::CConverter::GetUtf16FromUnicode(text, length));
			if (!text16)
				return std::vector<unsigned short>();
			return std::vector<unsigned short>(text16.get(), text16.get() + length);
		}
	}

	bool CLockFileMs::IsSupported(const std::wstring& document)
	{
		return MSOAppType::None != GetMSOAppType(document);
	}

	CLockFileMs::CLockFileMs(const std::wstring& document, LockFileAccess access, const std::wstring& userName)
		: CLockFile(L"", access), m_eApp(GetMSOAppType(document)), m_sUserName(userName.empty() ? LoginName() : userName)
	{
		if (MSOAppType::None == m_eApp)
			return;

		std::wstring sFilename = DocumentName(document, access);

		// Word drops the first characters of longer names: 2 if the name without
		// its extension has 8 or more UTF-16 units, 1 if it has exactly 7
		if (MSOAppType::Word == m_eApp)
		{
			const std::vector<unsigned short> name16 = ToUtf16(sFilename);
			const size_t baseLength = ToUtf16(sFilename.substr(0, sFilename.rfind(L'.'))).size();

			const size_t drop = (baseLength >= 8) ? 2 : ((baseLength == 7) ? 1 : 0);
			if (drop > 0)
				sFilename = NSStringExt::CConverter::GetUnicodeFromUTF16(name16.data() + drop, (long)(name16.size() - drop));
		}

		m_sPath = PathNextTo(document, access, L"~$" + sFilename);
	}

	std::string CLockFileMs::Serialize() const
	{
		std::vector<unsigned short> name16 = ToUtf16(m_sUserName);
		if (MSOAppType::None == m_eApp || name16.empty())
			return std::string();
		if (name16.size() > (size_t)MaxUserNameLength)
			name16.resize(MaxUserNameLength);

		const char nameLength = (char)name16.size();

		// Word: 162 bytes, zero padding.
		// Excel and PowerPoint: 165 bytes, space padding, the UTF-16 name one byte later.
		std::string data(MSOAppType::Word == m_eApp ? 162 : 165, '\0');

		// Byte 0: length; from byte 1: the name, one byte per character (low byte only, as LibreOffice does)
		data[0] = nameLength;
		for (size_t i = 0; i < name16.size(); ++i)
			data[1 + i] = (char)(name16[i] & 0xFF);

		size_t pos = 0;
		if (MSOAppType::Word == m_eApp)
		{
			data[54] = nameLength;
			pos = 56;
		}
		else
		{
			size_t fill = 1 + name16.size();
			if (MSOAppType::PowerPoint == m_eApp)
				data[fill++] = 0;
			for (; fill <= 54; ++fill)
				data[fill] = 0x20;

			data[55] = nameLength;
			pos = 57;
		}

		// The name again, as UTF-16LE
		for (size_t i = 0; i < name16.size(); ++i)
		{
			data[pos++] = (char)(name16[i] & 0xFF);
			data[pos++] = (char)(name16[i] >> 8);
		}

		if (MSOAppType::Word != m_eApp)
		{
			for (; pos + 1 < data.size(); pos += 2)
				data[pos] = 0x20;
		}
		return data;
	}

	bool CLockFileMs::ReadUserName(std::wstring& userName) const
	{
		std::string content;
		if (m_sPath.empty() || !ReadLockFile(m_sPath, m_eAccess, content))
			return false;

		// Word files are 162 bytes, Excel and PowerPoint files 165
		if (content.size() < 162)
			return false;
		const BYTE* data = (const BYTE*)content.data();

		if (data[0] < 1 || data[0] > MaxUserNameLength)
			return false;

		// The UTF-16 length is at byte 54 (Word) or 55 (Excel, PowerPoint: byte 54 is
		// then a padding space, and the bytes before it aren't both zero)
		size_t pos = 54;
		if (0x20 == data[pos] && (0 != data[pos - 1] || 0 != data[pos - 2]))
			++pos;

		const size_t nameLength = data[pos];
		if (nameLength < 1 || nameLength > (size_t)MaxUserNameLength)
			return false;

		std::vector<unsigned short> name16(nameLength);
		for (size_t i = 0; i < nameLength; ++i)
			name16[i] = (unsigned short)(data[pos + 2 + 2 * i] | (data[pos + 3 + 2 * i] << 8));

		userName = TrimOwnerName(NSStringExt::CConverter::GetUnicodeFromUTF16(name16.data(), (long)name16.size()));
		return true;
	}

	bool CLockFileMs::HasOurName() const
	{
		std::wstring name;
		if (!ReadUserName(name))
			return false;

		std::vector<unsigned short> ours = ToUtf16(m_sUserName);
		if (ours.size() > (size_t)MaxUserNameLength)
			ours.resize(MaxUserNameLength);
		return ToUtf16(name) == ours;
	}
	CDocumentLockFiles::CDocumentLockFiles(const std::wstring& document, LockFileAccess access, const std::wstring& fullName)
		: m_oLibre(document, access, fullName)
	{
		if (CLockFileMs::IsSupported(document))
			m_pMs.reset(new CLockFileMs(document, access, fullName));
	}

	bool CDocumentLockFiles::IsLockedBySomeoneElse() const
	{
		// The owner file doesn't lock, as in Office: Word ignores leftover ones,
		// and Word's is shared by other documents (ab12345678.docx and
		// cd12345678.docx both get ~$12345678.docx). Office locks the document
		// itself with a share mode, which the lockers' open() runs into, but only
		// on Windows and over SMB: local files on macOS and Linux have no share
		// modes, so there a document open in Word for Mac isn't seen as locked.
		return LockFileOwner::SomeoneElse == m_oLibre.GetOwner();
	}

	std::wstring CDocumentLockFiles::GetOwnerName() const
	{
		std::wstring name;
		const LockFileOwner owner = m_oLibre.GetOwner();
		if (LockFileOwner::SomeoneElse == owner)
			name = m_oLibre.GetFullName();
		// Beside our own LibreOffice lock file the owner file is ours too
		if (name.empty() && LockFileOwner::Us != owner && m_pMs)
			m_pMs->ReadUserName(name);
		return name;
	}

	LockFileOwner CDocumentLockFiles::Take()
	{
		// Only an owner file with our name beside our own stale LibreOffice lock
		// file is ours to replace; any other may belong to Office (e.g. Word for
		// Mac opened the document after our crash) or to another document
		const bool wasOurs = LockFileOwner::Us == m_oLibre.GetOwner();
		const LockFileOwner owner = m_oLibre.Take();
		// PowerPoint takes an owner file nobody has open for a leftover one and names nobody
		if (LockFileOwner::Us == owner && m_pMs &&
			m_pMs->Write(wasOurs && m_pMs->HasOurName() ? LockFileWrite::Replace : LockFileWrite::CreateNew))
			m_pMsOpen = m_pMs->KeepOpen();
		return owner;
	}

	void CDocumentLockFiles::Release()
	{
		m_pMsOpen.reset();
		if (m_pMs)
			m_pMs->Release();
		m_oLibre.Release();
	}
}

// The documents our lockers hold. Used from several threads: a converter's
// thread can lock a document while another one is closed.
class CHandlesMonitor
{
private:
	// the path, with the device and inode number the file had when we locked it
	std::map<std::wstring, std::pair<unsigned long long, unsigned long long>> m_arHandles;
	std::mutex m_oMutex;

public:
	CHandlesMonitor()
	{
	}
	~CHandlesMonitor()
	{
	}

#ifndef _WIN32
	void Add(const std::wstring& file, int nDescriptor)
	{
		struct stat oFile = {};
		fstat(nDescriptor, &oFile);

		std::lock_guard<std::mutex> lock(m_oMutex);
		m_arHandles[file] = {oFile.st_dev, oFile.st_ino};
	}
#endif

	void Remove(const std::wstring& file)
	{
		std::lock_guard<std::mutex> lock(m_oMutex);
		m_arHandles.erase(file);
	}

	bool IsExist(const std::wstring& file)
	{
		std::lock_guard<std::mutex> lock(m_oMutex);
		return m_arHandles.count(file) > 0;
	}

#ifndef _WIN32
	// Whether we hold this file, by whatever path it was opened. Asks the file
	// system about this file only: one of the others can be on a share that is
	// gone, where stat hangs.
	bool IsExistSameFile(const std::wstring& file)
	{
		if (IsExist(file))
			return true;

		struct stat oFile;
		if (0 != stat(U_TO_UTF8(file).c_str(), &oFile))
			return false;

		const std::pair<unsigned long long, unsigned long long> id(oFile.st_dev, oFile.st_ino);
		std::lock_guard<std::mutex> lock(m_oMutex);
		for (const auto& handle : m_arHandles)
		{
			if (handle.second == id)
				return true;
		}
		return false;
	}
#endif

	static CHandlesMonitor& Instance()
	{
		static CHandlesMonitor singleton;
		return singleton;
	}
};

#if defined(_WIN32)
#include <windows.h>

namespace NSSystem
{
	class CFileLockerWin : public CFileLocker
	{
		HANDLE m_nDescriptor;

	public:
		CFileLockerWin(const std::wstring& file, const std::wstring& fullName = L"") : CFileLocker(file, fullName)
		{
			m_nDescriptor = INVALID_HANDLE_VALUE;
		}
		~CFileLockerWin() override
		{
			Unlock();
		}

		bool Lock() override
		{
			if (IsUseLockFile())
			{
				m_pLockFiles.reset(new CDocumentLockFiles(m_sFile, LockFileAccess::Local, m_sUserFullName));
				if (m_pLockFiles->IsLockedBySomeoneElse())
					return false;
			}

			bool bResult = true;
			std::wstring sFileFull = CorrectPathW(m_sFile);
			DWORD dwFileAttributes = 0; //GetFileAttributesW(sFileFull.c_str());
			m_nDescriptor = CreateFileW(sFileFull.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, dwFileAttributes, NULL);
			if (m_nDescriptor != NULL && m_nDescriptor != INVALID_HANDLE_VALUE)
			{
				// TODO: проверить/удалить этот код, лок файла работает
				//LARGE_INTEGER lFileSize;
				//GetFileSizeEx(m_nDescriptor, &lFileSize);
				//LockFile(m_nDescriptor, 0, 0, lFileSize.LowPart, (DWORD)lFileSize.HighPart);
			}
			else
			{
				m_nDescriptor = INVALID_HANDLE_VALUE;
				bResult = false;
			}

			if (bResult && m_pLockFiles && LockFileOwner::SomeoneElse == m_pLockFiles->Take())
			{
				// someone else's lock file appeared after IsLockedBySomeoneElse()
				Unlock();
				return false;
			}
			return bResult;
		}

		bool Unlock() override
		{
			bool bResult = false;

			if (INVALID_HANDLE_VALUE != m_nDescriptor)
			{
				LARGE_INTEGER lFileSize;
				GetFileSizeEx(m_nDescriptor, &lFileSize);
				UnlockFile(m_nDescriptor, 0, 0, lFileSize.LowPart, (DWORD)lFileSize.HighPart);

				CloseHandle(m_nDescriptor);
				m_nDescriptor = INVALID_HANDLE_VALUE;
				bResult = true;
			}

			if (m_pLockFiles)
				m_pLockFiles->Release();
			return bResult;
		}

		bool SeekFile(DWORD dwPosition) override
		{
			bool bResult = false;
			if ( m_nDescriptor != INVALID_HANDLE_VALUE )
				bResult = SetFilePointer(m_nDescriptor, (LONG)dwPosition, 0, FILE_BEGIN) != INVALID_SET_FILE_POINTER;
			return bResult;
		}

		bool Truncate(DWORD dwPosition) override
		{
			bool bResult = false;
			if ( m_nDescriptor != INVALID_HANDLE_VALUE )
				bResult = SetEndOfFile(m_nDescriptor) == TRUE;
			return bResult;
		}

		bool WriteFile(const void* pData, DWORD dwBytesToWrite, DWORD& dwSizeWrite) override
		{
			bool bResult = false;
			if ( m_nDescriptor != INVALID_HANDLE_VALUE )
				bResult = ::WriteFile(m_nDescriptor, pData, dwBytesToWrite, &dwSizeWrite, NULL) == TRUE;
			return bResult;
		}

	public:
		static bool IsUseLockFile()
		{
			return true;
		}

		static LockType IsLockedInternal(const std::wstring& file)
		{
			LockType lockType = LockType::ltNone;
			HANDLE hFile = CreateFileW(file.c_str(),                  // открываемый файл
			                           GENERIC_READ | GENERIC_WRITE,  // открываем для чтения и записи
			                           0,                             // для совместного чтения
			                           NULL,                          // защита по умолчанию
			                           OPEN_EXISTING,                 // только существующий файл
			                           FILE_ATTRIBUTE_NORMAL,         // обычный файл
			                           NULL);                         // атрибутов шаблона нет
			if (hFile == INVALID_HANDLE_VALUE)
			{
				DWORD fileAttr = GetFileAttributesW(file.c_str());
				if (INVALID_FILE_ATTRIBUTES != fileAttr)
				{
					if (fileAttr & FILE_ATTRIBUTE_READONLY)
						lockType = LockType::ltReadOnly;
					else
						lockType = LockType::ltLocked;
				}
			}
			CloseHandle(hFile);

			if (lockType == LockType::ltNone && IsUseLockFile() &&
				CDocumentLockFiles(file).IsLockedBySomeoneElse())
				return LockType::ltLocked;

			return lockType;
		}
	};
}

#endif

#ifdef _LINUX

#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

namespace NSSystem
{
	class CFileLockerEmpty : public CFileLocker
	{
	protected:
		int m_nDescriptor;

	public:
		CFileLockerEmpty(const std::wstring& file, const std::wstring& fullName = L"") : CFileLocker(file, fullName)
		{
			m_nDescriptor = -1;
		}
		~CFileLockerEmpty() override
		{
			Unlock();
		}

		bool Unlock() override
		{
			if (m_pLockFiles)
				m_pLockFiles->Release();
			if (-1 == m_nDescriptor)
				return true;
			close(m_nDescriptor);
			m_nDescriptor = -1;
			return true;
		}

		bool SeekFile(DWORD dwPosition) override
		{
			bool bResult = false;
			if ( m_nDescriptor != -1 )
				bResult = lseek(m_nDescriptor, dwPosition, SEEK_SET) != -1;
			return bResult;
		}

		bool Truncate(DWORD dwPosition) override
		{
			bool bResult = false;
			if ( m_nDescriptor != -1 )
				bResult = ftruncate(m_nDescriptor, (off_t)dwPosition) != -1;
			return bResult;
		}

		bool WriteFile(const void* pData, DWORD dwBytesToWrite, DWORD& dwSizeWrite) override
		{
			if (!NSFile::CFileBinary::Exists(m_sFile))
			{
				Unlock();
				std::wstring sDirectory = NSFile::GetDirectoryName(m_sFile);
				NSDirectory::CreateDirectories(sDirectory);

				NSFile::CFileBinary oFile;
				oFile.CreateFile(m_sFile);
				oFile.CloseFile();

				Lock();
			}
			bool bResult = false;
			if ( m_nDescriptor != -1 )
			{
				dwSizeWrite = (DWORD)write(m_nDescriptor, pData, dwBytesToWrite);
				bResult = dwSizeWrite != -1;
			}
			return bResult;
		}

		bool IsEmpty() override
		{
			return true;
		}
	};

	class CFileLockerFCNTL : public CFileLockerEmpty
	{
		// One byte far past the end, not the document itself. A server enforces an SMB
		// lock on reads and writes: on the content it keeps readers out, and can refuse
		// our own save, which Linux may send under another process id than the lock.
		// Whole-file locks and checks of other programs still meet it.
		// For F_OFD_SETLK, whose lock belongs to our descriptor: a plain fcntl lock is
		// lost as soon as anything in this process opens and closes the document.
		static struct flock DocumentLock(short nType)
		{
			struct flock _lock;
			memset(&_lock, 0, sizeof(_lock));
			_lock.l_type   = nType;
			_lock.l_whence = SEEK_SET;
			_lock.l_start  = (off_t)1 << 62;
			_lock.l_len    = 1;
			return _lock;
		}

	public:
		CFileLockerFCNTL(const std::wstring& file, const std::wstring& fullName = L"") : CFileLockerEmpty(file, fullName)
		{
		}
		~CFileLockerFCNTL() override
		{
			Unlock();
		}

		bool Lock() override
		{
			if (IsUseLockFile())
			{
				m_pLockFiles.reset(new CDocumentLockFiles(m_sFile, LockFileAccess::Local, m_sUserFullName));
				if (m_pLockFiles->IsLockedBySomeoneElse())
					return false;
			}

			std::string sFileA = U_TO_UTF8(m_sFile);

			m_nDescriptor = open(sFileA.c_str(), O_WRONLY | O_EXCL | O_CLOEXEC);
			if (-1 == m_nDescriptor)
				return false;

			struct flock _lock = DocumentLock(F_WRLCK);

			int nResult = fcntl(m_nDescriptor, F_OFD_SETLK, &_lock);
			// macOS has no F_OFD_SETLK on network drives, but NFS has plain fcntl locks
			if (0 != nResult && ENOTSUP == errno)
				nResult = fcntl(m_nDescriptor, F_SETLK, &_lock);

			// Only a lock someone else holds fails. Any other error means no locks on this
			// file system (e.g. SMB on macOS); the descriptor still works.
			if (0 != nResult && (EACCES == errno || EAGAIN == errno))
			{
				// not Unlock(): another locker of ours may hold the document, and its
				// entry in CHandlesMonitor has to stay
				close(m_nDescriptor);
				m_nDescriptor = -1;
				return false;
			}

			if (m_pLockFiles && LockFileOwner::SomeoneElse == m_pLockFiles->Take())
			{
				// someone else's lock file appeared after IsLockedBySomeoneElse()
				Unlock();
				return false;
			}

			CHandlesMonitor::Instance().Add(m_sFile, m_nDescriptor);
			return true;
		}

		bool Unlock() override
		{
			if (m_pLockFiles)
				m_pLockFiles->Release();
			if (-1 == m_nDescriptor)
				return true;

			struct flock _lock = DocumentLock(F_UNLCK);

			fcntl(m_nDescriptor, F_OFD_SETLK, &_lock);

			close(m_nDescriptor);
			m_nDescriptor = -1;

			CHandlesMonitor::Instance().Remove(m_sFile);
			return true;
		}

	public:
		static bool IsUseLockFile()
		{
			return true;
		}

		static LockType IsLockedInternal(const std::wstring& file)
		{
			LockType lockType = LockType::ltNone;
			std::string sFileA = U_TO_UTF8(file);

			if (0 != access(sFileA.c_str(), W_OK) && 0 == access(sFileA.c_str(), R_OK))
			{
				lockType = LockType::ltReadOnly;
				return lockType;
			}

			// The probe would meet our own lock, so a file we hold isn't probed;
			// its lock files still are
			if (!CHandlesMonitor::Instance().IsExistSameFile(file))
			{
				// Writable, yet it won't open for writing: e.g. on an SMB share Word's
				// share mode denies it. It can't be saved in place either.
				int nDescriptor = open(sFileA.c_str(), O_RDWR | O_EXCL);
				if (-1 == nDescriptor)
					return (ENOENT == errno) ? LockType::ltNone : LockType::ltLocked;

				struct flock _lock;
				memset(&_lock, 0, sizeof(_lock));
				// Asks about write locks only: F_WRLCK would ask about read locks too, and
				// F_GETLK returns just one lock, so a read lock could hide a write lock.
				// Has to be set: 0 is F_RDLCK on Linux, but not a valid type on macOS.
				_lock.l_type = F_RDLCK;
				fcntl(nDescriptor, F_GETLK, &_lock);
				if (F_WRLCK == (_lock.l_type & F_WRLCK))
					lockType = LockType::ltLocked;
				close(nDescriptor);
			}

			if (lockType == LockType::ltNone && IsUseLockFile() &&
				CDocumentLockFiles(file).IsLockedBySomeoneElse())
				return LockType::ltLocked;

			return lockType;
		}
	};
}

#ifdef LOCKER_USE_GIO

#include <gio/gio.h>

namespace NSSystem
{
	class CFileLockerGIO : public CFileLocker
	{
		GFile* m_pFile;
		char* m_pFileUri;
		GOutputStream* m_pOutputStream;
		bool m_bIsReplace;
		bool m_bUseLockFiles;

	public:
		// useLockFiles: false for a probe that only opens the document (see IsLockedInternal)
		CFileLockerGIO(const std::wstring& file, const std::wstring& fullName = L"", bool useLockFiles = true)
			: CFileLocker(file, fullName)
		{
			m_pFile = NULL;
			m_pFileUri = NULL;
			m_pOutputStream = NULL;
			m_bIsReplace = false;
			m_bUseLockFiles = useLockFiles;
		}
		~CFileLockerGIO() override
		{
			Unlock();
		}

		bool Lock() override
		{
			if (IsUseLockFile() && m_bUseLockFiles)
			{
				m_pLockFiles.reset(new CDocumentLockFiles(m_sFile, LockFileAccess::Gio, m_sUserFullName));
				if (m_pLockFiles->IsLockedBySomeoneElse())
					return false;
			}

			bool bResult = true;
			std::string sFileA = U_TO_UTF8(m_sFile);

			m_pFile = g_file_new_for_commandline_arg(sFileA.c_str());
			if ( m_pFile )
			{
				m_pFileUri = g_file_get_uri(m_pFile);
				GError* err = NULL;
				m_pOutputStream = G_OUTPUT_STREAM(g_file_append_to(m_pFile, G_FILE_CREATE_PRIVATE, NULL, &err));
				if (err && err->code == G_IO_ERROR_NOT_SUPPORTED)
				{
					g_error_free(err);
					err = NULL;

					if (m_pOutputStream)
					{
						g_output_stream_close(m_pOutputStream, NULL, NULL);
						g_object_unref(m_pOutputStream);
						m_pOutputStream = NULL;
					}
					m_bIsReplace = true;
				}
				bResult = !err;

				if (err)
					g_error_free (err);
			}

			if (bResult && m_pLockFiles && LockFileOwner::SomeoneElse == m_pLockFiles->Take())
			{
				// someone else's lock file appeared after IsLockedBySomeoneElse()
				Unlock();
				return false;
			}

			return  bResult;
		}

		bool Unlock() override
		{
			bool bResult = false;

			if (m_pFile)
			{
				if (m_pOutputStream)
				{
					GError* err = NULL;
					g_output_stream_close(m_pOutputStream, NULL, &err);
					g_object_unref(m_pOutputStream);
					m_pOutputStream = NULL;

					if (err)
						g_error_free (err);
				}
				if (m_pFileUri)
				{
					g_free(m_pFileUri);
					m_pFileUri = NULL;
				}
				if (m_pFile)
				{
					g_object_unref(m_pFile);
					m_pFile = NULL;
				}
				bResult = true;
			}

			if (m_pLockFiles)
				m_pLockFiles->Release();
			return bResult;
		}

		bool SeekFile(DWORD dwPosition) override
		{
			bool bResult = false;
			if (m_pFile && m_pOutputStream)
			{
				if (g_seekable_can_seek((GSeekable*)m_pOutputStream))
				{
					GError* err = NULL;
					if (g_seekable_seek((GSeekable*)m_pOutputStream, dwPosition, G_SEEK_SET, NULL, &err))
						bResult = !err;

					if (err)
						g_error_free (err);
				}
			}
			return bResult;
		}

		bool Truncate(DWORD dwPosition) override
		{
			bool bResult = false;
			if (m_pFile && m_pOutputStream)
			{
				if (!m_bIsReplace)
				{
					if (g_seekable_can_truncate((GSeekable*)m_pOutputStream))
					{
						GError* err = NULL;
						if (g_seekable_truncate((GSeekable*)m_pOutputStream, dwPosition, NULL, &err))
							bResult = !err;

						if (err)
							g_error_free (err);
					}
				}
				else
				{
					g_output_stream_close(m_pOutputStream, NULL, NULL);
					g_object_unref(m_pOutputStream);
					m_pOutputStream = NULL;
				}
			}
			return bResult;
		}

		bool StartWrite() override
		{
			if (!m_pOutputStream && m_bIsReplace)
			{
				GError* err = NULL;
				m_pOutputStream = G_OUTPUT_STREAM(g_file_replace(m_pFile, nullptr, false, G_FILE_CREATE_PRIVATE, nullptr, &err));
				if (err)
				{
					if (m_pOutputStream)
					{
						g_output_stream_close(m_pOutputStream, NULL, NULL);
						g_object_unref(m_pOutputStream);
						m_pOutputStream = NULL;
					}

					g_error_free(err);
					return false;
				}
			}
			return true;
		}

		bool WriteFile(const void* pData, DWORD dwBytesToWrite, DWORD& dwSizeWrite) override
		{
			bool bResult = false;
			if (m_pFile && pData && m_pOutputStream)
			{
				GError* err = NULL;
				bResult = g_output_stream_write_all(m_pOutputStream, pData, dwBytesToWrite, &dwSizeWrite, NULL, &err);
				if (err)
					g_error_free (err);
			}
			return bResult;
		}

		static bool IsUseLockFile()
		{
			return true;
		}

		static LockType IsLockedInternal(const std::wstring& file)
		{
			LockType lockType = LockType::ltNone;
			// Without lock files: on a document we have open, the probe would take
			// ours over and delete them again when it's gone
			CFileLockerGIO* pLocker = new CFileLockerGIO(file, L"", false);
			if (!pLocker->Lock())
				lockType = LockType::ltReadOnly;	// ltLocked
			delete pLocker;

			if (lockType == LockType::ltNone && IsUseLockFile() &&
				CDocumentLockFiles(file, LockFileAccess::Gio).IsLockedBySomeoneElse())
				return LockType::ltLocked;

			return lockType;
		}
	};
}

namespace NSSystem
{
	bool IsLocalFile(const std::wstring& file)
	{
		bool bLocal = false;
		std::string sFileA = U_TO_UTF8(file);
		GFile* pFile = g_file_new_for_commandline_arg(sFileA.c_str());
		if (pFile)
		{
			char* pFileUri = g_file_get_uri(pFile);
			std::string sFileUri(pFileUri);
			if (pFileUri)
				g_free(pFileUri);

			std::string::size_type pos = sFileUri.find("file://", 0);
			bLocal = pos == 0;

			if (pFile)
				g_object_unref(pFile);
		}
		return bLocal;
	}
}

#endif

#endif

namespace NSSystem
{
	LockType CFileLocker::IsLocked(const std::wstring& file, std::wstring* owner)
	{
		LockType lockType = LockType::ltNone;
		LockFileAccess access = LockFileAccess::Local;

#ifdef _WIN32
		lockType = NSSystem::CFileLockerWin::IsLockedInternal(file);
#endif

#ifdef _LINUX
#ifndef _MAC
		if (IsLocalFile(file))
			lockType = NSSystem::CFileLockerFCNTL::IsLockedInternal(file);
		else
		{
			lockType = NSSystem::CFileLockerGIO::IsLockedInternal(file);
			access = LockFileAccess::Gio;
		}
#else
        lockType = NSSystem::CFileLockerFCNTL::IsLockedInternal(file);
#endif
#endif
		if (owner)
			*owner = (LockType::ltLocked == lockType) ? CDocumentLockFiles(file, access).GetOwnerName() : L"";
		return lockType;
	}

	CFileLocker* CFileLocker::Create(const std::wstring& file, const std::wstring& fullName)
	{
	#ifdef _WIN32
		return new NSSystem::CFileLockerWin(file, fullName);
	#endif

	#ifdef _LINUX
	#ifndef _MAC
		if (IsLocalFile(file))
			return new NSSystem::CFileLockerFCNTL(file, fullName);
		else
			return new NSSystem::CFileLockerGIO(file, fullName);
	#else
		return new NSSystem::CFileLockerFCNTL(file, fullName);
	#endif
    #endif

		// ERROR!!!
		return NULL;
	}

	CFileLocker::CFileLocker(const std::wstring& file, const std::wstring& fullName)
	{
		m_sFile = file;
		m_sUserFullName = fullName;
	}
	CFileLocker::~CFileLocker()
	{
	}

	bool CFileLocker::IsEmpty()
	{
		return false;
	}

	bool CFileLocker::IsHandled(const std::wstring& file)
	{
		return CHandlesMonitor::Instance().IsExist(file);
	}

	bool CFileLocker::RemoveRestrictionFlags(const std::wstring& file)
	{
#ifdef _LINUX
		std::string fileA = U_TO_UTF8(file);
		struct stat fileStat;
		if (stat(fileA.c_str(), &fileStat) != 0)
		{
			return false;
		}

		if (fileStat.st_mode & S_IWUSR)
			return true;

		if (chmod(fileA.c_str(), fileStat.st_mode | S_IWUSR) != 0)
		{
			return false;
		}
		return true;
#else
		DWORD attrs = GetFileAttributesW(file.c_str());
		if (attrs == INVALID_FILE_ATTRIBUTES)
		{
			return false;
		}

		if (0 == (attrs & FILE_ATTRIBUTE_READONLY))
			return true;

		if (!SetFileAttributesW(file.c_str(), attrs &= ~FILE_ATTRIBUTE_READONLY))
		{
			return false;
		}

		return true;
#endif

	}

	bool CFileLocker::StartWrite()
	{
		return true;
	}
}
