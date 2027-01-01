/*
 * SPDX-FileCopyrightText: Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <string>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif
#include "../src/openbinaryasnew.h"

// Opening an editor binary in a new tab (src/openbinaryasnew.h): the file the renderer
// writes, the url of the new tab and the folder the tab is opened from.

namespace {

// "FIRST" and "SECOND"
const std::string c_sFirst = "RklSU1Q=";
const std::string c_sSecond = "U0VDT05E";

class OpenBinaryAsNewTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_root = NSFile::CFileBinary::CreateTempFileWithUniqueName(
            NSFile::CFileBinary::GetTempPath(), L"sdk_openbinaryasnew_test");
        ASSERT_FALSE(m_root.empty());
        NSFile::CFileBinary::Remove(m_root);
        ASSERT_TRUE(NSDirectory::CreateDirectory(m_root));

        m_source = m_root + L"/source";
        ASSERT_TRUE(NSDirectory::CreateDirectory(m_source));
        write(m_source + L"/Editor.bin", L"WHOLE DOCUMENT");
        write(m_source + L"/report.xlsx", L"original file");
    }

    void TearDown() override
    {
        NSDirectory::DeleteDirectory(m_root);
    }

    static void write(const std::wstring& file, const std::wstring& content)
    {
        ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(file, content));
    }

    static std::string read(const std::wstring& file)
    {
        std::string content;
        NSFile::CFileBinary::ReadAllTextUtf8A(file, content);
        return content;
    }

    // The folder of a new tab, copied as OpenCopyAsRecoverFile does
    std::wstring copySource(const std::wstring& name)
    {
        const std::wstring folder = NSOpenBinaryAsNew::CreateNewFolder(m_root + L"/" + name);
        NSDirectory::CopyDirectory(m_source, folder);
        return folder;
    }

    std::wstring m_root;
    std::wstring m_source;
};

} // namespace

TEST_F(OpenBinaryAsNewTest, LocalDocumentsUseTheirOwnFolder)
{
    // Without this a local document wrote nothing, and the new tab showed a copy of the whole document
    EXPECT_EQ(NSOpenBinaryAsNew::GetDocumentFolder(L"", L"C:/recover/DE_1234"), L"C:/recover/DE_1234");
}

TEST_F(OpenBinaryAsNewTest, EncryptedDocumentsKeepTheirFolder)
{
    EXPECT_EQ(NSOpenBinaryAsNew::GetDocumentFolder(L"C:/crypt/doc", L"C:/recover/DE_1234"), L"C:/crypt/doc");
}

TEST_F(OpenBinaryAsNewTest, OpensTheBinaryInsteadOfTheDocument)
{
    const int binary = NSOpenBinaryAsNew::WriteBinary(m_source, c_sFirst);
    ASSERT_NE(binary, 0);

    std::wstring copy = copySource(L"copy");
    EXPECT_TRUE(NSOpenBinaryAsNew::InstallBinary(m_source, copy, binary));
    EXPECT_EQ(read(copy + L"/Editor.bin"), "FIRST");
    EXPECT_EQ(read(m_source + L"/Editor.bin"), "WHOLE DOCUMENT");
}

TEST_F(OpenBinaryAsNewTest, TwoQuickCallsKeepTheirOwnContent)
{
    // both are written before the first tab opens
    const int first = NSOpenBinaryAsNew::WriteBinary(m_source, c_sFirst);
    const int second = NSOpenBinaryAsNew::WriteBinary(m_source, c_sSecond);
    ASSERT_NE(first, second);

    std::wstring copy1 = copySource(L"copy1");
    EXPECT_TRUE(NSOpenBinaryAsNew::InstallBinary(m_source, copy1, first));
    std::wstring copy2 = copySource(L"copy2");
    EXPECT_TRUE(NSOpenBinaryAsNew::InstallBinary(m_source, copy2, second));

    EXPECT_EQ(read(copy1 + L"/Editor.bin"), "FIRST");
    EXPECT_EQ(read(copy2 + L"/Editor.bin"), "SECOND");
}

TEST_F(OpenBinaryAsNewTest, LeavesNoBinariesBehind)
{
    const int first = NSOpenBinaryAsNew::WriteBinary(m_source, c_sFirst);
    const int second = NSOpenBinaryAsNew::WriteBinary(m_source, c_sSecond);

    std::wstring copy = copySource(L"copy");
    ASSERT_TRUE(NSOpenBinaryAsNew::InstallBinary(m_source, copy, first));
    EXPECT_FALSE(NSDirectory::Exists(NSOpenBinaryAsNew::GetBinariesFolder(copy)));
    EXPECT_FALSE(NSFile::CFileBinary::Exists(NSOpenBinaryAsNew::GetBinaryPath(m_source, first)));
    // still waiting for its tab
    EXPECT_TRUE(NSFile::CFileBinary::Exists(NSOpenBinaryAsNew::GetBinaryPath(m_source, second)));
}

TEST_F(OpenBinaryAsNewTest, SourceChangesStayInTheSource)
{
    // the editor would replay them on the copy, e.g. add a sheet that wasn't copied
    ASSERT_TRUE(NSDirectory::CreateDirectory(m_source + L"/changes"));
    write(m_source + L"/changes/changes0.json", L"\"14;AAAA\"");
    const int binary = NSOpenBinaryAsNew::WriteBinary(m_source, c_sFirst);

    std::wstring copy = copySource(L"copy");
    ASSERT_TRUE(NSOpenBinaryAsNew::InstallBinary(m_source, copy, binary));
    EXPECT_FALSE(NSFile::CFileBinary::Exists(copy + L"/changes/changes0.json"));
    EXPECT_TRUE(NSFile::CFileBinary::Exists(m_source + L"/changes/changes0.json"));
}

TEST_F(OpenBinaryAsNewTest, AnOldComparisonFileIsNotUsed)
{
    write(m_source + L"/EditorForCompare.bin", L"COMPARISON");
    const int binary = NSOpenBinaryAsNew::WriteBinary(m_source, c_sFirst);

    std::wstring copy = copySource(L"copy");
    ASSERT_TRUE(NSOpenBinaryAsNew::InstallBinary(m_source, copy, binary));
    EXPECT_EQ(read(copy + L"/Editor.bin"), "FIRST");
    EXPECT_FALSE(NSFile::CFileBinary::Exists(copy + L"/EditorForCompare.bin"));
}

TEST_F(OpenBinaryAsNewTest, ReportsABinaryThatCannotBeWritten)
{
    EXPECT_EQ(NSOpenBinaryAsNew::WriteBinary(L"", c_sFirst), 0);
    EXPECT_EQ(NSOpenBinaryAsNew::WriteBinary(m_source, ""), 0);
    EXPECT_EQ(NSOpenBinaryAsNew::WriteBinary(m_root + L"/missing/folder", c_sFirst), 0);
}

TEST_F(OpenBinaryAsNewTest, AMissingBinaryDoesNotOpenTheDocument)
{
    // without Editor.bin the converter would open the original file in the folder
    std::wstring copy = copySource(L"copy");
    EXPECT_FALSE(NSOpenBinaryAsNew::InstallBinary(m_source, copy, 12345));
    EXPECT_TRUE(NSDirectory::Exists(copy));
    EXPECT_TRUE(NSDirectory::GetFiles(copy).empty());
    EXPECT_TRUE(NSFile::CFileBinary::Exists(m_source + L"/Editor.bin"));
}

#ifndef _WIN32
// A folder without write permission stands in for a file in use on Windows. Root ignores
// permissions.
#define SKIP_AS_ROOT() if (0 == geteuid()) GTEST_SKIP() << "root ignores permissions"

TEST_F(OpenBinaryAsNewTest, UnsavedChangesThatCannotBeRemovedAreNotUsed)
{
    SKIP_AS_ROOT();
    ASSERT_TRUE(NSDirectory::CreateDirectory(m_source + L"/changes"));
    write(m_source + L"/changes/changes0.json", L"\"14;AAAA\"");
    const int binary = NSOpenBinaryAsNew::WriteBinary(m_source, c_sFirst);

    std::wstring copy = copySource(L"copy");
    const std::wstring locked = copy + L"/changes";
    chmod(U_TO_UTF8(locked).c_str(), 0555);
    EXPECT_FALSE(NSOpenBinaryAsNew::InstallBinary(m_source, copy, binary));
    chmod(U_TO_UTF8(locked).c_str(), 0755);

    EXPECT_EQ(copy, m_root + L"/copy_1");
    EXPECT_TRUE(NSDirectory::GetFiles(copy, true).empty());
    EXPECT_FALSE(NSFile::CFileBinary::Exists(NSOpenBinaryAsNew::GetBinaryPath(m_source, binary)));
}

TEST_F(OpenBinaryAsNewTest, AnEditorBinThatCannotBeRemovedIsNotUsed)
{
    SKIP_AS_ROOT();
    // the same size as the binary, so the size doesn't tell them apart
    write(m_source + L"/Editor.bin", L"WHOLE");
    const int binary = NSOpenBinaryAsNew::WriteBinary(m_source, c_sFirst);

    std::wstring copy = copySource(L"copy");
    const std::wstring locked = copy;
    chmod(U_TO_UTF8((locked + L"/Editor.bin")).c_str(), 0444);
    chmod(U_TO_UTF8(locked).c_str(), 0555);
    EXPECT_FALSE(NSOpenBinaryAsNew::InstallBinary(m_source, copy, binary));
    chmod(U_TO_UTF8(locked).c_str(), 0755);

    EXPECT_EQ(copy, m_root + L"/copy_1");
    EXPECT_TRUE(NSDirectory::GetFiles(copy, true).empty());
}
#endif

TEST_F(OpenBinaryAsNewTest, NeverUsesTheFolderOfAnotherDocument)
{
    // GetTempFileName can return the name of an existing folder
    write(m_root + L"/file", L"not a folder");
    EXPECT_EQ(NSOpenBinaryAsNew::CreateNewFolder(m_source), m_source + L"_1");
    EXPECT_EQ(NSOpenBinaryAsNew::CreateNewFolder(m_source), m_source + L"_2");
    EXPECT_EQ(NSOpenBinaryAsNew::CreateNewFolder(m_root + L"/file"), m_root + L"/file_1");
    EXPECT_EQ(NSOpenBinaryAsNew::CreateNewFolder(m_root + L"/new"), m_root + L"/new");
    EXPECT_TRUE(NSDirectory::Exists(m_root + L"/new"));
    EXPECT_EQ(read(m_source + L"/Editor.bin"), "WHOLE DOCUMENT");
}

TEST_F(OpenBinaryAsNewTest, ReportsAFolderThatCannotBeCreated)
{
    EXPECT_EQ(NSOpenBinaryAsNew::CreateNewFolder(L""), L"");
    EXPECT_EQ(NSOpenBinaryAsNew::CreateNewFolder(m_root + L"/missing/folder"), L"");
}

TEST_F(OpenBinaryAsNewTest, EachCallGetsItsOwnUrl)
{
    // also when a binary's number is used again
    EXPECT_NE(NSOpenBinaryAsNew::GetUrl(7, 1, 1), NSOpenBinaryAsNew::GetUrl(7, 2, 1));
    EXPECT_EQ(NSOpenBinaryAsNew::GetUrl(7, 2, 1), L"ascdesktop://open_binary_as_new/7/2/1");
}

TEST_F(OpenBinaryAsNewTest, ReadsTheUrlBack)
{
    int parent = -1;
    int binary = 0;
    ASSERT_TRUE(NSOpenBinaryAsNew::ParseUrl(NSOpenBinaryAsNew::GetUrl(42, 3, 5), parent, binary));
    EXPECT_EQ(parent, 42);
    EXPECT_EQ(binary, 5);
}

TEST_F(OpenBinaryAsNewTest, RejectsOtherUrls)
{
    int parent = -1;
    int binary = 0;
    EXPECT_FALSE(NSOpenBinaryAsNew::IsUrl(L"ascdesktop://compare/42"));
    for (const wchar_t* url : {
             L"ascdesktop://compare/42/1/1",
             L"ascdesktop://open_binary_as_new/",
             L"ascdesktop://open_binary_as_new/42",
             L"ascdesktop://open_binary_as_new/42/1/0",
             L"ascdesktop://open_binary_as_new/42/1/",
             L"ascdesktop://open_binary_as_new/42/1/1/1",
             L"ascdesktop://open_binary_as_new/42/1/x1",
             L"ascdesktop://open_binary_as_new/42/1/../1",
             L"ascdesktop://open_binary_as_new/99999999999/1/1" })
        EXPECT_FALSE(NSOpenBinaryAsNew::ParseUrl(url, parent, binary)) << U_TO_UTF8(std::wstring(url));
}
