/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#ifndef PLUGIN_STORE_H
#define PLUGIN_STORE_H

#include <algorithm>
#include <string>

// Where a plugin from the store is downloaded from. Free of CEF so tests/ can use it.
namespace NSPluginStore
{
	// Plugin folder names in the store; anything else could leave the release folder
	inline bool IsValidName(const std::wstring& sName)
	{
		if (sName.empty())
			return false;
		for (wchar_t c : sName)
		{
			bool bValid = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_' || c == L'-';
			if (!bValid)
				return false;
		}
		return true;
	}

	// The release assets of Euro-Office/plugins, one <name>.plugin per plugin. "" for an invalid name
	inline std::wstring GetReleasePackageUrl(const std::wstring& sName)
	{
		if (!IsValidName(sName))
			return L"";
		return L"https://github.com/Euro-Office/plugins/releases/latest/download/" + sName + L".plugin";
	}

	// sBaseUrl is the plugin's folder in the store,
	// e.g. https://euro-office.github.io/plugins/sdkjs-plugins/content/<name>/. "" for an invalid name
	inline std::wstring GetPackageUrl(const std::wstring& sBaseUrl)
	{
		std::wstring::size_type pos = sBaseUrl.rfind(L"/", sBaseUrl.length() - 2);
		std::wstring sName = (std::wstring::npos == pos) ? sBaseUrl : sBaseUrl.substr(pos);
		sName.erase(std::remove(sName.begin(), sName.end(), L'/'), sName.end());
		if (!IsValidName(sName))
			return L"";

		if (0 == sBaseUrl.find(L"https://euro-office.github.io/plugins/"))
			return GetReleasePackageUrl(sName);
		if (0 == sBaseUrl.find(L"https://onlyoffice.github.io"))
			return L"https://github.com/ONLYOFFICE/onlyoffice.github.io/releases/latest/download/" + sName + L".plugin";
		if (0 == sBaseUrl.find(L"https://onlyoffice-plugins.github.io/onlyoffice.github.io"))
			return L"https://github.com/ONLYOFFICE-PLUGINS/onlyoffice.github.io/releases/latest/download/" + sName + L".plugin";
		return sBaseUrl + L"/deploy/" + sName + L".plugin";
	}
}

#endif // PLUGIN_STORE_H
