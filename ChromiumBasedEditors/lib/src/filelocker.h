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

#ifndef FILELOCKER_H
#define FILELOCKER_H

#include <iostream>
#include <memory>
#include "../../../../core/DesktopEditor/common/Directory.h"
#include "../../../../core/DesktopEditor/common/Types.h"

namespace NSSystem
{
	enum class LockType
	{
		ltNone     = 0x00,
		ltReadOnly = 0x01,
		ltLocked   = 0x02,
		ltNosafe   = 0x04
	};

	// How a lock file is accessed: as a local file, or through GIO (files that
	// aren't local on Linux, e.g. on a network share opened through GVfs)
	enum class LockFileAccess
	{
		Local = 0,
		Gio   = 1
	};

	// What to do when a lock file already exists
	enum class LockFileWrite
	{
		CreateNew,	// fail (atomically) if it exists
		Replace		// overwrite it
	};

	// Who holds a lock file
	enum class LockFileOwner
	{
		None,		// nobody: there is no lock file
		Us,
		SomeoneElse
	};

	// Someone else's LibreOffice lock file, when it is all that locks the document:
	// nothing has the document itself locked, so their app may be long gone
	struct ForeignLockFile
	{
		bool found = false;
		std::wstring host;
		std::wstring date;		// as written in the file, by LibreOffice and us "dd.mm.yyyy hh:mm"
		std::string  content;	// the whole file, to notice that it was written again
	};

	// One lock file next to a document. It remembers what it wrote, so it
	// removes only a file that is still its own.
	class CLockFile
	{
	public:
		virtual ~CLockFile() = default;

		const std::wstring& GetPath() const;
		bool Exists() const;
		// Writes Serialize() and remembers the bytes if that succeeds
		bool Write(LockFileWrite mode);
		// Removes the file if it still holds the bytes we wrote: someone may have
		// taken the lock over while we had the document open
		void Release();

	protected:
		CLockFile(const std::wstring& path, LockFileAccess access);

		// Removes the file if it still holds these bytes
		bool RemoveIfHolds(const std::string& content) const;

		virtual std::string Serialize() const = 0;

		// The document's file name, or its GIO display name
		static std::wstring DocumentName(const std::wstring& document, LockFileAccess access);
		// The path of the file called name in the document's folder. Through GIO it's
		// a URI built by GIO, so a '#' or a space in name is escaped.
		static std::wstring PathNextTo(const std::wstring& document, LockFileAccess access, const std::wstring& name);
		// The user's login name, the fallback for an empty display name
		static std::wstring LoginName();

		std::wstring   m_sPath;
		LockFileAccess m_eAccess;
		std::string    m_sWritten;	// empty until Write() succeeds
	};

	// The LibreOffice lock file ".~lock.<name>#"
	class CLockFileLibre : public CLockFile
	{
	public:
		// fullName: display name of the user; if empty, the login name is used
		CLockFileLibre(const std::wstring& document, LockFileAccess access = LockFileAccess::Local, const std::wstring& fullName = L"");

		// Who holds the lock file there now: same user, host and user dir as us?
		LockFileOwner GetOwner() const;
		// The name of the user in the lock file there now: the full name, else the
		// login name; empty if there is no lock file
		std::wstring GetFullName() const;
		// The lock file there now, if it is someone else's and we can read it
		ForeignLockFile GetForeign() const;
		// Removes the lock file GetForeign() returned, unless it was written again since
		bool RemoveForeign(const ForeignLockFile& foreign) const;
		// Writes our lock file, without overwriting someone else's, and returns who
		// holds it afterwards. Us: written, or our own old one refreshed. None: no lock
		// file can be written here (e.g. a read-only folder). SomeoneElse: theirs is
		// left as it is.
		LockFileOwner Take();

	protected:
		std::string Serialize() const override;

	private:
		void Generate(const std::wstring& sFullName);
		void Load();
		bool IsEqual(const CLockFileLibre& lock) const;

		// Shown by LibreOffice as "locked by"; not part of the ownership check (see IsEqual)
		std::string m_full_name;
		std::string m_user;
		std::string m_host;
		std::string m_date;
		std::string m_user_dir;
	};

	// Which Microsoft Office application's owner file layout a document gets
	enum class MSOAppType
	{
		None,
		Word,
		Excel,
		PowerPoint
	};

	// Microsoft Office's owner file "~$<name>" next to the document, holding the
	// name of the user who has it open. Byte layout as in LibreOffice's
	// svl/source/misc/msodocumentlockfile.cxx.
	class CLockFileMs : public CLockFile
	{
	public:
		// The user name is cut to this many UTF-16 units
		static const int MaxUserNameLength = 52;

		// Whether the document's format gets an owner file; if not, Write() fails
		static bool IsSupported(const std::wstring& document);

		// userName: display name of the user; if empty, the login name is used
		CLockFileMs(const std::wstring& document, LockFileAccess access = LockFileAccess::Local, const std::wstring& userName = L"");

		// Reads the user name from the owner file there now
		bool ReadUserName(std::wstring& userName) const;
		// Whether the owner file there now names our user (cut as Serialize() cuts it)
		bool HasOurName() const;

	protected:
		std::string Serialize() const override;

	private:
		MSOAppType   m_eApp;
		std::wstring m_sUserName;
	};

	// The lock files of one document, and the rules that combine them. Only the
	// LibreOffice lock file decides whether the document is locked, and by whom.
	// The owner file just shows a name, which users on other computers may share.
	class CDocumentLockFiles
	{
	public:
		// fullName: display name of the user; if empty, the login name is used
		CDocumentLockFiles(const std::wstring& document, LockFileAccess access = LockFileAccess::Local, const std::wstring& fullName = L"");

		// The LibreOffice lock file is someone else's. An owner file never locks,
		// as in Microsoft Office.
		bool IsLockedBySomeoneElse() const;
		// The name of whoever holds the lock files, if they aren't ours: the full
		// name in the LibreOffice lock file, else the owner file's user name
		std::wstring GetOwnerName() const;
		// See CLockFileLibre. The owner file stays: it doesn't lock, and may be
		// another document's.
		ForeignLockFile GetForeign() const;
		bool RemoveForeign(const ForeignLockFile& foreign) const;
		// Takes the LibreOffice lock file (see CLockFileLibre::Take), and only once
		// it's ours writes the owner file, replacing only one with our name beside
		// our stale LibreOffice lock file. A failed owner file doesn't fail the
		// lock, as in LibreOffice.
		LockFileOwner Take();
		// The owner file first, so it never sits without our LibreOffice lock file
		void Release();

	private:
		CLockFileLibre               m_oLibre;
		std::unique_ptr<CLockFileMs> m_pMs;	// null if the format gets no owner file
	};

	class CFileLocker
	{
	public:
		std::wstring m_sFile;
		std::wstring m_sUserFullName;

	protected:
		// Our lock files, set by Lock() and released by Unlock(); null if lock files aren't used
		std::unique_ptr<CDocumentLockFiles> m_pLockFiles;

	public:
		CFileLocker(const std::wstring& file, const std::wstring& fullName = L"");
		virtual ~CFileLocker();

		virtual bool Lock()   = 0;
		virtual bool Unlock() = 0;

		virtual bool StartWrite();
		virtual bool SeekFile(DWORD dwPosition) = 0;
		virtual bool Truncate(DWORD dwPosition) = 0;
		virtual bool WriteFile(const void* pData, DWORD dwBytesToWrite, DWORD& dwSizeWrite) = 0;

		virtual bool IsEmpty();

		// owner: set to the lock holder's name if the file is locked and lock files name one
		// foreign: found is set if the document itself isn't locked and only that lock file is in the way
		static LockType IsLocked(const std::wstring& file, std::wstring* owner = nullptr, ForeignLockFile* foreign = nullptr);
		// Removes the lock file IsLocked() returned in foreign, so that Lock() can take
		// the document. false, and nothing is removed, if by now the document itself is
		// locked or the lock file was written again.
		static bool RemoveForeignLockFile(const std::wstring& file, const ForeignLockFile& foreign);
		static CFileLocker* Create(const std::wstring& file, const std::wstring& fullName = L"");

		static bool IsHandled(const std::wstring& file);

		static bool RemoveRestrictionFlags(const std::wstring& file);
	};
}

#endif // FILELOCKER_H
