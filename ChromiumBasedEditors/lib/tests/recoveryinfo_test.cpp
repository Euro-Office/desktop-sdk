/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <string>
#include "../src/recoveryinfo.h"
#include "../../../../core/DesktopEditor/common/File.h"
#include "../../../../core/DesktopEditor/common/Directory.h"

// The asc_name.info file of a recovery folder (src/recoveryinfo.cpp): which
// document the folder belongs to, and whether that file changed since.

namespace {

class RecoveryInfoTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_dir = NSFile::CFileBinary::CreateTempFileWithUniqueName(
            NSFile::CFileBinary::GetTempPath(), L"sdk_recoveryinfo_test");
        ASSERT_FALSE(m_dir.empty());
        NSFile::CFileBinary::Remove(m_dir);
        ASSERT_TRUE(NSDirectory::CreateDirectory(m_dir));
        m_dir = NSRecoveryInfo::CanonicalPath(m_dir);

        m_recovery = m_dir + L"/recover/DE_1";
        ASSERT_TRUE(NSDirectory::CreateDirectories(m_recovery));

        m_file = m_dir + L"/report.docx";
        ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(m_file, L"content"));
    }

    void TearDown() override
    {
        NSDirectory::DeleteDirectory(m_dir);
    }

    std::wstring m_dir;
    std::wstring m_recovery;
    std::wstring m_file;
};

TEST_F(RecoveryInfoTest, RecordsTheOriginalFile)
{
    ASSERT_TRUE(NSRecoveryInfo::Write(m_recovery, 65, L"report.docx", m_file));

    NSRecoveryInfo::CNameInfo info;
    ASSERT_TRUE(NSRecoveryInfo::Read(m_recovery, info));
    EXPECT_EQ(info.type, 65);
    EXPECT_EQ(info.name, L"report.docx");
    EXPECT_EQ(info.originalPath, m_file);
    EXPECT_TRUE(info.original.exists);
    EXPECT_EQ(info.original.size, NSRecoveryInfo::Stamp(m_file).size);
    EXPECT_EQ(info.original.mtime, NSRecoveryInfo::Stamp(m_file).mtime);
    EXPECT_FALSE(NSRecoveryInfo::ChangedOnDisk(info));
}

TEST_F(RecoveryInfoTest, NamesWithMarkupSurvive)
{
    std::wstring file = m_dir + L"/a & <b> \"c\".docx";
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(file, L"content"));
    ASSERT_TRUE(NSRecoveryInfo::Write(m_recovery, 65, L"a & <b> \"c\".docx", file));

    NSRecoveryInfo::CNameInfo info;
    ASSERT_TRUE(NSRecoveryInfo::Read(m_recovery, info));
    EXPECT_EQ(info.name, L"a & <b> \"c\".docx");
    EXPECT_EQ(info.originalPath, file);
}

TEST_F(RecoveryInfoTest, NewDocumentsHaveNoOriginal)
{
    ASSERT_TRUE(NSRecoveryInfo::Write(m_recovery, 65, L"Document1.docx", L""));

    NSRecoveryInfo::CNameInfo info;
    ASSERT_TRUE(NSRecoveryInfo::Read(m_recovery, info));
    EXPECT_EQ(info.name, L"Document1.docx");
    EXPECT_TRUE(info.originalPath.empty());
    EXPECT_FALSE(NSRecoveryInfo::ChangedOnDisk(info));
}

TEST_F(RecoveryInfoTest, FileInsideTheRecoveryFolderIsNoOriginal)
{
    // A cloud document opened as local lives in the recovery folder itself
    std::wstring inside = m_recovery + L"/openaslocal.docx";
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(inside, L"content"));
    ASSERT_TRUE(NSRecoveryInfo::Write(m_recovery, 65, L"openaslocal.docx", inside));

    NSRecoveryInfo::CNameInfo info;
    ASSERT_TRUE(NSRecoveryInfo::Read(m_recovery, info));
    EXPECT_TRUE(info.originalPath.empty());
}

TEST_F(RecoveryInfoTest, FoldersFromOlderVersionsStillRead)
{
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(m_recovery + L"/asc_name.info",
        L"<?xml version=\"1.0\" encoding=\"utf-8\"?><info type=\"65\" name=\"report.docx\" />", true));

    NSRecoveryInfo::CNameInfo info;
    ASSERT_TRUE(NSRecoveryInfo::Read(m_recovery, info));
    EXPECT_EQ(info.type, 65);
    EXPECT_EQ(info.name, L"report.docx");
    EXPECT_TRUE(info.originalPath.empty());
    EXPECT_FALSE(NSRecoveryInfo::ChangedOnDisk(info));
}

TEST_F(RecoveryInfoTest, MissingInfoFileReadsNothing)
{
    NSRecoveryInfo::CNameInfo info;
    EXPECT_FALSE(NSRecoveryInfo::Read(m_recovery, info));
}

TEST_F(RecoveryInfoTest, ChangeOnDiskIsNoticed)
{
    ASSERT_TRUE(NSRecoveryInfo::Write(m_recovery, 65, L"report.docx", m_file));
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(m_file, L"saved by another program"));

    NSRecoveryInfo::CNameInfo info;
    ASSERT_TRUE(NSRecoveryInfo::Read(m_recovery, info));
    EXPECT_TRUE(NSRecoveryInfo::ChangedOnDisk(info));
}

TEST_F(RecoveryInfoTest, SameSizeNewerTimeIsAChange)
{
    ASSERT_TRUE(NSRecoveryInfo::Write(m_recovery, 65, L"report.docx", m_file));

    std::error_code ec;
    std::filesystem::path p(m_file);
    std::filesystem::last_write_time(p, std::filesystem::last_write_time(p, ec) + std::chrono::seconds(5), ec);
    ASSERT_FALSE(ec);

    NSRecoveryInfo::CNameInfo info;
    ASSERT_TRUE(NSRecoveryInfo::Read(m_recovery, info));
    EXPECT_TRUE(NSRecoveryInfo::ChangedOnDisk(info));
}

TEST_F(RecoveryInfoTest, OurOwnSaveIsNoChange)
{
    // Saving in Euro-Office writes the file and then records it again
    ASSERT_TRUE(NSRecoveryInfo::Write(m_recovery, 65, L"report.docx", m_file));
    ASSERT_TRUE(NSFile::CFileBinary::SaveToFile(m_file, L"saved by us"));
    ASSERT_TRUE(NSRecoveryInfo::Write(m_recovery, 65, L"report.docx", m_file));

    NSRecoveryInfo::CNameInfo info;
    ASSERT_TRUE(NSRecoveryInfo::Read(m_recovery, info));
    EXPECT_FALSE(NSRecoveryInfo::ChangedOnDisk(info));
}

TEST_F(RecoveryInfoTest, DeletedOriginalIsAChange)
{
    ASSERT_TRUE(NSRecoveryInfo::Write(m_recovery, 65, L"report.docx", m_file));
    ASSERT_TRUE(NSFile::CFileBinary::Remove(m_file));

    NSRecoveryInfo::CNameInfo info;
    ASSERT_TRUE(NSRecoveryInfo::Read(m_recovery, info));
    EXPECT_TRUE(NSRecoveryInfo::ChangedOnDisk(info));
}

TEST_F(RecoveryInfoTest, CanonicalPathNormalizes)
{
    EXPECT_EQ(NSRecoveryInfo::CanonicalPath(m_dir + L"/recover/../report.docx"), m_file);
    EXPECT_EQ(NSRecoveryInfo::CanonicalPath(L""), L"");
    EXPECT_TRUE(NSRecoveryInfo::SamePath(NSRecoveryInfo::CanonicalPath(m_file), m_file));
    EXPECT_FALSE(NSRecoveryInfo::SamePath(m_file, m_dir + L"/other.docx"));
    EXPECT_FALSE(NSRecoveryInfo::SamePath(L"", L""));
}

#ifndef _WIN32
TEST_F(RecoveryInfoTest, CanonicalPathResolvesSymlinks)
{
    std::error_code ec;
    std::filesystem::create_directory_symlink(std::filesystem::path(m_dir), std::filesystem::path(m_dir + L"-link"), ec);
    ASSERT_FALSE(ec);

    EXPECT_EQ(NSRecoveryInfo::CanonicalPath(m_dir + L"-link/report.docx"), m_file);

    std::filesystem::remove(std::filesystem::path(m_dir + L"-link"), ec);
}
#endif

} // namespace
