/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#ifndef URL_SCHEME_H
#define URL_SCHEME_H

#include <string>

// Used by OnBeforeBrowse in cefview.cpp; kept free of CEF headers so it can be
// tested alone.
namespace NSUrlScheme
{
	// Whether the browser can load the URL itself. Links to other schemes (app
	// protocols like msteams: or zoommtg:) end in Chromium's
	// ERR_UNKNOWN_URL_SCHEME page, which replaces the current page.
	inline bool IsBrowserNavigable(const std::wstring& sUrl)
	{
		std::wstring::size_type nColon = sUrl.find(L':');
		if (std::wstring::npos == nColon || nColon < 2) // no scheme, or a drive letter
			return true;

		std::wstring sScheme = sUrl.substr(0, nColon);
		for (wchar_t& c : sScheme)
		{
			if (c >= L'A' && c <= L'Z')
				c = c - L'A' + L'a';
			else if (!((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'+' || c == L'-' || c == L'.'))
				return true; // not a scheme, leave it to the browser
		}

		static const wchar_t* arSchemes[] = {
			L"http", L"https", L"file", L"data", L"blob", L"filesystem", L"about", L"javascript",
			L"view-source", L"devtools", L"chrome", L"chrome-error", L"chrome-untrusted", L"chrome-extension",
			// registered by the SDK (cefwrapper/client_scheme_wrapper.cpp)
			L"ascdesktop", L"onlyoffice", L"onlyoffice-proxy"
		};
		for (const wchar_t* sKnown : arSchemes)
		{
			if (sScheme == sKnown)
				return true;
		}
		return false;
	}

	// Whether the URL is a link of Nextcloud's "Open locally" for the Nextcloud
	// desktop client, nc://open/<user>@<host>/<path>?token=<token> (see
	// apps/files/src/actions/openLocallyAction.ts in nextcloud/server), made
	// only of the characters such links use. The path is encoded with
	// encodeURIComponent, which keeps ! ' ( ) * as they are, and the user ID
	// isn't encoded at all and may contain '. The link goes to the system, and
	// so to a shell on Linux (xdg-open "<url>" in desktop-apps' Utils::openUrl):
	// these characters are plain text in double quotes, anything else must not
	// get through.
	inline bool IsNextcloudOpenLink(const std::wstring& sUrl)
	{
		static const std::wstring sPrefix = L"nc://open/";
		if (0 != sUrl.compare(0, sPrefix.length(), sPrefix) || sUrl.length() == sPrefix.length())
			return false;

		for (std::wstring::size_type i = sPrefix.length(); i < sUrl.length(); ++i)
		{
			wchar_t c = sUrl[i];
			bool bAllowed = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9');
			if (!bAllowed)
			{
				switch (c)
				{
				case L'-': case L'.': case L'_': case L'~': case L'/': case L'?':
				case L'=': case L'&': case L'%': case L':': case L'@':
				case L'!': case L'\'': case L'(': case L')': case L'*':
					bAllowed = true;
					break;
				default:
					break;
				}
			}
			if (!bAllowed)
				return false;
		}
		return true;
	}
}

#endif // URL_SCHEME_H
