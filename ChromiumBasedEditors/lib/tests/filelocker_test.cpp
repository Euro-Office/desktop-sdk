/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <algorithm>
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

// Writing through GIO (LockFileAccess::Gio). GIO also handles local paths, so
// these run in the same temporary folder as the local-file tests. GIO is only
// built on Linux (LOCKER_USE_GIO in filelocker.cpp).
#if defined(_LINUX) && !defined(_MAC)

TEST_F(FileLockerTest, LockFileRecordIsWrittenThroughGio)
{
    NSSystem::CLockFileLibre record(m_file, NSSystem::LockFileAccess::Gio, L"Jane Doe");
    ASSERT_TRUE(record.Write(NSSystem::LockFileWrite::Replace));

    const std::string content = lockFileContent();
    EXPECT_EQ(content.rfind("Jane Doe,", 0), 0u) << content;
    EXPECT_EQ(std::count(content.begin(), content.end(), ','), 4) << content;
    EXPECT_EQ(content.back(), ';');
}

TEST_F(FileLockerTest, GioReplacesAnOldLockFileRecord)
{
    // An old lock file of ours, e.g. left behind by a crash
    {
        NSSystem::CLockFileLibre record(m_file, NSSystem::LockFileAccess::Gio, L"Old Name");
        ASSERT_TRUE(record.Write(NSSystem::LockFileWrite::Replace));
    }

    NSSystem::CLockFileLibre record(m_file, NSSystem::LockFileAccess::Gio, L"New Name");
    ASSERT_TRUE(record.Write(NSSystem::LockFileWrite::Replace));

    EXPECT_EQ(lockFileContent().rfind("New Name,", 0), 0u) << lockFileContent();
}

TEST_F(FileLockerTest, GioLockFileOfAUriDocumentIsNextToIt)
{
    // The URI's name is escaped, and the lock file name ends in '#': the lock
    // file must still be the one LibreOffice uses, under the display name
    const std::wstring document = m_dir + L"/my report.docx";
    const std::wstring lock = m_dir + L"/.~lock.my report.docx#";
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(document, L"content"));

    NSSystem::CLockFileLibre record(L"file://" + m_dir + L"/my%20report.docx", NSSystem::LockFileAccess::Gio, L"Me");
    ASSERT_EQ(record.Take(), NSSystem::LockFileOwner::Us);
    EXPECT_TRUE(NSFile::CFileBinary::Exists(lock));

    record.Release();
    EXPECT_FALSE(NSFile::CFileBinary::Exists(lock));
}

#endif

// Taking and releasing the lock file without touching someone else's

namespace {

const wchar_t* const kForeignLock = L",someone-else,other-host,01.01.2026 10:00,/home/someone-else/.config;";

class LockFileTakeoverTest : public FileLockerTest, public ::testing::WithParamInterface<NSSystem::LockFileAccess>
{
protected:
    NSSystem::CLockFileLibre ourRecord(const std::wstring& fullName = L"Me") const
    {
        // Through GIO as a URI, which local file calls can't open: so every read,
        // check and removal must go through GIO, as for e.g. an smb:// document
        const std::wstring document = (NSSystem::LockFileAccess::Gio == GetParam()) ? L"file://" + m_file : m_file;
        return NSSystem::CLockFileLibre(document, GetParam(), fullName);
    }
};

std::string accessName(const ::testing::TestParamInfo<NSSystem::LockFileAccess>& info)
{
    switch (info.param)
    {
    case NSSystem::LockFileAccess::Local: return "Local";
    case NSSystem::LockFileAccess::Gio:   return "Gio";
    }
    return "Unknown";
}

} // namespace

TEST_P(LockFileTakeoverTest, CreateNewDoesNotOverwriteAnExistingFile)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(), kForeignLock));
    const std::string before = lockFileContent();

    NSSystem::CLockFileLibre record = ourRecord();
    EXPECT_FALSE(record.Write(NSSystem::LockFileWrite::CreateNew));
    EXPECT_EQ(lockFileContent(), before);
}

TEST_P(LockFileTakeoverTest, CreateNewCreatesAMissingFile)
{
    NSSystem::CLockFileLibre record = ourRecord(L"Jane Doe");
    ASSERT_TRUE(record.Write(NSSystem::LockFileWrite::CreateNew));
    EXPECT_EQ(lockFileContent().rfind("Jane Doe,", 0), 0u) << lockFileContent();
}

TEST_P(LockFileTakeoverTest, SomeoneElsesLockFileIsNotTaken)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(), kForeignLock));
    const std::string before = lockFileContent();

    NSSystem::CLockFileLibre record = ourRecord();
    EXPECT_EQ(record.Take(), NSSystem::LockFileOwner::SomeoneElse);
    EXPECT_EQ(lockFileContent(), before);

    // and releasing doesn't delete it
    record.Release();
    EXPECT_EQ(lockFileContent(), before);
}

TEST_P(LockFileTakeoverTest, OurOldLockFileIsTakenAndUpdated)
{
    NSSystem::CLockFileLibre old = ourRecord(L"Old Name");
    ASSERT_TRUE(old.Write(NSSystem::LockFileWrite::CreateNew));

    NSSystem::CLockFileLibre record = ourRecord(L"New Name");
    EXPECT_EQ(record.Take(), NSSystem::LockFileOwner::Us);
    EXPECT_EQ(lockFileContent().rfind("New Name,", 0), 0u) << lockFileContent();

    record.Release();
    EXPECT_FALSE(NSFile::CFileBinary::Exists(lockFile()));
}

TEST_P(LockFileTakeoverTest, NoLockFileWhereNoneCanBeWritten)
{
    if (geteuid() == 0)
        GTEST_SKIP() << "root can write to read-only folders";

    const std::string dirA = U_TO_UTF8(m_dir);
    ASSERT_EQ(chmod(dirA.c_str(), S_IRUSR | S_IXUSR), 0);

    NSSystem::CLockFileLibre record = ourRecord();
    EXPECT_EQ(record.Take(), NSSystem::LockFileOwner::None);
    EXPECT_FALSE(record.Exists());

    ASSERT_EQ(chmod(dirA.c_str(), S_IRWXU), 0);
}

TEST_P(LockFileTakeoverTest, ReleaseKeepsALockFileOurOtherInstanceRewrote)
{
    // Release compares the bytes we wrote, not just user, host and user dir
    NSSystem::CLockFileLibre first = ourRecord(L"First");
    ASSERT_EQ(first.Take(), NSSystem::LockFileOwner::Us);

    NSSystem::CLockFileLibre second = ourRecord(L"Second");
    ASSERT_EQ(second.Take(), NSSystem::LockFileOwner::Us);

    first.Release();
    EXPECT_EQ(lockFileContent().rfind("Second,", 0), 0u) << lockFileContent();
}

TEST_P(LockFileTakeoverTest, UnreadableLockFileIsSomeoneElses)
{
    // none of its fields may be taken for ours
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(), L"garbage"));
    EXPECT_EQ(ourRecord().GetOwner(), NSSystem::LockFileOwner::SomeoneElse);
}

INSTANTIATE_TEST_SUITE_P(Access, LockFileTakeoverTest,
#if defined(_LINUX) && !defined(_MAC)
                         ::testing::Values(NSSystem::LockFileAccess::Local, NSSystem::LockFileAccess::Gio),
#else
                         ::testing::Values(NSSystem::LockFileAccess::Local),
#endif
                         accessName);

TEST_F(FileLockerTest, UnlockKeepsALockFileSomeoneElseWroteWhileWeHadTheFileOpen)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_TRUE(locker->Lock());

    // e.g. another app's "open anyway" took the lock over
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(), kForeignLock));
    const std::string theirs = lockFileContent();

    ASSERT_TRUE(locker->Unlock());
    EXPECT_EQ(lockFileContent(), theirs);
}
