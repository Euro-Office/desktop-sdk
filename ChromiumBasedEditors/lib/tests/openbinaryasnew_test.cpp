/*
 * SPDX-FileCopyrightText: Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <string>
#include "../src/openbinaryasnew.h"

// Opening an editor binary in a new tab (src/openbinaryasnew.h): which folder the
// renderer writes it to, and the url of the new tab.

TEST(OpenBinaryAsNew, LocalDocumentsUseTheirOwnFolder)
{
	// Without this a local document wrote nothing, and the new tab showed a copy of the whole document
	EXPECT_EQ(NSOpenBinaryAsNew::GetDocumentFolder(L"", L"C:/recover/DE_1234"), L"C:/recover/DE_1234");
}

TEST(OpenBinaryAsNew, EncryptedDocumentsKeepTheirFolder)
{
	EXPECT_EQ(NSOpenBinaryAsNew::GetDocumentFolder(L"C:/crypt/doc", L"C:/recover/DE_1234"), L"C:/crypt/doc");
}

TEST(OpenBinaryAsNew, EachCallGetsItsOwnUrl)
{
	EXPECT_NE(NSOpenBinaryAsNew::GetUrl(7, 1), NSOpenBinaryAsNew::GetUrl(7, 2));
	EXPECT_EQ(NSOpenBinaryAsNew::GetUrl(7, 1), L"ascdesktop://open_binary_as_new/7/1");
}

TEST(OpenBinaryAsNew, ReadsTheParentIdBackFromTheUrl)
{
	EXPECT_TRUE(NSOpenBinaryAsNew::IsUrl(NSOpenBinaryAsNew::GetUrl(42, 3)));
	EXPECT_EQ(NSOpenBinaryAsNew::GetParentId(NSOpenBinaryAsNew::GetUrl(42, 3)), 42);
	// the form without a counter, as before
	EXPECT_EQ(NSOpenBinaryAsNew::GetParentId(L"ascdesktop://open_binary_as_new/42"), 42);
}

TEST(OpenBinaryAsNew, RejectsOtherUrls)
{
	EXPECT_FALSE(NSOpenBinaryAsNew::IsUrl(L"ascdesktop://compare/42"));
	EXPECT_EQ(NSOpenBinaryAsNew::GetParentId(L"ascdesktop://compare/42"), -1);
	EXPECT_EQ(NSOpenBinaryAsNew::GetParentId(L"ascdesktop://open_binary_as_new/"), -1);
	EXPECT_EQ(NSOpenBinaryAsNew::GetParentId(L"ascdesktop://open_binary_as_new/x1"), -1);
	EXPECT_EQ(NSOpenBinaryAsNew::GetParentId(L"ascdesktop://open_binary_as_new/99999999999"), -1);
}
