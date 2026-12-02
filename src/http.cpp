// SPDX-License-Identifier: GPL-2.0-or-later
#include "http.h"
#include <fstream>
#include <vector>

static const char *USER_AGENT = "Arcadia/" ARCADIA_VERSION;

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>

namespace http
{

static std::wstring widen(const std::string& s)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
	std::wstring w(n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
	return w;
}

static std::string lastError(const char *what)
{
	return std::string(what) + " failed (error " + std::to_string(GetLastError()) + ")";
}

// Runs one request; sink receives the body in chunks and returns false to stop.
static bool request(const std::string& url, const std::function<bool(const char *, size_t, uint64_t)>& sink,
		std::string& error)
{
	std::wstring wurl = widen(url);
	URL_COMPONENTS parts{};
	parts.dwStructSize = sizeof(parts);
	wchar_t host[256], path[4096];
	parts.lpszHostName = host;
	parts.dwHostNameLength = 256;
	parts.lpszUrlPath = path;
	parts.dwUrlPathLength = 4096;
	if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &parts))
	{
		error = "bad URL: " + url;
		return false;
	}
	HINTERNET session = WinHttpOpen(widen(USER_AGENT).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
			WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (!session)
	{
		error = lastError("WinHttpOpen");
		return false;
	}
	bool ok = false;
	HINTERNET connect = WinHttpConnect(session, host, parts.nPort, 0);
	HINTERNET req = connect ? WinHttpOpenRequest(connect, L"GET", path, nullptr, WINHTTP_NO_REFERER,
			WINHTTP_DEFAULT_ACCEPT_TYPES, parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
	if (!req)
		error = lastError("opening the connection");
	else if (!WinHttpSendRequest(req, L"Accept: */*\r\n", (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
			|| !WinHttpReceiveResponse(req, nullptr))
		error = lastError("sending the request");
	else
	{
		DWORD status = 0, size = sizeof(status);
		WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
				WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
		wchar_t lenBuf[32];
		DWORD lenSize = sizeof(lenBuf);
		uint64_t total = 0;
		if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
				lenBuf, &lenSize, WINHTTP_NO_HEADER_INDEX))
			total = _wcstoui64(lenBuf, nullptr, 10);
		if (status != 200)
			error = "HTTP " + std::to_string(status) + " from " + url;
		else
		{
			ok = true;
			std::vector<char> buf(1 << 16);
			for (;;)
			{
				DWORD got = 0;
				if (!WinHttpReadData(req, buf.data(), (DWORD)buf.size(), &got))
				{
					error = lastError("reading the download");
					ok = false;
					break;
				}
				if (got == 0)
					break;
				if (!sink(buf.data(), got, total))
				{
					ok = false;
					if (error.empty())
						error = "cancelled";
					break;
				}
			}
		}
	}
	if (req) WinHttpCloseHandle(req);
	if (connect) WinHttpCloseHandle(connect);
	WinHttpCloseHandle(session);
	return ok;
}

}

#else
#include <curl/curl.h>

namespace http
{

struct CurlSink
{
	const std::function<bool(const char *, size_t, uint64_t)> *sink;
	CURL *curl;
};

static size_t onData(char *p, size_t size, size_t n, void *user)
{
	CurlSink *s = (CurlSink *)user;
	curl_off_t total = 0;
	curl_easy_getinfo(s->curl, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &total);
	return (*s->sink)(p, size * n, total > 0 ? (uint64_t)total : 0) ? size * n : 0;
}

static bool request(const std::string& url, const std::function<bool(const char *, size_t, uint64_t)>& sink,
		std::string& error)
{
	CURL *curl = curl_easy_init();
	if (!curl)
	{
		error = "curl_easy_init failed";
		return false;
	}
	CurlSink s{ &sink, curl };
	curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(curl, CURLOPT_USERAGENT, USER_AGENT);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, onData);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &s);
	curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
	CURLcode rc = curl_easy_perform(curl);
	curl_easy_cleanup(curl);
	if (rc != CURLE_OK)
	{
		if (error.empty())
			error = std::string(curl_easy_strerror(rc)) + " (" + url + ")";
		return false;
	}
	return true;
}

}
#endif

namespace http
{

bool get(const std::string& url, std::string& body, std::string& error)
{
	body.clear();
	return request(url, [&](const char *p, size_t n, uint64_t) {
		if (body.size() + n > (16u << 20))
		{
			error = "response too large: " + url;
			return false;
		}
		body.append(p, n);
		return true;
	}, error);
}

bool download(const std::string& url, const std::filesystem::path& to,
		const Progress& progress, const std::atomic<bool>& cancel, std::string& error)
{
	std::ofstream f(to, std::ios::binary | std::ios::trunc);
	if (!f)
	{
		error = "can't write the download";
		return false;
	}
	uint64_t done = 0;
	bool ok = request(url, [&](const char *p, size_t n, uint64_t total) {
		if (cancel)
		{
			error = "cancelled";
			return false;
		}
		f.write(p, (std::streamsize)n);
		if (!f)
		{
			error = "writing the download failed (disk full?)";
			return false;
		}
		done += n;
		if (progress)
			progress(done, total);
		return true;
	}, error);
	f.close();
	return ok && !f.fail();
}

}
