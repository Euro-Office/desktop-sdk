/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <vector>
#include "../src/cloudportals.h"
#include "../../../../core/DesktopEditor/xml/include/xmlutils.h"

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

TEST(CloudPortalsXml, EncodesAttributeValues)
{
	EXPECT_EQ(NSCloudPortals::EncodeXmlAttribute(L"https://cloud.example.com/nc"), L"https://cloud.example.com/nc");
	EXPECT_EQ(NSCloudPortals::EncodeXmlAttribute(L"a\"b<c>d&e'f"), L"a&quot;b&lt;c&gt;d&amp;e&apos;f");
}

// One portal with a quote in its address must not make cloud_info.xml unreadable
TEST(CloudPortalsXml, ValuesRoundTrip)
{
	const std::wstring sUrl = L"https://cloud.example.com/\"><x a=\"&";
	const std::wstring sXml = L"<portals><portal url=\"" + NSCloudPortals::EncodeXmlAttribute(sUrl) + L"\"><key id=\"k\" value=\"v\" /></portal></portals>";

	XmlUtils::CXmlNode oRoot;
	ASSERT_TRUE(oRoot.FromXmlString(sXml));
	std::vector<XmlUtils::CXmlNode> oPortals;
	ASSERT_TRUE(oRoot.GetChilds(oPortals));
	ASSERT_EQ(oPortals.size(), 1u);
	EXPECT_EQ(oPortals[0].GetAttribute(L"url"), sUrl);
	EXPECT_EQ(oPortals[0].GetNodes(L"key").size(), 1u);
}
