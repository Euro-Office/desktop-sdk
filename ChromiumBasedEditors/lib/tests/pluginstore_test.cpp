/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include "../src/pluginstore.h"

// Where store installs download a plugin package from (src/pluginstore.h,
// PluginInstall in client_renderer_wrapper.cpp and InstallPluginFromStore in plugins.h).

TEST(PluginStore, EuroOfficeStoreInstallsFromOurReleases)
{
    EXPECT_EQ(NSPluginStore::GetPackageUrl(L"https://euro-office.github.io/plugins/sdkjs-plugins/content/ocr/"),
              L"https://github.com/Euro-Office/plugins/releases/latest/download/ocr.plugin");
    EXPECT_EQ(NSPluginStore::GetPackageUrl(L"https://euro-office.github.io/plugins/sdkjs-plugins/content/ocr"),
              L"https://github.com/Euro-Office/plugins/releases/latest/download/ocr.plugin");
}

TEST(PluginStore, InstallByNameUsesOurReleases)
{
    EXPECT_EQ(NSPluginStore::GetReleasePackageUrl(L"drawio"),
              L"https://github.com/Euro-Office/plugins/releases/latest/download/drawio.plugin");
}

TEST(PluginStore, OnlyofficeStoresKeepTheirReleases)
{
    EXPECT_EQ(NSPluginStore::GetPackageUrl(L"https://onlyoffice.github.io/sdkjs-plugins/content/ocr/"),
              L"https://github.com/ONLYOFFICE/onlyoffice.github.io/releases/latest/download/ocr.plugin");
    EXPECT_EQ(NSPluginStore::GetPackageUrl(L"https://onlyoffice-plugins.github.io/onlyoffice.github.io/sdkjs-plugins/content/ocr/"),
              L"https://github.com/ONLYOFFICE-PLUGINS/onlyoffice.github.io/releases/latest/download/ocr.plugin");
}

TEST(PluginStore, OtherStoresUseTheirDeployFolder)
{
    EXPECT_EQ(NSPluginStore::GetPackageUrl(L"https://example.com/sdkjs-plugins/content/ocr"),
              L"https://example.com/sdkjs-plugins/content/ocr/deploy/ocr.plugin");
}

TEST(PluginStore, NamesThatLeaveTheReleaseFolderGetNoUrl)
{
    EXPECT_EQ(NSPluginStore::GetReleasePackageUrl(L"../../../../ONLYOFFICE/onlyoffice.github.io/releases/latest/download/ocr"), L"");
    EXPECT_EQ(NSPluginStore::GetReleasePackageUrl(L"ocr%2F.."), L"");
    EXPECT_EQ(NSPluginStore::GetReleasePackageUrl(L"ocr?x"), L"");
    EXPECT_EQ(NSPluginStore::GetReleasePackageUrl(L""), L"");
    EXPECT_EQ(NSPluginStore::GetPackageUrl(L"https://euro-office.github.io/plugins/sdkjs-plugins/content/../"), L"");
}
