/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <cstdlib>
#include <memory>
#include <string>
#include <windows.h>
#include "../src/filelocker.h"
#include "../../../../core/DesktopEditor/common/File.h"
#include "../../../../core/DesktopEditor/common/Directory.h"

// File locking for local documents on Windows (src/filelocker.cpp,
// CFileLockerWin): the locker keeps the document open from Lock() to Unlock(),
// and a save opens the file at the path again and writes through that handle.

namespace {

// Points the directory junction `link` at `target`, replacing the folder it
// pointed at. Unlike a symbolic link, a junction needs no extra rights.
bool pointJunction(const std::wstring& link, const std::wstring& target)
{
    RemoveDirectoryW(link.c_str());
    const std::wstring command = L"mklink /J \"" + link + L"\" \"" + target + L"\" >nul";
    return 0 == _wsystem(command.c_str());
}

// What CAscApplicationManager_Private does with the locker to save a document
// (applicationmanager_p.h)
bool save(NSSystem::CFileLocker& locker, const std::string& data)
{
    const DWORD size = (DWORD)data.size();
    DWORD written = 0;
    locker.StartWrite();
    return locker.SeekFile(0) &&
           locker.WriteFile(data.c_str(), size, written) && size == written &&
           locker.SeekFile(size) && locker.Truncate(size);
}

// The document is opened through a junction, so that a test can put another
// file at its path while the locker holds it, as another computer can on a
// network share (save a new file under a temporary name and rename it over the
// document). On a local disk the rename fails while the locker holds the file.
class FileLockerWinTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_dir = NSFile::CFileBinary::CreateTempFileWithUniqueName(
            NSFile::CFileBinary::GetTempPath(), L"sdk_filelocker_test");
        ASSERT_FALSE(m_dir.empty());
        NSFile::CFileBinary::Remove(m_dir);
        ASSERT_TRUE(NSDirectory::CreateDirectory(m_dir));

        for (const wchar_t* folder : {L"opened", L"replaced"})
        {
            ASSERT_TRUE(NSDirectory::CreateDirectory(m_dir + L"\\" + folder));
            ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(m_dir + L"\\" + folder + L"\\report.docx", folder));
        }

        m_link = m_dir + L"\\share";
        ASSERT_TRUE(pointJunction(m_link, m_dir + L"\\opened"));
        m_file = m_link + L"\\report.docx";
    }

    void TearDown() override
    {
        // the junction only, not the folder it points at
        RemoveDirectoryW(m_link.c_str());
        NSDirectory::DeleteDirectory(m_dir);
    }

    std::string content(const std::wstring& folder) const
    {
        std::string text;
        NSFile::CFileBinary::ReadAllTextUtf8A(m_dir + L"\\" + folder + L"\\report.docx", text);
        return text;
    }

    std::wstring m_dir;
    std::wstring m_link;
    std::wstring m_file;
};

} // namespace

TEST_F(FileLockerWinTest, SaveWritesTheOpenedFile)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_NE(locker, nullptr);
    ASSERT_TRUE(locker->Lock());

    EXPECT_TRUE(locker->StartWrite());
    EXPECT_TRUE(save(*locker, "saved"));
    locker->Unlock();

    EXPECT_EQ(content(L"opened"), "saved");
    EXPECT_EQ(content(L"replaced"), "replaced");
}

// Other programs still can't write the document after a save
TEST_F(FileLockerWinTest, SaveKeepsTheDocumentLocked)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_NE(locker, nullptr);
    ASSERT_TRUE(locker->Lock());

    EXPECT_TRUE(save(*locker, "saved"));

    HANDLE other = CreateFileW(m_file.c_str(), GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               NULL, OPEN_EXISTING, 0, NULL);
    const DWORD error = GetLastError();
    EXPECT_EQ(other, INVALID_HANDLE_VALUE);
    EXPECT_EQ(error, (DWORD)ERROR_SHARING_VIOLATION);
    if (INVALID_HANDLE_VALUE != other)
        CloseHandle(other);
    locker->Unlock();

    EXPECT_EQ(content(L"opened"), "saved");
}

// Euro-Office/DesktopEditors#532: the save went to the file the locker still
// held, and was lost when the document was closed. A junction on the local disk
// stands in for the share.
TEST_F(FileLockerWinTest, SaveWritesTheFileThatReplacedTheOpenedOne)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_NE(locker, nullptr);
    ASSERT_TRUE(locker->Lock());

    ASSERT_TRUE(pointJunction(m_link, m_dir + L"\\replaced"));

    EXPECT_TRUE(locker->StartWrite());
    EXPECT_TRUE(save(*locker, "saved"));
    locker->Unlock();

    EXPECT_EQ(content(L"replaced"), "saved");
    EXPECT_EQ(content(L"opened"), "opened");
}

// With no file at the path any more, the save fails instead of going to the
// file the locker held
TEST_F(FileLockerWinTest, SaveFailsWhenNoFileIsAtThePath)
{
    ASSERT_TRUE(NSDirectory::CreateDirectory(m_dir + L"\\empty"));

    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_NE(locker, nullptr);
    ASSERT_TRUE(locker->Lock());

    ASSERT_TRUE(pointJunction(m_link, m_dir + L"\\empty"));

    EXPECT_FALSE(locker->StartWrite());
    EXPECT_FALSE(save(*locker, "saved"));
    locker->Unlock();

    EXPECT_EQ(content(L"opened"), "opened");
    EXPECT_FALSE(NSFile::CFileBinary::Exists(m_dir + L"\\empty\\report.docx"));
}
