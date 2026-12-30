/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <algorithm>
#include <csignal>
#include <memory>
#include <string>
#include <vector>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../src/filelocker.h"
#include "../../../../core/DesktopEditor/common/File.h"
#include "../../../../core/DesktopEditor/common/Directory.h"
#include "../../../../core/DesktopEditor/common/SystemUtils.h"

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

// Asks from another process, as another program would. 1: it sees a write lock, 0: it doesn't,
// anything else: the check itself failed. length: how much of the file to
// check from its start, 0 is all of it.
int otherProcessSeesWriteLock(const std::wstring& file, off_t length = 0)
{
    const std::string fileA = U_TO_UTF8(file);
    const pid_t pid = fork();
    if (0 == pid)
    {
        const int fd = open(fileA.c_str(), O_RDONLY);
        struct flock lock = {};
        lock.l_type = F_WRLCK;
        lock.l_whence = SEEK_SET;
        lock.l_len = length;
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

// Another process that holds an fcntl lock on the file, as another program would,
// until release() or the end of the test
class LockingProcess
{
public:
    explicit LockingProcess(const std::wstring& file)
    {
        const std::string fileA = U_TO_UTF8(file);
        int ready[2], done[2];
        if (0 != pipe(ready) || 0 != pipe(done))
            return;
        m_pid = fork();
        if (0 == m_pid)
        {
            close(done[1]);
            const int fd = open(fileA.c_str(), O_WRONLY);
            struct flock lock = {};
            lock.l_type = F_WRLCK;
            lock.l_whence = SEEK_SET;
            char c = (-1 != fd && 0 == fcntl(fd, F_SETLK, &lock)) ? 1 : 0;
            if (1 != write(ready[1], &c, 1))
                _exit(1);
            // until the test closes its end
            _exit(0 == read(done[0], &c, 1) ? 0 : 1);
        }
        close(ready[1]);
        close(done[0]);
        m_done = done[1];
        char c = 0;
        m_locked = 1 == read(ready[0], &c, 1) && 1 == c;
        close(ready[0]);
    }
    ~LockingProcess() { release(); }

    bool hasLock() const { return m_locked; }

    void release()
    {
        if (-1 == m_done)
            return;
        close(m_done);
        m_done = -1;
        if (0 < m_pid)
            waitpid(m_pid, nullptr, 0);
    }

private:
    pid_t m_pid = -1;
    int m_done = -1;
    bool m_locked = false;
};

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

TEST_F(FileLockerTest, LockLeavesTheContentUnlocked)
{
    // An SMB server enforces a lock on the content against every reader, and
    // against our own save if Linux sends it under another process id
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_TRUE(locker->Lock());
    EXPECT_EQ(otherProcessSeesWriteLock(m_file, (off_t)1 << 40), 0);
    EXPECT_EQ(otherProcessSeesWriteLock(m_file), 1);
}

TEST_F(FileLockerTest, FcntlLockOfAnotherProcessLocksTheFile)
{
    // e.g. a second instance of ours: its lock file looks like our own, so only
    // the fcntl lock tells. Taken directly here, so there's no lock file at all.
    LockingProcess other(m_file);
    ASSERT_TRUE(other.hasLock());
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file), NSSystem::LockType::ltLocked);
    // refused right away, not waiting for the other process
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    EXPECT_FALSE(locker->Lock());
    EXPECT_FALSE(NSSystem::CFileLocker::IsHandled(m_file));
    EXPECT_FALSE(NSFile::CFileBinary::Exists(lockFile()));

    other.release();
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file), NSSystem::LockType::ltNone);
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

TEST_F(FileLockerTest, WritableFileThatWontOpenForWritingIsLocked)
{
    // On an SMB share Word's share mode does this to a document it has open;
    // a folder passes access(W_OK) and won't open for writing either
    const std::wstring folder = m_dir + L"/open-in-word.docx";
    ASSERT_TRUE(NSDirectory::CreateDirectory(folder));

    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(folder), NSSystem::LockType::ltLocked);
}

TEST_F(FileLockerTest, MissingFileIsNotLocked)
{
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_dir + L"/missing.docx"), NSSystem::LockType::ltNone);
}

// Closing any descriptor of a file drops all of a process's fcntl locks on it,
// so checking a document we have open must not open it
TEST_F(FileLockerTest, CheckingAFileWeHoldKeepsOurLock)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_TRUE(locker->Lock());

    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file), NSSystem::LockType::ltNone);
    EXPECT_EQ(otherProcessSeesWriteLock(m_file), 1);

    // the same file by another path
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_dir + L"/./report.docx"), NSSystem::LockType::ltNone);
    EXPECT_EQ(otherProcessSeesWriteLock(m_file), 1);
    EXPECT_TRUE(NSFile::CFileBinary::Exists(lockFile()));
}

TEST_F(FileLockerTest, DocumentWeHoldIsKnownWithoutAskingForItsPath)
{
    // Its path can be on a share that is gone, where stat hangs. Here it's gone
    // because the file was renamed.
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_TRUE(locker->Lock());

    const std::wstring renamed = m_dir + L"/renamed.docx";
    ASSERT_EQ(rename(U_TO_UTF8(m_file).c_str(), U_TO_UTF8(renamed).c_str()), 0);
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(renamed), NSSystem::LockType::ltNone);
}

TEST_F(FileLockerTest, LockSurvivesOtherUsesOfTheDocumentInOurProcess)
{
    // e.g. making a backup copy or hashing it. A plain fcntl lock is dropped when
    // any descriptor of the file is closed.
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_TRUE(locker->Lock());

    std::string content;
    ASSERT_TRUE(NSFile::CFileBinary::ReadAllTextUtf8A(m_file, content));
    EXPECT_EQ(otherProcessSeesWriteLock(m_file), 1);

    const std::wstring renamed = m_dir + L"/renamed.docx";
    ASSERT_EQ(rename(U_TO_UTF8(m_file).c_str(), U_TO_UTF8(renamed).c_str()), 0);
    ASSERT_TRUE(NSFile::CFileBinary::ReadAllTextUtf8A(renamed, content));
    EXPECT_EQ(otherProcessSeesWriteLock(renamed), 1);
}

TEST_F(FileLockerTest, SecondLockerOfOurProcessIsRefusedAndKeepsTheFirst)
{
    std::unique_ptr<NSSystem::CFileLocker> first(NSSystem::CFileLocker::Create(m_file));
    std::unique_ptr<NSSystem::CFileLocker> second(NSSystem::CFileLocker::Create(m_file));
    ASSERT_TRUE(first->Lock());
    EXPECT_FALSE(second->Lock());
    second.reset();

    EXPECT_TRUE(NSSystem::CFileLocker::IsHandled(m_file));
    EXPECT_TRUE(NSFile::CFileBinary::Exists(lockFile()));
    EXPECT_EQ(otherProcessSeesWriteLock(m_file), 1);
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file), NSSystem::LockType::ltNone);
}

TEST_F(FileLockerTest, ProgramWeStartedDoesNotKeepTheLock)
{
    // We crash while a converter we started still runs
    int out[2];
    ASSERT_EQ(pipe(out), 0);
    ASSERT_EQ(fcntl(out[1], F_SETFD, FD_CLOEXEC), 0);
    const pid_t pid = fork();
    ASSERT_NE(pid, -1);
    if (0 == pid)
    {
        std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
        const bool locked = locker->Lock();
        const pid_t program = fork();
        if (0 == program)
        {
            execlp("sleep", "sleep", "30", (char*)nullptr);
            _exit(1);
        }
        const ssize_t n = write(out[1], &program, sizeof(program));
        _exit(locked && n == sizeof(program) ? 0 : 1);
    }

    close(out[1]);
    int status = -1;
    waitpid(pid, &status, 0);
    pid_t program = -1;
    ASSERT_EQ(read(out[0], &program, sizeof(program)), (ssize_t)sizeof(program));
    char end;
    EXPECT_EQ(read(out[0], &end, 1), 0);    // the pipe ends when sleep has replaced the fork
    EXPECT_EQ(status, 0);
    EXPECT_EQ(otherProcessSeesWriteLock(m_file), 0);
    kill(program, SIGKILL);
    close(out[0]);
}

TEST_F(FileLockerTest, LockFailsWhenTheFileWontOpenForWriting)
{
    // a folder passes access(W_OK) and won't open for writing, as a document
    // Word has open on an SMB share
    const std::wstring folder = m_dir + L"/open-in-word.docx";
    ASSERT_TRUE(NSDirectory::CreateDirectory(folder));

    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(folder));
    EXPECT_FALSE(locker->Lock());
    EXPECT_FALSE(NSFile::CFileBinary::Exists(m_dir + L"/.~lock.open-in-word.docx#"));
    EXPECT_FALSE(NSSystem::CFileLocker::IsHandled(folder));
}

TEST_F(FileLockerTest, LockFailsOnAMissingFile)
{
    const std::wstring missing = m_dir + L"/missing.docx";
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(missing));
    EXPECT_FALSE(locker->Lock());
    EXPECT_FALSE(NSFile::CFileBinary::Exists(m_dir + L"/.~lock.missing.docx#"));
}

// The lock holder's name, as IsLocked reports it

TEST_F(FileLockerTest, OwnerIsTheFullNameInTheLockFile)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(),
        L"Jane Doe,jdoe,other-host,01.01.2026 10:00,/home/jdoe/.config/libreoffice/4;"));

    std::wstring owner;
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file, &owner), NSSystem::LockType::ltLocked);
    EXPECT_EQ(owner, L"Jane Doe");
}

TEST_F(FileLockerTest, OwnerFullNameIsUnescaped)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(),
        L"Doe\\, Jane\\; Sales\\\\IT,jdoe,other-host,01.01.2026 10:00,/home/jdoe/.config;"));

    std::wstring owner;
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file, &owner), NSSystem::LockType::ltLocked);
    EXPECT_EQ(owner, L"Doe, Jane; Sales\\IT");
}

TEST_F(FileLockerTest, OwnerFallsBackToTheLoginNameInTheLockFile)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(),
        L",someone-else,other-host,01.01.2026 10:00,/home/someone-else/.config;"));

    std::wstring owner;
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file, &owner), NSSystem::LockType::ltLocked);
    EXPECT_EQ(owner, L"someone-else");
}

TEST_F(FileLockerTest, OwnerIsTrimmed)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(),
        L"  Jane Doe\t,someone-else,other-host,01.01.2026 10:00,/home/someone-else/.config;"));

    std::wstring owner;
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file, &owner), NSSystem::LockType::ltLocked);
    EXPECT_EQ(owner, L"Jane Doe");
}

TEST_F(FileLockerTest, BlankFullNameFallsBackToTheLoginName)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(),
        L"   ,someone-else,other-host,01.01.2026 10:00,/home/someone-else/.config;"));

    std::wstring owner;
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file, &owner), NSSystem::LockType::ltLocked);
    EXPECT_EQ(owner, L"someone-else");
}

TEST_F(FileLockerTest, OwnerFileUserNameIsTrimmed)
{
    // see OwnerIsTheUserNameInTheOwnerFile
    NSFile::CFileBinary::Remove(m_file);
    ASSERT_TRUE(NSDirectory::CreateDirectory(m_file));
    ASSERT_TRUE(NSSystem::CLockFileMs(m_file, NSSystem::LockFileAccess::Local, L" Max Mustermann ").Write(NSSystem::LockFileWrite::Replace));

    std::wstring owner;
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file, &owner), NSSystem::LockType::ltLocked);
    EXPECT_EQ(owner, L"Max Mustermann");
}

TEST_F(FileLockerTest, OwnerIsTheUserNameInTheOwnerFile)
{
    // An owner file alone doesn't lock; the document also has to refuse opening for
    // writing, as one Word has open on an SMB share. A folder does that too.
    NSFile::CFileBinary::Remove(m_file);
    ASSERT_TRUE(NSDirectory::CreateDirectory(m_file));
    ASSERT_TRUE(NSSystem::CLockFileMs(m_file, NSSystem::LockFileAccess::Local, L"Max Mustermann").Write(NSSystem::LockFileWrite::Replace));

    std::wstring owner;
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file, &owner), NSSystem::LockType::ltLocked);
    EXPECT_EQ(owner, L"Max Mustermann");
}

TEST_F(FileLockerTest, UnlockedFileHasNoOwner)
{
    std::wstring owner = L"stale";
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file, &owner), NSSystem::LockType::ltNone);
    EXPECT_TRUE(owner.empty());
}

TEST_F(FileLockerTest, OwnLockFileGivesNoOwner)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"Me"));
    ASSERT_TRUE(locker->Lock());

    std::wstring owner = L"stale";
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file, &owner), NSSystem::LockType::ltNone);
    EXPECT_TRUE(owner.empty());
}

// Microsoft Office owner files ("~$<name>"), see CLockFileMs

namespace {

class LockFileMsTest : public FileLockerTest
{
protected:
    std::wstring doc(const std::wstring& name) const
    {
        return m_dir + L"/" + name;
    }

    std::wstring ownerFile(const std::wstring& docName) const
    {
        return NSSystem::CLockFileMs(doc(docName)).GetPath();
    }

    bool write(const std::wstring& docName, const std::wstring& userName,
               NSSystem::LockFileAccess access = NSSystem::LockFileAccess::Local) const
    {
        const std::wstring document = (NSSystem::LockFileAccess::Gio == access) ? L"file://" + doc(docName) : doc(docName);
        return NSSystem::CLockFileMs(document, access, userName).Write(NSSystem::LockFileWrite::Replace);
    }

    std::vector<unsigned char> readBytes(const std::wstring& path) const
    {
        std::vector<unsigned char> bytes;
        NSFile::CFileBinary oFile;
        if (!oFile.OpenFile(path))
            return bytes;
        bytes.resize((size_t)oFile.GetFileSize());
        DWORD dwRead = 0;
        oFile.ReadFile(bytes.data(), (DWORD)bytes.size(), dwRead);
        bytes.resize(dwRead);
        return bytes;
    }

    void writeBytes(const std::wstring& path, const std::vector<unsigned char>& bytes) const
    {
        NSFile::CFileBinary oFile;
        ASSERT_TRUE(oFile.CreateFile(path));
        oFile.WriteFile(bytes.data(), (DWORD)bytes.size());
        oFile.CloseFile();
    }

    std::wstring roundTrip(const std::wstring& docName, const std::wstring& userName) const
    {
        NSSystem::CLockFileMs owner(doc(docName), NSSystem::LockFileAccess::Local, userName);
        EXPECT_TRUE(owner.Write(NSSystem::LockFileWrite::Replace));
        std::wstring result;
        EXPECT_TRUE(owner.ReadUserName(result));
        return result;
    }
};

} // namespace

TEST_F(LockFileMsTest, WordDropsTheStartOfLongerNames)
{
    // name without extension: 6 characters - kept, 7 - drop 1, 8 or more - drop 2
    EXPECT_EQ(ownerFile(L"Report.docx"), doc(L"~$Report.docx"));
    EXPECT_EQ(ownerFile(L"Minutes.docx"), doc(L"~$inutes.docx"));
    EXPECT_EQ(ownerFile(L"Quarterly.docx"), doc(L"~$arterly.docx"));
    EXPECT_EQ(ownerFile(L"Quarterly.rtf"), doc(L"~$arterly.rtf"));
    EXPECT_EQ(ownerFile(L"Notes.odt"), doc(L"~$Notes.odt"));
}

TEST_F(LockFileMsTest, ExcelAndPowerPointKeepTheWholeName)
{
    EXPECT_EQ(ownerFile(L"Quarterly.xlsx"), doc(L"~$Quarterly.xlsx"));
    EXPECT_EQ(ownerFile(L"Quarterly.ods"), doc(L"~$Quarterly.ods"));
    EXPECT_EQ(ownerFile(L"Quarterly.pptx"), doc(L"~$Quarterly.pptx"));
    EXPECT_EQ(ownerFile(L"Quarterly.odp"), doc(L"~$Quarterly.odp"));
}

TEST_F(LockFileMsTest, ExtensionIsMatchedCaseInsensitively)
{
    EXPECT_EQ(ownerFile(L"QUARTERLY.DOCX"), doc(L"~$ARTERLY.DOCX"));
    EXPECT_TRUE(NSSystem::CLockFileMs::IsSupported(doc(L"Budget.XlSx")));
}

TEST_F(LockFileMsTest, UnsupportedFormatsGetNoOwnerFile)
{
    // Only formats that Euro-Office saves back in place and LibreOffice writes
    // owner files for: whether Office writes them for the others isn't confirmed
    for (const wchar_t* name : { L"Budget.xls", L"Report.doc", L"Report.docm", L"Report.dotx", L"Notes.txt",
                                 L"Page.html", L"Budget.xlsm", L"Budget.xltx", L"Budget.xlsb", L"Budget.csv",
                                 L"Slides.ppt", L"Slides.ppsx", L"Slides.potx", L"Scan.pdf", L"README" })
    {
        EXPECT_FALSE(NSSystem::CLockFileMs::IsSupported(doc(name))) << U_TO_UTF8(std::wstring(name));
        EXPECT_TRUE(ownerFile(name).empty()) << U_TO_UTF8(std::wstring(name));
        EXPECT_FALSE(write(name, L"Jane Doe")) << U_TO_UTF8(std::wstring(name));
    }
}

TEST_F(LockFileMsTest, WordLayout)
{
    ASSERT_TRUE(write(L"Report.docx", L"Jane Doe"));
    const std::vector<unsigned char> b = readBytes(doc(L"~$Report.docx"));

    ASSERT_EQ(b.size(), 162u);
    EXPECT_EQ(b[0], 8);
    EXPECT_EQ(std::string(b.begin() + 1, b.begin() + 9), "Jane Doe");
    for (size_t i = 9; i < 54; ++i)
        EXPECT_EQ(b[i], 0) << i;
    EXPECT_EQ(b[54], 8);
    EXPECT_EQ(b[55], 0);
    EXPECT_EQ(b[56], 'J');
    EXPECT_EQ(b[57], 0);
    EXPECT_EQ(b[70], 'e');
    EXPECT_EQ(b[71], 0);
    for (size_t i = 72; i < b.size(); ++i)
        EXPECT_EQ(b[i], 0) << i;
}

TEST_F(LockFileMsTest, ExcelLayout)
{
    ASSERT_TRUE(write(L"Budget.xlsx", L"Jane Doe"));
    const std::vector<unsigned char> b = readBytes(doc(L"~$Budget.xlsx"));

    ASSERT_EQ(b.size(), 165u);
    EXPECT_EQ(b[0], 8);
    EXPECT_EQ(std::string(b.begin() + 1, b.begin() + 9), "Jane Doe");
    for (size_t i = 9; i <= 54; ++i)
        EXPECT_EQ(b[i], 0x20) << i;
    EXPECT_EQ(b[55], 8);
    EXPECT_EQ(b[56], 0);
    EXPECT_EQ(b[57], 'J');
    EXPECT_EQ(b[58], 0);
    EXPECT_EQ(b[71], 'e');
    EXPECT_EQ(b[72], 0);
    for (size_t i = 73; i < b.size(); i += 2)
    {
        EXPECT_EQ(b[i], 0x20) << i;
        EXPECT_EQ(b[i + 1], 0) << i + 1;
    }
}

TEST_F(LockFileMsTest, PowerPointLayout)
{
    ASSERT_TRUE(write(L"Slides.pptx", L"Jane Doe"));
    const std::vector<unsigned char> b = readBytes(doc(L"~$Slides.pptx"));

    ASSERT_EQ(b.size(), 165u);
    EXPECT_EQ(b[0], 8);
    EXPECT_EQ(std::string(b.begin() + 1, b.begin() + 9), "Jane Doe");
    EXPECT_EQ(b[9], 0);
    for (size_t i = 10; i <= 54; ++i)
        EXPECT_EQ(b[i], 0x20) << i;
    EXPECT_EQ(b[55], 8);
    EXPECT_EQ(b[56], 0);
    EXPECT_EQ(b[57], 'J');
    for (size_t i = 73; i < b.size(); i += 2)
    {
        EXPECT_EQ(b[i], 0x20) << i;
        EXPECT_EQ(b[i + 1], 0) << i + 1;
    }
}

TEST_F(LockFileMsTest, NamesRoundTripInEveryLayout)
{
    for (const wchar_t* docName : { L"Report.docx", L"Budget.xlsx", L"Slides.pptx" })
    {
        EXPECT_EQ(roundTrip(docName, L"Jane Doe"), L"Jane Doe");
        EXPECT_EQ(roundTrip(docName, L"Jürgen Müller"), L"Jürgen Müller");
        // outside the basic plane: two UTF-16 units
        EXPECT_EQ(roundTrip(docName, L"Smile \U0001F600"), L"Smile \U0001F600");
        // 32 characters: the length byte is 0x20, the same value as the Excel/PowerPoint padding
        const std::wstring name32(32, L'a');
        EXPECT_EQ(roundTrip(docName, name32), name32);
        // the longest name that fits
        const std::wstring name52(52, L'b');
        EXPECT_EQ(roundTrip(docName, name52), name52);
    }
}

TEST_F(LockFileMsTest, LongNamesAreCut)
{
    EXPECT_EQ(roundTrip(L"Report.docx", std::wstring(60, L'x')), std::wstring(52, L'x'));
    EXPECT_EQ(roundTrip(L"Budget.xlsx", std::wstring(60, L'x')), std::wstring(52, L'x'));
}

TEST_F(LockFileMsTest, HasOurNameComparesTheCutName)
{
    const std::wstring longName(60, L'x');
    ASSERT_TRUE(write(L"Report.docx", longName));
    EXPECT_TRUE(NSSystem::CLockFileMs(doc(L"Report.docx"), NSSystem::LockFileAccess::Local, longName).HasOurName());
    EXPECT_FALSE(NSSystem::CLockFileMs(doc(L"Report.docx"), NSSystem::LockFileAccess::Local, L"Me").HasOurName());
    EXPECT_FALSE(NSSystem::CLockFileMs(doc(L"Missing.docx"), NSSystem::LockFileAccess::Local, L"Me").HasOurName());
}

TEST_F(LockFileMsTest, WriteOverwritesAnExistingOwnerFile)
{
    ASSERT_TRUE(write(L"Report.docx", L"Someone Else With A Long Name"));
    EXPECT_EQ(roundTrip(L"Report.docx", L"Me"), L"Me");
    EXPECT_EQ(readBytes(doc(L"~$Report.docx")).size(), 162u);
}

TEST_F(LockFileMsTest, EmptyUserNameMeansTheLoginName)
{
    // Before, an empty name gave a length byte of 0, which no reader accepts
    const std::wstring login = NSSystemUtils::GetEnvVariable(L"USER");
    if (login.empty())
        GTEST_SKIP() << "no login name in $USER";

    EXPECT_EQ(roundTrip(L"Report.docx", L""), login.substr(0, NSSystem::CLockFileMs::MaxUserNameLength));
}

TEST_F(LockFileMsTest, ReadRejectsMissingAndMalformedFiles)
{
    std::wstring name;
    EXPECT_FALSE(NSSystem::CLockFileMs(doc(L"Missing.docx")).ReadUserName(name));

    const std::wstring shortFile = ownerFile(L"Short.docx");
    writeBytes(shortFile, std::vector<unsigned char>(100, 0x41));
    EXPECT_FALSE(NSSystem::CLockFileMs(doc(L"Short.docx")).ReadUserName(name));

    writeBytes(ownerFile(L"NoLength.docx"), std::vector<unsigned char>(162, 0));
    EXPECT_FALSE(NSSystem::CLockFileMs(doc(L"NoLength.docx")).ReadUserName(name));

    std::vector<unsigned char> tooLong(162, 0);
    tooLong[0] = 53;
    tooLong[54] = 53;
    writeBytes(ownerFile(L"TooLong.docx"), tooLong);
    EXPECT_FALSE(NSSystem::CLockFileMs(doc(L"TooLong.docx")).ReadUserName(name));
}

#ifdef _MAC
TEST_F(LockFileMsTest, OwnerFileIsHiddenOnMac)
{
    // A "~$" name isn't a dot file, so without UF_HIDDEN Finder shows it
    ASSERT_TRUE(write(L"Report.docx", L"Jane Doe"));

    struct stat st;
    ASSERT_EQ(stat(U_TO_UTF8(doc(L"~$Report.docx")).c_str(), &st), 0);
    EXPECT_TRUE(st.st_flags & UF_HIDDEN);
}
#endif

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

TEST_F(LockFileMsTest, GioWritesTheSameBytesAsLocal)
{
    for (const wchar_t* docName : { L"Report.docx", L"Budget.xlsx", L"Slides.pptx" })
    {
        const std::wstring path = ownerFile(docName);

        ASSERT_TRUE(write(docName, L"Jane Doe"));
        const std::vector<unsigned char> local = readBytes(path);
        ASSERT_TRUE(NSFile::CFileBinary::Remove(path));

        ASSERT_TRUE(write(docName, L"Jane Doe", NSSystem::LockFileAccess::Gio));
        EXPECT_EQ(readBytes(path), local) << U_TO_UTF8(std::wstring(docName));
    }
}

TEST_F(LockFileMsTest, GioOwnerFileIsReadAndReleasedThroughGio)
{
    // A URI, which local file calls can't open
    NSSystem::CLockFileMs owner(L"file://" + doc(L"Report.docx"), NSSystem::LockFileAccess::Gio, L"Me");
    ASSERT_TRUE(owner.Write(NSSystem::LockFileWrite::Replace));

    std::wstring name;
    ASSERT_TRUE(owner.ReadUserName(name));
    EXPECT_EQ(name, L"Me");

    owner.Release();
    EXPECT_FALSE(NSFile::CFileBinary::Exists(doc(L"~$Report.docx")));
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

// Overriding someone else's lock file (Euro-Office/DesktopEditors#89)

TEST_F(FileLockerTest, ForeignLockFileIsReportedWithItsDetails)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(),
        L"Jane Doe,jdoe, host\\,1 ,28.12.2026 14:05,/home/jdoe/.config/libreoffice/4;"));

    std::wstring owner;
    NSSystem::ForeignLockFile foreign;
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file, &owner, &foreign), NSSystem::LockType::ltLocked);
    EXPECT_TRUE(foreign.found);
    EXPECT_EQ(owner, L"Jane Doe");
    EXPECT_EQ(foreign.host, L"host,1");
    EXPECT_EQ(foreign.date, L"28.12.2026 14:05");
}

TEST_F(FileLockerTest, ForeignLockFileCanBeRemovedAndTheDocumentLocked)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(), kForeignLock));
    NSSystem::ForeignLockFile foreign;
    NSSystem::CFileLocker::IsLocked(m_file, nullptr, &foreign);

    ASSERT_TRUE(NSSystem::CFileLocker::RemoveForeignLockFile(m_file, foreign));
    EXPECT_FALSE(NSFile::CFileBinary::Exists(lockFile()));

    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"Me"));
    ASSERT_TRUE(locker->Lock());
    EXPECT_EQ(lockFileContent().rfind("Me,", 0), 0u) << lockFileContent();
}

TEST_F(FileLockerTest, LockFileWrittenAgainSinceTheQuestionStays)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(), kForeignLock));
    NSSystem::ForeignLockFile foreign;
    NSSystem::CFileLocker::IsLocked(m_file, nullptr, &foreign);

    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(),
        L"Third,third,third-host,29.12.2026 09:00,/home/third/.config;"));
    const std::string theirs = lockFileContent();

    EXPECT_FALSE(NSSystem::CFileLocker::RemoveForeignLockFile(m_file, foreign));
    EXPECT_EQ(lockFileContent(), theirs);
}

TEST_F(FileLockerTest, LockFileThatIsGoneSinceTheQuestionIsNoObstacle)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(), kForeignLock));
    NSSystem::ForeignLockFile foreign;
    NSSystem::CFileLocker::IsLocked(m_file, nullptr, &foreign);
    ASSERT_TRUE(NSFile::CFileBinary::Remove(lockFile()));

    EXPECT_TRUE(NSSystem::CFileLocker::RemoveForeignLockFile(m_file, foreign));
}

TEST_F(FileLockerTest, LockFileOfALockedDocumentIsNotOfferedAndNotRemoved)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(), kForeignLock));
    NSSystem::ForeignLockFile before;
    NSSystem::CFileLocker::IsLocked(m_file, nullptr, &before);
    ASSERT_TRUE(before.found);

    // another process locks the document itself while the question is shown
    LockingProcess other(m_file);
    ASSERT_TRUE(other.hasLock());

    NSSystem::ForeignLockFile now;
    std::wstring owner;
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file, &owner, &now), NSSystem::LockType::ltLocked);
    EXPECT_FALSE(now.found);
    EXPECT_FALSE(owner.empty());
    EXPECT_FALSE(NSSystem::CFileLocker::RemoveForeignLockFile(m_file, before));
    EXPECT_TRUE(NSFile::CFileBinary::Exists(lockFile()));
}

TEST_F(FileLockerTest, ReadOnlyDocumentsLockFileIsNotOffered)
{
    if (geteuid() == 0)
        GTEST_SKIP() << "root can write to read-only files";

    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(lockFile(), kForeignLock));
    ASSERT_EQ(chmod(U_TO_UTF8(m_file).c_str(), S_IRUSR), 0);

    NSSystem::ForeignLockFile foreign;
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file, nullptr, &foreign), NSSystem::LockType::ltReadOnly);
    EXPECT_FALSE(foreign.found);
}

TEST_F(FileLockerTest, OurOwnLockFileIsNotForeign)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file));
    ASSERT_TRUE(locker->Lock());

    NSSystem::ForeignLockFile foreign;
    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file, nullptr, &foreign), NSSystem::LockType::ltNone);
    EXPECT_FALSE(foreign.found);
}

// Both lock files together (CDocumentLockFiles), through the lockers

namespace {

// The user named in the document's owner file; empty if there's none
std::wstring ownerFileUser(const std::wstring& document)
{
    std::wstring name;
    NSSystem::CLockFileMs(document).ReadUserName(name);
    return name;
}

} // namespace

TEST_F(FileLockerTest, LockWritesAnOwnerFileAndUnlockRemovesIt)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"Jane Doe"));
    ASSERT_TRUE(locker->Lock());
    EXPECT_EQ(ownerFileUser(m_file), L"Jane Doe");

    ASSERT_TRUE(locker->Unlock());
    EXPECT_FALSE(NSFile::CFileBinary::Exists(m_dir + L"/~$report.docx"));
    EXPECT_FALSE(NSFile::CFileBinary::Exists(lockFile()));
}

TEST_F(FileLockerTest, OwnerFileAloneDoesNotLockTheDocument)
{
    // As in Microsoft Office: e.g. one left by a Word crash, or another
    // document's with the same shortened Word name
    ASSERT_TRUE(NSSystem::CLockFileMs(m_file, NSSystem::LockFileAccess::Local, L"Word User")
                    .Write(NSSystem::LockFileWrite::CreateNew));

    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file), NSSystem::LockType::ltNone);

    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"Me"));
    ASSERT_TRUE(locker->Lock());
    EXPECT_TRUE(NSFile::CFileBinary::Exists(lockFile()));
    EXPECT_EQ(ownerFileUser(m_file), L"Word User");

    // not ours, so it stays
    ASSERT_TRUE(locker->Unlock());
    EXPECT_EQ(ownerFileUser(m_file), L"Word User");
}

TEST_F(FileLockerTest, OwnerFileWithOurNameBesideOurStaleLockFileIsReplaced)
{
    // Both left behind by our own crash
    ASSERT_TRUE(NSSystem::CLockFileLibre(m_file, NSSystem::LockFileAccess::Local, L"Me")
                    .Write(NSSystem::LockFileWrite::CreateNew));
    ASSERT_TRUE(NSSystem::CLockFileMs(m_file, NSSystem::LockFileAccess::Local, L"Me")
                    .Write(NSSystem::LockFileWrite::CreateNew));

    EXPECT_EQ(NSSystem::CFileLocker::IsLocked(m_file), NSSystem::LockType::ltNone);

    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"Me"));
    ASSERT_TRUE(locker->Lock());
    EXPECT_EQ(ownerFileUser(m_file), L"Me");

    // replaced, so it's ours to remove
    ASSERT_TRUE(locker->Unlock());
    EXPECT_FALSE(NSFile::CFileBinary::Exists(m_dir + L"/~$report.docx"));
}

TEST_F(FileLockerTest, OwnerFileWithAnotherNameBesideOurStaleLockFileIsKept)
{
    // Our crash left the lock file, then e.g. Word for Mac opened the document
    ASSERT_TRUE(NSSystem::CLockFileLibre(m_file, NSSystem::LockFileAccess::Local, L"Me")
                    .Write(NSSystem::LockFileWrite::CreateNew));
    ASSERT_TRUE(NSSystem::CLockFileMs(m_file, NSSystem::LockFileAccess::Local, L"Word User")
                    .Write(NSSystem::LockFileWrite::CreateNew));

    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"Me"));
    ASSERT_TRUE(locker->Lock());
    EXPECT_EQ(ownerFileUser(m_file), L"Word User");

    ASSERT_TRUE(locker->Unlock());
    EXPECT_EQ(ownerFileUser(m_file), L"Word User");
}

TEST_F(FileLockerTest, FailedOwnerFileWriteStillLocks)
{
    if (geteuid() == 0)
        GTEST_SKIP() << "root can write to read-only files";

    // Our own stale files, but the owner file can't be rewritten
    ASSERT_TRUE(NSSystem::CLockFileLibre(m_file, NSSystem::LockFileAccess::Local, L"Me")
                    .Write(NSSystem::LockFileWrite::CreateNew));
    ASSERT_TRUE(NSSystem::CLockFileMs(m_file, NSSystem::LockFileAccess::Local, L"Me")
                    .Write(NSSystem::LockFileWrite::CreateNew));
    const std::wstring ownerFile = m_dir + L"/~$report.docx";
    ASSERT_EQ(chmod(U_TO_UTF8(ownerFile).c_str(), S_IRUSR), 0);

    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"Me"));
    EXPECT_TRUE(locker->Lock());

    // we didn't write it, so it stays
    ASSERT_TRUE(locker->Unlock());
    EXPECT_TRUE(NSFile::CFileBinary::Exists(ownerFile));
    EXPECT_FALSE(NSFile::CFileBinary::Exists(lockFile()));
}

TEST_F(FileLockerTest, UnlockKeepsAnOwnerFileSomeoneElseRewrote)
{
    std::unique_ptr<NSSystem::CFileLocker> locker(NSSystem::CFileLocker::Create(m_file, L"Me"));
    ASSERT_TRUE(locker->Lock());

    ASSERT_TRUE(NSSystem::CLockFileMs(m_file, NSSystem::LockFileAccess::Local, L"Word User")
                    .Write(NSSystem::LockFileWrite::Replace));

    ASSERT_TRUE(locker->Unlock());
    EXPECT_EQ(ownerFileUser(m_file), L"Word User");
}

#if defined(_LINUX) && !defined(_MAC)
TEST_F(FileLockerTest, GioDocumentLockFilesAreTakenAndReleased)
{
    // A URI, which local file calls can't open, as for e.g. an smb:// document
    NSSystem::CDocumentLockFiles lockFiles(L"file://" + m_file, NSSystem::LockFileAccess::Gio, L"Me");
    ASSERT_EQ(lockFiles.Take(), NSSystem::LockFileOwner::Us);
    EXPECT_TRUE(NSFile::CFileBinary::Exists(lockFile()));
    EXPECT_EQ(ownerFileUser(m_file), L"Me");
    EXPECT_FALSE(lockFiles.IsLockedBySomeoneElse());

    lockFiles.Release();
    EXPECT_FALSE(NSFile::CFileBinary::Exists(lockFile()));
    EXPECT_FALSE(NSFile::CFileBinary::Exists(m_dir + L"/~$report.docx"));
}
#endif
