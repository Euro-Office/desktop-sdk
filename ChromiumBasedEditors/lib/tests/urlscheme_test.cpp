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

// Links of Nextcloud's "Open locally" go to the Nextcloud desktop client
// (OnBeforeBrowse); only those of the form Nextcloud builds.
TEST(UrlScheme, NextcloudOpenLinks)
{
    EXPECT_TRUE(NSUrlScheme::IsNextcloudOpenLink(L"nc://open/test@nextcloud.local/foobar.txt?token=foobar"));
    EXPECT_TRUE(NSUrlScheme::IsNextcloudOpenLink(L"nc://open/alice@cloud.example.com:8443/Documents/Q3%20report.docx?token=AbC123"));
    EXPECT_TRUE(NSUrlScheme::IsNextcloudOpenLink(L"nc://open/a.b_c-d~e@cloud.example.com/x.docx?token=t&x=1"));
    // encodeURIComponent keeps ! ' ( ) *, and user IDs may contain '
    EXPECT_TRUE(NSUrlScheme::IsNextcloudOpenLink(L"nc://open/alice@cloud.example.com/Documents/Q3%20report%20(1).docx?token=AbC123"));
    EXPECT_TRUE(NSUrlScheme::IsNextcloudOpenLink(L"nc://open/o'brien@cloud.example.com/Documents/a.docx?token=AbC123"));
    EXPECT_TRUE(NSUrlScheme::IsNextcloudOpenLink(L"nc://open/alice@cloud.example.com/Wow!%20it's%20*done*.docx?token=t"));
}

TEST(UrlScheme, OtherNextcloudLinksAreNotOpened)
{
    EXPECT_FALSE(NSUrlScheme::IsNextcloudOpenLink(L"nc://open/"));
    EXPECT_FALSE(NSUrlScheme::IsNextcloudOpenLink(L"nc://login/server:https://cloud.example.com"));
    EXPECT_FALSE(NSUrlScheme::IsNextcloudOpenLink(L"NC://open/a@b/c?token=t"));
    EXPECT_FALSE(NSUrlScheme::IsNextcloudOpenLink(L"https://cloud.example.com/nc://open/a@b/c"));
}

// The link reaches a shell on Linux: quotes, spaces and shell syntax are refused
TEST(UrlScheme, NextcloudLinksWithOtherCharactersAreNotOpened)
{
    const wchar_t* arBad[] = {
        L"nc://open/a@b/c'$(touch x)'?token=t",
        L"nc://open/a@b/c\"; id; \"?token=t",
        L"nc://open/a@b/c\"$(id)\"?token=t",
        L"nc://open/a@b/c$HOME?token=t",
        L"nc://open/a@b/`id`?token=t",
        L"nc://open/a@b/c d?token=t",
        L"nc://open/a@b/c;d?token=t",
        L"nc://open/a@b/c|d?token=t",
        L"nc://open/a@b/c\\d?token=t",
        L"nc://open/a@b/c\nd?token=t",
        L"nc://open/a@b/c#d?token=t",
        L"nc://open/a@b/caf\u00e9.docx?token=t",
    };
    for (size_t i = 0; i < sizeof(arBad) / sizeof(arBad[0]); ++i)
        EXPECT_FALSE(NSUrlScheme::IsNextcloudOpenLink(arBad[i])) << "accepted link " << i;
}
