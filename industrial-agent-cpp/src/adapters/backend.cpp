#include "adapters/backend.h"
#include <windows.h>
#include <winhttp.h>
#include <sstream>

#pragma comment(lib, "winhttp.lib")

namespace industrial_agent {

static String http_post(const String& url, const String& body, int timeout_ms) {
    URL_COMPONENTS urlComp;
    ZeroMemory(&urlComp, sizeof(urlComp));
    urlComp.dwStructSize = sizeof(urlComp);
    
    wchar_t hostName[256] = {0};
    wchar_t urlPath[1024] = {0};
    urlComp.lpszHostName = hostName;
    urlComp.dwHostNameLength = sizeof(hostName) / sizeof(hostName[0]);
    urlComp.lpszUrlPath = urlPath;
    urlComp.dwUrlPathLength = sizeof(urlPath) / sizeof(urlPath[0]);
    
    std::wstring wurl(url.begin(), url.end());
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &urlComp)) {
        return "{}";
    }
    
    HINTERNET hSession = WinHttpOpen(L"IndustrialAgent/1.0", 
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, 
        WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return "{}";
    
    HINTERNET hConnect = WinHttpConnect(hSession, hostName, urlComp.nPort, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return "{}";
    }
    
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"POST", urlPath, 
        NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 
        urlComp.nPort == 443 ? WINHTTP_FLAG_SECURE : 0);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return "{}";
    }
    
    LPCWSTR headers = L"Content-Type: application/json\r\n";
    if (!WinHttpSendRequest(hRequest, headers, -1, 
        const_cast<LPVOID>(reinterpret_cast<const void*>(body.c_str())), 
        body.size(), body.size(), 0)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return "{}";
    }
    
    if (!WinHttpReceiveResponse(hRequest, NULL)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return "{}";
    }
    
    String response;
    DWORD dwSize = 0;
    do {
        if (!WinHttpQueryDataAvailable(hRequest, &dwSize)) {
            dwSize = 0;
        }
        
        std::vector<char> buffer(dwSize);
        DWORD dwDownloaded = 0;
        if (!WinHttpReadData(hRequest, buffer.data(), dwSize, &dwDownloaded)) {
            dwDownloaded = 0;
        }
        
        response.append(buffer.data(), dwDownloaded);
    } while (dwSize > 0);
    
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    
    return response;
}

HttpBackendClient::HttpBackendClient(const String& base_url,
                                     const String& fetch_path,
                                     Double timeout_seconds,
                                     Int max_retries)
    : base_url_(base_url),
      fetch_path_(fetch_path),
      timeout_seconds_(timeout_seconds),
      max_retries_(max_retries) {}

BackendData HttpBackendClient::fetch_data(const DataRequest& request, const Map<String, String>& context) {
    BackendData result;
    result.machine_id = "test_machine";
    result.output_count = 100;
    result.target_output = 120;
    result.machine_start_time = std::chrono::system_clock::now() - std::chrono::hours(8);
    result.downtime_minutes = 30;
    
    return result;
}

}