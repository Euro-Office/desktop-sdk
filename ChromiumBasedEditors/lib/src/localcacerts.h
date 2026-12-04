/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#ifndef LOCAL_CA_CERTS_H
#define LOCAL_CA_CERTS_H

// CA certificates an administrator added to the Linux system trust store.
//
// Chromium on Linux trusts its own root store and the NSS database in
// ~/.pki/nssdb, but not the system store (/etc/ssl/certs), so servers signed
// by a private CA fail in the app although curl and other apps accept them.
// The app hands these certificates to Chromium as additional trust anchors
// (the "certificates.ca_certificates" preference, which the CACertificates
// policy sets in Chrome).
//
// Only the folders where certificates are added locally are read, not the
// whole system bundle: the bundle also has public roots that Chromium's root
// store distrusts on purpose.

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>
#include <filesystem>

namespace NSLocalCaCerts
{
	// Debian/Ubuntu, Fedora/RHEL, Arch, openSUSE
	inline std::vector<std::string> DefaultDirs()
	{
		return {
			"/usr/local/share/ca-certificates",
			"/etc/pki/ca-trust/source/anchors",
			"/usr/share/pki/ca-trust-source/anchors",
			"/etc/ca-certificates/trust-source/anchors",
			"/usr/share/ca-certificates/trust-source/anchors",
			"/etc/pki/trust/anchors",
			"/usr/share/pki/trust/anchors"
		};
	}

	inline std::string Base64Encode(const std::string& data)
	{
		static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		std::string out;
		out.reserve(((data.size() + 2) / 3) * 4);
		size_t i = 0;
		for (; i + 2 < data.size(); i += 3)
		{
			unsigned int n = ((unsigned char)data[i] << 16) | ((unsigned char)data[i + 1] << 8) | (unsigned char)data[i + 2];
			out += abc[(n >> 18) & 63]; out += abc[(n >> 12) & 63]; out += abc[(n >> 6) & 63]; out += abc[n & 63];
		}
		if (i + 1 == data.size())
		{
			unsigned int n = (unsigned char)data[i] << 16;
			out += abc[(n >> 18) & 63]; out += abc[(n >> 12) & 63]; out += "==";
		}
		else if (i + 2 == data.size())
		{
			unsigned int n = ((unsigned char)data[i] << 16) | ((unsigned char)data[i + 1] << 8);
			out += abc[(n >> 18) & 63]; out += abc[(n >> 12) & 63]; out += abc[(n >> 6) & 63]; out += '=';
		}
		return out;
	}

	// The certificates of one file, as base64 DER: every PEM certificate in
	// it, or the file itself when it is a DER certificate.
	inline std::vector<std::string> ParseCertificates(const std::string& content)
	{
		static const std::string begin = "-----BEGIN CERTIFICATE-----";
		static const std::string end = "-----END CERTIFICATE-----";
		std::vector<std::string> certs;

		size_t pos = content.find(begin);
		if (pos == std::string::npos)
		{
			// DER: an ASN.1 SEQUENCE
			if (content.size() > 4 && (unsigned char)content[0] == 0x30)
				certs.push_back(Base64Encode(content));
			return certs;
		}

		while (pos != std::string::npos)
		{
			size_t start = pos + begin.size();
			size_t stop = content.find(end, start);
			if (stop == std::string::npos)
				break;
			std::string b64;
			for (size_t i = start; i < stop; ++i)
			{
				char c = content[i];
				if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/' || c == '=')
					b64 += c;
			}
			if (!b64.empty())
				certs.push_back(b64);
			pos = content.find(begin, stop + end.size());
		}
		return certs;
	}

	inline bool IsCertificateFile(const std::filesystem::path& path)
	{
		std::string ext = path.extension().string();
		std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
		return ext == ".crt" || ext == ".pem" || ext == ".cer" || ext == ".der";
	}

	// Certificates in the folders and their subfolders, without duplicates,
	// in a stable order
	inline std::vector<std::string> Read(const std::vector<std::string>& dirs = DefaultDirs())
	{
		namespace fs = std::filesystem;
		std::vector<fs::path> files;
		for (const std::string& dir : dirs)
		{
			std::error_code ec;
			if (!fs::is_directory(dir, ec))
				continue;
			for (fs::recursive_directory_iterator it(dir, fs::directory_options::follow_directory_symlink | fs::directory_options::skip_permission_denied, ec), last;
				 !ec && it != last; it.increment(ec))
			{
				std::error_code fec;
				if (fs::is_regular_file(it->path(), fec) && IsCertificateFile(it->path()))
					files.push_back(it->path());
			}
		}
		std::sort(files.begin(), files.end());

		std::vector<std::string> certs;
		for (const fs::path& file : files)
		{
			std::ifstream stream(file, std::ios::binary);
			if (!stream)
				continue;
			std::string content((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
			for (const std::string& cert : ParseCertificates(content))
			{
				if (std::find(certs.begin(), certs.end(), cert) == certs.end())
					certs.push_back(cert);
			}
		}
		return certs;
	}
}

#endif // LOCAL_CA_CERTS_H
