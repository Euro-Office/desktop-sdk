/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#ifndef _WIN32
#include <unistd.h>
#endif

#include "../src/filesnapshot.h"

namespace fs = std::filesystem;

class FileSnapshotTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        m_dir = fs::temp_directory_path() / (std::string("eo_filesnapshot_") + info->name());
        fs::remove_all(m_dir);
        fs::create_directories(m_dir);
        m_path = m_dir / L"r\u00e9port.docx";
        m_file = m_path.wstring();
        write(m_path, "opened", 0);
    }

    void TearDown() override
    {
        fs::remove_all(m_dir);
    }

    // The time is set, so the tests don't depend on the clock's resolution
    static void write(const fs::path& path, const std::string& content, int seconds)
    {
        std::ofstream(path, std::ios::binary) << content;
        fs::last_write_time(path, fs::file_time_type::clock::now() + std::chrono::seconds(seconds));
    }

    void take()
    {
        m_snapshot.Take(m_file);
        m_snapshot.SetHash(NSSystem::CFileSnapshot::GetHash(m_file));
    }

    fs::path m_dir;
    fs::path m_path;
    std::wstring m_file;
    NSSystem::CFileSnapshot m_snapshot;
};

TEST_F(FileSnapshotTest, UntouchedFileIsNotChanged)
{
    take();
    EXPECT_FALSE(m_snapshot.IsChanged(m_file));
}

TEST_F(FileSnapshotTest, TouchedFileIsNotChanged)
{
    take();
    write(m_path, "opened", 10);
    EXPECT_FALSE(m_snapshot.IsChanged(m_file));
    // and the new time doesn't hide a later change
    write(m_path, "theirs", 20);
    EXPECT_TRUE(m_snapshot.IsChanged(m_file));
}

TEST_F(FileSnapshotTest, RewrittenFileIsChanged)
{
    take();
    write(m_path, "theirs", 10);    // the same size
    EXPECT_TRUE(m_snapshot.IsChanged(m_file));
    EXPECT_TRUE(m_snapshot.IsChanged(m_file));    // still, after the user cancelled
}

TEST_F(FileSnapshotTest, ReplacedFileIsChangedOnlyWithOtherContent)
{
    take();
    write(m_dir / "sync", "opened", 10);
    fs::rename(m_dir / "sync", m_path);
    EXPECT_FALSE(m_snapshot.IsChanged(m_file));

    write(m_dir / "sync", "their version", 20);
    fs::rename(m_dir / "sync", m_path);
    EXPECT_TRUE(m_snapshot.IsChanged(m_file));
}

TEST_F(FileSnapshotTest, OurOwnSaveIsNotAChange)
{
    take();
    write(m_path, "saved by us", 10);
    take();
    EXPECT_FALSE(m_snapshot.IsChanged(m_file));
}

TEST_F(FileSnapshotTest, ChangeRightAfterOurSaveIsChanged)
{
    const fs::path written = m_dir / "written.docx";
    write(written, "saved by us", 0);
    NSSystem::CFileSnapshot saved;
    saved.Take(written.wstring());
    saved.SetHash(NSSystem::CFileSnapshot::GetHash(written.wstring()));

    write(m_path, "saved by us", 10);
    m_snapshot.TakeSaved(m_file, saved);
    EXPECT_FALSE(m_snapshot.IsChanged(m_file));

    // before we took the snapshot: it has the time of their file
    write(m_path, "theirs, not ours", 20);
    m_snapshot.TakeSaved(m_file, saved);
    EXPECT_TRUE(m_snapshot.IsChanged(m_file));
}

TEST_F(FileSnapshotTest, ChangeWhileOpening)
{
    // before we copied the file: the user edits their version
    m_snapshot.Take(m_file);
    write(m_path, "theirs", 10);
    m_snapshot.SetHash(NSSystem::CFileSnapshot::GetHash(m_file));
    EXPECT_FALSE(m_snapshot.IsChanged(m_file));

    // after we copied it
    m_snapshot.Take(m_file);
    m_snapshot.SetHash(NSSystem::CFileSnapshot::GetHash(m_file));
    write(m_path, "newer!", 20);
    EXPECT_TRUE(m_snapshot.IsChanged(m_file));
}

TEST_F(FileSnapshotTest, EmptyFile)
{
    write(m_path, "", 0);
    take();
    write(m_path, "", 10);
    EXPECT_FALSE(m_snapshot.IsChanged(m_file));
    write(m_path, "theirs", 20);
    EXPECT_TRUE(m_snapshot.IsChanged(m_file));
}

#ifndef _WIN32
TEST_F(FileSnapshotTest, TouchedFileWeCannotReadIsChanged)
{
    if (0 == geteuid())
        GTEST_SKIP() << "root can read every file";

    // the hash is missing too, so it equals the one of a failed read
    m_snapshot.Take(m_file);
    write(m_path, "opened", 10);
    fs::permissions(m_path, fs::perms::none);
    EXPECT_TRUE(m_snapshot.IsChanged(m_file));
}
#endif

TEST_F(FileSnapshotTest, DeletedFileIsNotChanged)
{
    take();
    fs::remove(m_path);
    EXPECT_FALSE(m_snapshot.IsChanged(m_file));
}

TEST_F(FileSnapshotTest, OtherOrNoFileIsNotChanged)
{
    EXPECT_FALSE(m_snapshot.IsChanged(m_file));
    take();
    write(m_path, "theirs", 10);
    write(m_dir / "copy.docx", "copy", 10);
    EXPECT_FALSE(m_snapshot.IsChanged((m_dir / "copy.docx").wstring()));
}
