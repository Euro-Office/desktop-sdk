/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <dlfcn.h>
#include <gio/gio.h>
#include <set>
#include <string>

// CFileLockerGIO is local to filelocker.cpp, so this suite compiles the file
// itself (see CMakeLists.txt).
#include "../src/filelocker.cpp"
#include "../../../../core/DesktopEditor/common/Directory.h"

// Saving files through GIO (src/filelocker.cpp, CFileLockerGIO), which the SDK
// uses for files on GVfs shares. A local file stands in for the share here;
// its GIO append stream always writes at the end, whatever it says about
// seeking, so only the replace path can be tested with it.
//
// Since gvfs 1.57.1, the append stream of a file on SMB can neither seek nor
// truncate. The functions below make GIO append streams behave like that while
// g_bAppendCantSeek is set: this executable's definitions take precedence over
// libgio's for the calls in filelocker.cpp, and pass everything else on.

namespace {

bool g_bAppendCantSeek = false;
std::set<GSeekable*> g_arCantSeek;

template <typename Fn>
Fn RealFunction(const char* name)
{
    return reinterpret_cast<Fn>(dlsym(RTLD_NEXT, name));
}

void ForgetStream(gpointer, GObject* stream)
{
    g_arCantSeek.erase(reinterpret_cast<GSeekable*>(stream));
}

}

extern "C" GFileOutputStream* g_file_append_to(GFile* file, GFileCreateFlags flags, GCancellable* cancellable, GError** error)
{
    using Fn = GFileOutputStream* (*)(GFile*, GFileCreateFlags, GCancellable*, GError**);
    static Fn real = RealFunction<Fn>("g_file_append_to");
    GFileOutputStream* stream = real(file, flags, cancellable, error);
    if (stream && g_bAppendCantSeek)
    {
        g_arCantSeek.insert(G_SEEKABLE(stream));
        g_object_weak_ref(G_OBJECT(stream), ForgetStream, nullptr);
    }
    return stream;
}

extern "C" gboolean g_seekable_can_seek(GSeekable* seekable)
{
    using Fn = gboolean (*)(GSeekable*);
    static Fn real = RealFunction<Fn>("g_seekable_can_seek");
    return g_arCantSeek.count(seekable) ? FALSE : real(seekable);
}

extern "C" gboolean g_seekable_can_truncate(GSeekable* seekable)
{
    using Fn = gboolean (*)(GSeekable*);
    static Fn real = RealFunction<Fn>("g_seekable_can_truncate");
    return g_arCantSeek.count(seekable) ? FALSE : real(seekable);
}

namespace {

class FileLockerGioTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_dir = NSFile::CFileBinary::CreateTempFileWithUniqueName(
            NSFile::CFileBinary::GetTempPath(), L"sdk_filelockergio_test");
        ASSERT_FALSE(m_dir.empty());
        NSFile::CFileBinary::Remove(m_dir);
        ASSERT_TRUE(NSDirectory::CreateDirectory(m_dir));

        m_file = m_dir + L"/report.docx";
        ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(m_file, L"the old, longer content", false));
    }

    void TearDown() override
    {
        g_bAppendCantSeek = false;
        NSDirectory::DeleteDirectory(m_dir);
    }

    // The calls the application manager makes to save a document
    // (applicationmanager_p.h): rewrite from the start, then cut to size.
    static bool Save(NSSystem::CFileLocker& locker, const std::string& data)
    {
        DWORD dwWritten = 0;
        bool bResult = locker.StartWrite();
        bResult = locker.SeekFile(0) && bResult;
        bResult = locker.WriteFile(data.c_str(), (DWORD)data.length(), dwWritten) && bResult;
        bResult = locker.SeekFile((DWORD)data.length()) && bResult;
        bResult = locker.Truncate((DWORD)data.length()) && bResult;
        return bResult && dwWritten == data.length();
    }

    std::string Content() const
    {
        std::string content;
        NSFile::CFileBinary::ReadAllTextUtf8A(m_file, content);
        return content;
    }

    std::wstring m_dir;
    std::wstring m_file;
};

}

// The append stream can't seek (SMB since gvfs 1.57.1). Writing through it
// would add the new content after the old one; the file must be replaced.
TEST_F(FileLockerGioTest, ReplacesFileWhenAppendStreamCantSeek)
{
    g_bAppendCantSeek = true;

    NSSystem::CFileLockerGIO locker(m_file);
    ASSERT_TRUE(locker.Lock());
    EXPECT_TRUE(Save(locker, "new"));
    EXPECT_TRUE(locker.Unlock());

    EXPECT_EQ(Content(), "new");
}

// A second save of the same open document replaces the file again.
TEST_F(FileLockerGioTest, ReplacesFileOnEverySave)
{
    g_bAppendCantSeek = true;

    NSSystem::CFileLockerGIO locker(m_file);
    ASSERT_TRUE(locker.Lock());
    EXPECT_TRUE(Save(locker, "first save"));
    EXPECT_EQ(Content(), "first save");
    EXPECT_TRUE(Save(locker, "second"));
    EXPECT_TRUE(locker.Unlock());

    EXPECT_EQ(Content(), "second");
}

// The lock file other users see stays while the document is open.
TEST_F(FileLockerGioTest, KeepsLockFileWhileOpen)
{
    g_bAppendCantSeek = true;
    const std::wstring lockFile = m_dir + L"/.~lock.report.docx#";

    NSSystem::CFileLockerGIO locker(m_file);
    ASSERT_TRUE(locker.Lock());
    EXPECT_TRUE(NSFile::CFileBinary::Exists(lockFile));
    EXPECT_TRUE(Save(locker, "new"));
    EXPECT_TRUE(NSFile::CFileBinary::Exists(lockFile));
    EXPECT_TRUE(locker.Unlock());
    EXPECT_FALSE(NSFile::CFileBinary::Exists(lockFile));
}
