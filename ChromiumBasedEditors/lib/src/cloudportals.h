/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#ifndef CLOUD_PORTALS_H
#define CLOUD_PORTALS_H

#include <string>
#include <vector>
#include "../../../../core/DesktopEditor/common/StringBuilder.h"
#include "portalauthorization.h"

// Checks for the renderer's cloud methods (getCloudKeys, getClouds, updateClouds,
// addCloud) and the portal keys in cloud_info.xml. Without CEF, so tests/ can use it.
namespace NSCloudPortals
{
	// The app loads the start page from a local index.html into a browser's main frame
	// (<app>/index.html, or login/index.html on macOS). Local editor tabs load
	// <app>/editors/web-apps/apps/api/documents/index.html the same way, so exclude it.
	inline bool IsStartPage(const std::string& sFrameUrl, bool bIsMainFrame)
	{
		const std::string sPath = sFrameUrl.substr(0, sFrameUrl.find_first_of("?#"));
		const std::string sPage = "/index.html";
		const std::string sEditors = "/apps/api/documents/index.html";
		auto endsWith = [&sPath](const std::string& sEnd) {
			return sPath.length() >= sEnd.length() && 0 == sPath.compare(sPath.length() - sEnd.length(), sEnd.length(), sEnd);
		};
		return bIsMainFrame && 0 == sPath.find("file:///") && endsWith(sPage) && !endsWith(sEditors);
	}

	// Whether sUrl is the portal sPortal or a page on it: "https://cloud.example.com/nc/apps"
	// is on "https://Cloud.example.com/nc", "https://cloud.example.com/nc2" is not
	inline bool IsOnPortal(const std::string& sUrl, const std::string& sPortal)
	{
		std::string sPrefix = CPortalAuthorization::NormalizePrefix(sPortal);
		std::string sUrlPrefix = CPortalAuthorization::NormalizePrefix(sUrl.substr(0, sUrl.find_first_of("?#")));
		return !sPrefix.empty() && 0 == sUrlPrefix.compare(0, sPrefix.length(), sPrefix);
	}

	// Index of the portal in arPortals that sUrl is or is a page of, the most specific one
	// ("https://x/nc" before "https://x"); -1 if none
	inline int FindPortal(const std::string& sUrl, const std::vector<std::string>& arPortals)
	{
		int nFound = -1;
		size_t nFoundLength = 0;
		for (size_t i = 0; i < arPortals.size(); ++i)
		{
			size_t nLength = CPortalAuthorization::NormalizePrefix(arPortals[i]).length();
			if (IsOnPortal(sUrl, arPortals[i]) && (nFound < 0 || nLength > nFoundLength))
			{
				nFound = (int)i;
				nFoundLength = nLength;
			}
		}
		return nFound;
	}

	// For an attribute value in cloud_info.xml
	inline std::wstring EncodeXmlAttribute(const std::wstring& sValue)
	{
		NSStringUtils::CStringBuilder oBuilder;
		oBuilder.WriteEncodeXmlString(sValue);
		return oBuilder.GetData();
	}
}

#endif // CLOUD_PORTALS_H
