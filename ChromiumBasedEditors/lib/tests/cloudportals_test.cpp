/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include "../src/cloudportals.h"

// Checks of the renderer's cloud methods (src/cloudportals.h)

TEST(CloudPortalsStartPage, IsTheLocalMainFrame)
{
	EXPECT_TRUE(NSCloudPortals::IsStartPage("file:///opt/euro-office/index.html?lang=en", true));
	EXPECT_TRUE(NSCloudPortals::IsStartPage("file:///Applications/Euro-Office.app/Contents/Resources/login/index.html", true));
}

TEST(CloudPortalsStartPage, OtherFramesAreNot)
{
	EXPECT_FALSE(NSCloudPortals::IsStartPage("file:///opt/euro-office/index.html", false));
	EXPECT_FALSE(NSCloudPortals::IsStartPage("https://cloud.example.com/nc/", true));
	EXPECT_FALSE(NSCloudPortals::IsStartPage("onlyoffice://plugin/ai-agent/index.html", false));
	EXPECT_FALSE(NSCloudPortals::IsStartPage("about:blank", true));
	EXPECT_FALSE(NSCloudPortals::IsStartPage("data:text/html,file:///", true));
	EXPECT_FALSE(NSCloudPortals::IsStartPage("", true));
}
