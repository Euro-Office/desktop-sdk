/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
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

// fcntl locks belong to a process and don't conflict with its own, so only
// another process can see ours. 1: it sees a write lock, 0: it doesn't,
// anything else: the check itself failed.
int otherProcessSeesWriteLock(const std::wstring& file)
{
    const std::string fileA = U_TO_UTF8(file);
    const pid_t pid = fork();
    if (0 == pid)
    {
        const int fd = open(fileA.c_str(), O_RDONLY);
        struct flock lock = {};
        lock.l_type = F_WRLCK;
        lock.l_whence = SEEK_SET;
        if (-1 == fd || -1 == fcntl(fd, F_GETLK, &lock))
            _exit(2);
        _exit(F_UNLCK == lock.l_type ? 0 : 1);
    }
    if (-1 == pid)
        return -1;

    int status = 0;
    if (pid != waitpid(pid, &status, 0) || !WIFEXITED(status))
        return -1;
    return WEXITSTATUS(status);
}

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

TEST_F(FileLockerTest, LockHoldsAnFcntlLockAgainstOtherProcesses)
{
    // macOS used to get CFileLockerEmpty, which only kept the file open
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_TRUE(locker->Lock());
    EXPECT_EQ(otherProcessSeesWriteLock(m_file), 1);

    ASSERT_TRUE(locker->Unlock());
    EXPECT_EQ(otherProcessSeesWriteLock(m_file), 0);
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

TEST_F(FileLockerTest, FullNameEscapingIsLibreOfficeCompatible)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"Doe, Jane; Sales\\IT"));
    ASSERT_TRUE(locker->Lock());

    EXPECT_EQ(lockFileContent().rfind("Doe\\, Jane\\; Sales\\\\IT,", 0), 0u) << lockFileContent();
}

TEST_F(FileLockerTest, OwnLockFileWithEscapedFullNameDoesNotCountAsLocked)
{
    // Load() must skip the escaped comma, or the user field shifts and
    // the lock no longer matches this user
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"Doe, Jane"));
    ASSERT_TRUE(locker->Lock());

    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file), NSSystem::LockType::ltNone);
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

// Writes the whole file the way CLocalFileLocker::SaveFile does
static bool saveThroughLocker(NSSystem::CFileLocker& locker, const std::string& content)
{
    if (!locker.StartWrite() || !locker.SeekFile(0))
        return false;

    DWORD written = 0;
    if (!locker.WriteFile(content.data(), (DWORD)content.size(), written) || written != content.size())
        return false;

    locker.SeekFile((DWORD)content.size());
    return locker.Truncate((DWORD)content.size());
}

TEST_F(FileLockerTest, SaveWritesTheWholeFile)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_TRUE(locker->Lock());

    // shorter than the content: the old tail must go
    ASSERT_TRUE(saveThroughLocker(*locker, "new"));

    std::string content;
    ASSERT_TRUE(NSFile::CFileBinary::ReadAllTextUtf8A(m_file, content));
    EXPECT_EQ(content, "new");
}

// Sync clients (Nextcloud, OneDrive, ...) update a file by putting a new one
// in its place. Saving afterwards must write the file now at the path, not
// the replaced one the locker opened.
TEST_F(FileLockerTest, SaveWritesAFileReplacedSinceLocking)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_TRUE(locker->Lock());

    const std::wstring replacement = m_dir + L"/.report.docx.sync";
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(replacement, L"synced content"));
    ASSERT_EQ(rename(U_TO_UTF8(replacement).c_str(), U_TO_UTF8(m_file).c_str()), 0);

    ASSERT_TRUE(saveThroughLocker(*locker, "saved"));

    std::string content;
    ASSERT_TRUE(NSFile::CFileBinary::ReadAllTextUtf8A(m_file, content));
    EXPECT_EQ(content, "saved");
    EXPECT_TRUE(NSSystem::CFileLocker::IsHandled(m_file));

    ASSERT_TRUE(locker->Unlock());
    EXPECT_FALSE(NSFile::CFileBinary::Exists(lockFile()));
}
