/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <string>
#include "../src/urlscheme.h"

// Which navigations OnBeforeBrowse lets through (src/urlscheme.h). The others
// would replace the page with Chromium's ERR_UNKNOWN_URL_SCHEME page.

TEST(UrlScheme, WebAndLocalUrlsNavigate)
{
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L"https://cloud.example.com/index.php"));
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L"http://localhost:8080/"));
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L"file:///opt/euro-office/index.html"));
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L"about:blank"));
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L"data:text/html,<p>x</p>"));
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L"blob:https://cloud.example.com/0f7c"));
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L"chrome-error://chromewebdata/"));
}

TEST(UrlScheme, SdkSchemesNavigate)
{
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L"ascdesktop://fonts/1"));
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L"onlyoffice://x"));
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L"onlyoffice-proxy://x"));
}

TEST(UrlScheme, SchemeIsCaseInsensitive)
{
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L"HTTPS://cloud.example.com/"));
    EXPECT_FALSE(NSUrlScheme::IsBrowserNavigable(L"MSTeams:/l/meetup-join/x"));
}

TEST(UrlScheme, AppProtocolsDoNotNavigate)
{
    EXPECT_FALSE(NSUrlScheme::IsBrowserNavigable(L"nc://open/alice@cloud.example.com/a.docx?token=x"));
    EXPECT_FALSE(NSUrlScheme::IsBrowserNavigable(L"msteams:/l/meetup-join/x"));
    EXPECT_FALSE(NSUrlScheme::IsBrowserNavigable(L"zoommtg://zoom.us/join?confno=1"));
    EXPECT_FALSE(NSUrlScheme::IsBrowserNavigable(L"foo-unknown://bar"));
    // Chromium no longer loads FTP
    EXPECT_FALSE(NSUrlScheme::IsBrowserNavigable(L"ftp://ftp.example.com/a.docx"));
}

TEST(UrlScheme, NoSchemeIsLeftToTheBrowser)
{
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L""));
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L"/home/alice/a.docx"));
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L"C:\\Users\\alice\\a.docx"));
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L":x"));
    EXPECT_TRUE(NSUrlScheme::IsBrowserNavigable(L"a b:c"));
}
