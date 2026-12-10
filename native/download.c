#include "netfx48.h"
#include <winhttp.h>
#include <shlobj.h>

static long long FileSize(const WCHAR *path)
{
    WIN32_FILE_ATTRIBUTE_DATA data;

    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data))
        return 0;
    return ((long long)data.nFileSizeHigh << 32) | data.nFileSizeLow;
}

static void DirectoryOf(const WCHAR *path, WCHAR *out, int cch)
{
    int i;
    int last = -1;

    CopyW(out, cch, path);
    for (i = 0; out[i] != L'\0'; i++)
    {
        if (out[i] == L'\\' || out[i] == L'/')
            last = i;
    }
    if (last > 0)
        out[last] = L'\0';
}

static BOOL TryDownload(const WCHAR *url, const WCHAR *path,
                        DownloadProgressCallback callback, void *user,
                        WCHAR *error, int cchError)
{
    URL_COMPONENTS parts;
    WCHAR host[256];
    WCHAR urlPath[2048];
    WCHAR fullPath[3072];
    HINTERNET session = NULL;
    HINTERNET connect = NULL;
    HINTERNET request = NULL;
    HANDLE file = INVALID_HANDLE_VALUE;
    DWORD status = 0;
    DWORD length = sizeof(status);
    DWORD total = 0;
    DWORD totalLength = sizeof(total);
    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    DWORD protocols;
    long long received = 0;
    ULONGLONG started = GetTickCount64();
    BOOL ok = FALSE;

    ZeroMemory(&parts, sizeof(parts));
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = (DWORD)-1;
    parts.dwUrlPathLength = (DWORD)-1;
    parts.dwExtraInfoLength = (DWORD)-1;

    if (!WinHttpCrackUrl(url, 0, 0, &parts))
    {
        FormatW(error, cchError, L"下载失败：%s", url);
        return FALSE;
    }

    CopyW(host, 256, parts.lpszHostName);
    if (parts.dwHostNameLength < 256)
        host[parts.dwHostNameLength] = L'\0';
    else
        host[255] = L'\0';
    CopyW(urlPath, 2048, parts.lpszUrlPath);
    if (parts.dwUrlPathLength < 2048)
        urlPath[parts.dwUrlPathLength] = L'\0';
    CopyW(fullPath, 3072, urlPath);
    if (parts.dwExtraInfoLength > 0 && parts.dwExtraInfoLength < 1024)
    {
        WCHAR extra[1024];
        CopyW(extra, 1024, parts.lpszExtraInfo);
        extra[parts.dwExtraInfoLength] = L'\0';
        lstrcatW(fullPath, extra);
    }

    session = WinHttpOpen(L"Mozilla/5.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                          WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == NULL)
        goto cleanup;

    WinHttpSetTimeouts(session, 30000, 30000, 60000, 30000);

    connect = WinHttpConnect(session, host, parts.nPort, 0);
    if (connect == NULL)
        goto cleanup;

    request = WinHttpOpenRequest(connect, L"GET", fullPath, NULL,
                                 WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                 (parts.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0);
    if (request == NULL)
        goto cleanup;

    WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect));

    protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_1
        | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
    WinHttpSetOption(request, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));

    if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, NULL, 0, 0, 0))
        goto cleanup;
    if (!WinHttpReceiveResponse(request, NULL))
        goto cleanup;

    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &length, WINHTTP_NO_HEADER_INDEX))
        goto cleanup;
    if (status < 200 || status >= 300)
        goto cleanup;

    if (WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &total, &totalLength, WINHTTP_NO_HEADER_INDEX))
    {
        /* total 可能为 0，进度按已下载字节显示 */
    }

    file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        goto cleanup;

    for (;;)
    {
        BYTE buffer[65536];
        DWORD read = 0;
        DWORD written = 0;

        if (!WinHttpReadData(request, buffer, sizeof(buffer), &read))
            goto cleanup;
        if (read == 0)
            break;
        if (!WriteFile(file, buffer, read, &written, NULL) || written != read)
            goto cleanup;

        received += read;
        if (callback)
            callback(received, (long long)total, user);

        if (GetTickCount64() - started > 1800000ULL)
            goto cleanup;
    }

    ok = TRUE;

cleanup:
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
    if (request)
        WinHttpCloseHandle(request);
    if (connect)
        WinHttpCloseHandle(connect);
    if (session)
        WinHttpCloseHandle(session);

    if (!ok)
        FormatW(error, cchError, L"下载失败：%s", url);
    return ok;
}

BOOL DownloadFile(const WCHAR *url, const WCHAR *target, long long minimumSize,
                  DownloadProgressCallback callback, void *user,
                  WCHAR *error, int cchError)
{
    WCHAR temp[MAX_PATH];
    WCHAR dir[MAX_PATH];
    WCHAR fallback[512];

    DirectoryOf(target, dir, MAX_PATH);
    if (dir[0] != L'\0')
        SHCreateDirectoryExW(NULL, dir, NULL);

    FormatW(temp, MAX_PATH, L"%s.downloading", target);
    DeleteFileW(temp);

    TryDownload(url, temp, callback, user, error, cchError);
    if (FileSize(temp) < minimumSize)
    {
        DeleteFileW(temp);
        if (url[0] == L'h' && url[4] == L's')
        {
            CopyW(fallback, 512, L"http");
            lstrcatW(fallback, url + 5);
            TryDownload(fallback, temp, callback, user, error, cchError);
        }
    }

    if (FileSize(temp) < minimumSize)
    {
        DeleteFileW(temp);
        FormatW(error, cchError, L"下载失败或文件不完整：%s", url);
        return FALSE;
    }

    DeleteFileW(target);
    if (!MoveFileW(temp, target))
    {
        DeleteFileW(temp);
        FormatW(error, cchError, L"无法保存安装包：%s", target);
        return FALSE;
    }
    return TRUE;
}
