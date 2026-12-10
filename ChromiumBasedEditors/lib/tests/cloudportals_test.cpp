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

TEST(CloudPortalsStartPage, OtherLocalPagesAreNot)
{
	EXPECT_FALSE(NSCloudPortals::IsStartPage("file:///opt/euro-office/editors/web-apps/apps/api/documents/index.html?doctype=word", true));
	EXPECT_FALSE(NSCloudPortals::IsStartPage("file:///C:/Program%20Files/Euro-Office/editors/web-apps/apps/api/documents/index.html", true));
	EXPECT_FALSE(NSCloudPortals::IsStartPage("file:///Applications/Euro-Office.app/Contents/Resources/login/acknowledgments.html", true));
	EXPECT_FALSE(NSCloudPortals::IsStartPage("file:///home/me/Downloads/page.html#/index.html", true));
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

TEST(CloudPortalsMatch, PortalAndItsPages)
{
	const std::string PORTAL = "https://Cloud.example.com/nc";
	EXPECT_TRUE(NSCloudPortals::IsOnPortal("https://cloud.example.com/nc", PORTAL));
	EXPECT_TRUE(NSCloudPortals::IsOnPortal("https://cloud.example.com/nc/", PORTAL));
	EXPECT_TRUE(NSCloudPortals::IsOnPortal("https://cloud.example.com/nc/index.php/apps/files?dir=/", PORTAL));
	EXPECT_TRUE(NSCloudPortals::IsOnPortal("https://cloud.example.com/nc#top", PORTAL));
}

TEST(CloudPortalsMatch, OtherAddressesAreNotThePortal)
{
	const std::string PORTAL = "https://cloud.example.com/nc";
	EXPECT_FALSE(NSCloudPortals::IsOnPortal("https://cloud.example.com/nc2", PORTAL));
	EXPECT_FALSE(NSCloudPortals::IsOnPortal("https://cloud.example.com/", PORTAL));
	EXPECT_FALSE(NSCloudPortals::IsOnPortal("https://cloud.example.com.example.org/nc", PORTAL));
	EXPECT_FALSE(NSCloudPortals::IsOnPortal("https://example.com/nc", PORTAL));
	EXPECT_FALSE(NSCloudPortals::IsOnPortal("http://cloud.example.com/nc", PORTAL));
	EXPECT_FALSE(NSCloudPortals::IsOnPortal("https://other.example/?u=https://cloud.example.com/nc", PORTAL));
	EXPECT_FALSE(NSCloudPortals::IsOnPortal("cloud.example.com", PORTAL));
	EXPECT_FALSE(NSCloudPortals::IsOnPortal("", PORTAL));
	EXPECT_FALSE(NSCloudPortals::IsOnPortal("https://cloud.example.com/nc", ""));
}

TEST(CloudPortalsMatch, FindsTheMostSpecificPortal)
{
	const std::vector<std::string> PORTALS = {"https://x.example", "https://x.example/nc", "https://y.example"};
	EXPECT_EQ(NSCloudPortals::FindPortal("https://x.example/nc/apps/files", PORTALS), 1);
	EXPECT_EQ(NSCloudPortals::FindPortal("https://x.example/nc2", PORTALS), 0);
	EXPECT_EQ(NSCloudPortals::FindPortal("https://y.example/", PORTALS), 2);
	EXPECT_EQ(NSCloudPortals::FindPortal("https://z.example/", PORTALS), -1);

	const std::vector<std::string> REVERSED = {"https://x.example/nc", "https://x.example"};
	EXPECT_EQ(NSCloudPortals::FindPortal("https://x.example/nc/apps/files", REVERSED), 0);
}
