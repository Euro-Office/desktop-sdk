/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include "../src/localcacerts.h"

// CA certificates added to the Linux system trust store (src/localcacerts.h)

namespace fs = std::filesystem;

namespace {

const std::string kPemA = "-----BEGIN CERTIFICATE-----\nMIIBAAEC\nREVG\n-----END CERTIFICATE-----\n";
const std::string kPemB = "-----BEGIN CERTIFICATE-----\r\nMIIBBBBB\r\n-----END CERTIFICATE-----\r\n";

class LocalCaCerts : public testing::Test
{
protected:
	void SetUp() override
	{
		char tmpl[] = "/tmp/localcacerts_XXXXXX";
		ASSERT_NE(mkdtemp(tmpl), nullptr);
		root = tmpl;
	}
	void TearDown() override { fs::remove_all(root); }
	void Write(const std::string& rel, const std::string& content)
	{
		fs::create_directories((root / rel).parent_path());
		std::ofstream(root / rel, std::ios::binary) << content;
	}
	fs::path root;
};

} // namespace

TEST(LocalCaCertsBase64, EncodesAllPaddings)
{
	EXPECT_EQ(NSLocalCaCerts::Base64Encode(""), "");
	EXPECT_EQ(NSLocalCaCerts::Base64Encode("f"), "Zg==");
	EXPECT_EQ(NSLocalCaCerts::Base64Encode("fo"), "Zm8=");
	EXPECT_EQ(NSLocalCaCerts::Base64Encode("foo"), "Zm9v");
	EXPECT_EQ(NSLocalCaCerts::Base64Encode(std::string("\x30\x82\xff", 3)), "MIL/");
}

TEST(LocalCaCertsParse, TakesEveryPemCertificate)
{
	auto certs = NSLocalCaCerts::ParseCertificates("comment\n" + kPemA + "between\n" + kPemB);
	ASSERT_EQ(certs.size(), 2u);
	EXPECT_EQ(certs[0], "MIIBAAECREVG");
	EXPECT_EQ(certs[1], "MIIBBBBB");
}

TEST(LocalCaCertsParse, TakesDerAndSkipsOtherFiles)
{
	auto der = NSLocalCaCerts::ParseCertificates(std::string("\x30\x82\x01\x0a\x02", 5));
	ASSERT_EQ(der.size(), 1u);
	EXPECT_EQ(der[0], "MIIBCgI=");
	EXPECT_TRUE(NSLocalCaCerts::ParseCertificates("not a certificate").empty());
	EXPECT_TRUE(NSLocalCaCerts::ParseCertificates("-----BEGIN CERTIFICATE-----\nMIIB").empty());
}

TEST_F(LocalCaCerts, ReadsCertificateFilesInFoldersAndSubfolders)
{
	Write("a/company.crt", kPemA);
	Write("a/sub/other.pem", kPemB);
	Write("a/readme.txt", kPemB + kPemA);
	Write("b/company-copy.crt", kPemA);

	auto certs = NSLocalCaCerts::Read({(root / "a").string(), (root / "missing").string(), (root / "b").string()});
	ASSERT_EQ(certs.size(), 2u);
	EXPECT_EQ(certs[0], "MIIBAAECREVG");
	EXPECT_EQ(certs[1], "MIIBBBBB");
}

TEST_F(LocalCaCerts, NothingWithoutFolders)
{
	EXPECT_TRUE(NSLocalCaCerts::Read({(root / "missing").string()}).empty());
	EXPECT_TRUE(NSLocalCaCerts::Read({}).empty());
}
