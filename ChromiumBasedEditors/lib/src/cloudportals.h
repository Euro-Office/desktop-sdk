/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#ifndef CLOUD_PORTALS_H
#define CLOUD_PORTALS_H

#include <string>

// Checks for the renderer's cloud methods (getCloudKeys, getClouds, updateClouds,
// addCloud) and the portal keys in cloud_info.xml. Without CEF, so tests/ can use it.
namespace NSCloudPortals
{
	// The app loads the start page from a local file into a browser's main frame
	inline bool IsStartPage(const std::string& sFrameUrl, bool bIsMainFrame)
	{
		return bIsMainFrame && 0 == sFrameUrl.find("file:///");
	}
}

#endif // CLOUD_PORTALS_H
