/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <algorithm>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include "../src/filelocker.h"
#include "../../../../core/DesktopEditor/common/File.h"
#include "../../../../core/DesktopEditor/common/Directory.h"

// File locking for local documents on Linux (src/filelocker.cpp): an fcntl
// write lock plus a LibreOffice-compatible ".~lock.<name>#" file, which is
// what other users and other office suites see.

namespace {

class FileLockerTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_dir = NSFile::CFileBinary::CreateTempFileWithUniqueName(
            NSFile::CFileBinary::GetTempPath(), L"sdk_filelocker_test");
        ASSERT_FALSE(m_dir.empty());
        NSFile::CFileBinary::Remove(m_dir);
        ASSERT_TRUE(NSDirectory::CreateDirectory(m_dir));

        m_file = m_dir + L"/report.docx";
        ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(m_file, L"content"));
    }

    void TearDown() override
    {
        NSDirectory::DeleteDirectory(m_dir);
    }

    std::wstring lockFile() const
    {
        return m_dir + L"/.~lock.report.docx#";
    }

    std::string lockFileContent() const
    {
        std::string content;
        NSFile::CFileBinary::ReadAllTextUtf8A(lockFile(), content);
        return content;
    }

    std::wstring m_dir;
    std::wstring m_file;
};

} // namespace

TEST_F(FileLockerTest, LockWritesALockFileAndUnlockRemovesIt)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_NE(locker, nullptr);

    ASSERT_TRUE(locker->Lock());
    EXPECT_TRUE(NSFile::CFileBinary::Exists(lockFile()));
    EXPECT_EQ(locker->m_sLockFilePath, lockFile());
    EXPECT_TRUE(NSSystem::CFileLocker::IsHandled(m_file));

    ASSERT_TRUE(locker->Unlock());
    EXPECT_FALSE(NSFile::CFileBinary::Exists(lockFile()));
    EXPECT_FALSE(NSSystem::CFileLocker::IsHandled(m_file));
}

TEST_F(FileLockerTest, LockFileUsesTheLibreOfficeFormat)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_TRUE(locker->Lock());

    // "full name,user,host,dd.mm.yyyy hh:mm,user dir;". Without a name from
    // the caller the full name is the login name.
    std::string content;
    ASSERT_TRUE(NSFile::CFileBinary::ReadAllTextUtf8A(lockFile(), content));
    ASSERT_FALSE(content.empty());
    EXPECT_EQ(content.back(), ';');
    EXPECT_EQ(std::count(content.begin(), content.end(), ','), 4);

    const std::string::size_type comma1 = content.find(',');
    const std::string::size_type comma2 = content.find(',', comma1 + 1);
    EXPECT_EQ(content.substr(0, comma1), content.substr(comma1 + 1, comma2 - comma1 - 1)) << content;
}

TEST_F(FileLockerTest, LockFileStartsWithTheGivenFullName)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"Jane Doe"));
    ASSERT_TRUE(locker->Lock());

    const std::string content = lockFileContent();
    EXPECT_EQ(content.rfind("Jane Doe,", 0), 0u) << content;
    EXPECT_EQ(std::count(content.begin(), content.end(), ','), 4) << content;
    EXPECT_EQ(content.back(), ';');
}

TEST_F(FileLockerTest, NonAsciiFullNameIsWrittenAsUtf8)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"J\u00FCrgen M\u00FCller"));
    ASSERT_TRUE(locker->Lock());

    EXPECT_EQ(lockFileContent().rfind("J\xC3\xBCrgen M\xC3\xBCller,", 0), 0u) << lockFileContent();
}

TEST_F(FileLockerTest, CommaInFullNameDoesNotAddAField)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"Doe, Jane"));
    ASSERT_TRUE(locker->Lock());

    const std::string content = lockFileContent();
    EXPECT_EQ(std::count(content.begin(), content.end(), ','), 4) << content;
}

TEST_F(FileLockerTest, OwnLockFileWithAnotherFullNameDoesNotCountAsLocked)
{
    // A lock file left by this user under an earlier name, e.g. before they
    // renamed themselves in the app's settings
    std::string staleLock;
    {
        std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"Old Name"));
        ASSERT_TRUE(locker->Lock());
        staleLock = lockFileContent();
        ASSERT_TRUE(locker->Unlock());
    }
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(), UTF8_TO_U(staleLock)));

    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file), NSSystem::LockType::ltNone);

    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"New Name"));
    ASSERT_TRUE(locker->Lock());
    EXPECT_EQ(lockFileContent().rfind("New Name,", 0), 0u) << lockFileContent();
}

TEST_F(FileLockerTest, OwnLockFileDoesNotCountAsLocked)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_TRUE(locker->Lock());

    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file), NSSystem::LockType::ltNone);
}

TEST_F(FileLockerTest, UnlockedFileIsNotLocked)
{
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file), NSSystem::LockType::ltNone);
}

TEST_F(FileLockerTest, LockFileOfAnotherUserLocksTheFile)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(),
        L",someone-else,other-host,01.01.2026 10:00,/home/someone-else/.config;"));

    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file), NSSystem::LockType::ltLocked);

    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    EXPECT_FALSE(locker->Lock());
    // the other user's lock file stays
    EXPECT_TRUE(NSFile::CFileBinary::Exists(lockFile()));
}

TEST_F(FileLockerTest, LibreOfficeLockFileWithFullNameLocksTheFile)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(),
        L"Jane Doe,jdoe,other-host,01.01.2026 10:00,/home/jdoe/.config/libreoffice/4;"));

    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file), NSSystem::LockType::ltLocked);

    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"Me"));
    EXPECT_FALSE(locker->Lock());
    EXPECT_EQ(lockFileContent().rfind("Jane Doe,", 0), 0u);
}

TEST_F(FileLockerTest, ReadOnlyFileIsReportedAsReadOnly)
{
    if (geteuid() == 0)
        GTEST_SKIP() << "root can write to read-only files";

    const std::string fileA = U_TO_UTF8(m_file);
    ASSERT_EQ(chmod(fileA.c_str(), S_IRUSR), 0);

    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file), NSSystem::LockType::ltReadOnly);

    EXPECT_TRUE(NSSystem::CFileLocker::RemoveRestrictionFlags(m_file));
    EXPECT_EQ(access(fileA.c_str(), W_OK), 0);
}
