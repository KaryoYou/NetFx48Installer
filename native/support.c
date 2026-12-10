#include "netfx48.h"
#include <stdarg.h>
#include <stdio.h>
#include <wchar.h>

WCHAR g_appDir[MAX_PATH];
const WCHAR *kLanguagePackFileName = L"ndp48-x86-x64-allos-chs.exe";

static WCHAR g_logPath[MAX_PATH];

void LogInit(const WCHAR *path)
{
    CopyW(g_logPath, MAX_PATH, path);
}

const WCHAR *LogPath(void)
{
    return g_logPath;
}

void LogWrite(const WCHAR *format, ...)
{
    WCHAR body[1024];
    WCHAR line[1200];
    char utf8[4096];
    SYSTEMTIME st;
    va_list args;
    int bytes;
    HANDLE file;
    DWORD written;

    if (g_logPath[0] == L'\0')
        return;

    va_start(args, format);
    _vsnwprintf(body, 1023, format, args);
    va_end(args);
    body[1023] = L'\0';

    GetLocalTime(&st);
    FormatW(line, 1200, L"[%04d-%02d-%02d %02d:%02d:%02d] %s\r\n",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, body);

    bytes = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, sizeof(utf8), NULL, NULL);
    if (bytes <= 1)
        return;

    file = CreateFileW(g_logPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                       NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return;

    WriteFile(file, utf8, (DWORD)(bytes - 1), &written, NULL);
    CloseHandle(file);
}

void LogReset(void)
{
    if (g_logPath[0] != L'\0')
        DeleteFileW(g_logPath);
}

static HKEY OpenCurrentUser(const WCHAR *sub, REGSAM access)
{
    HKEY key = NULL;

    if (RegOpenKeyExW(HKEY_CURRENT_USER, sub, 0, access, &key) != ERROR_SUCCESS)
        return NULL;
    return key;
}

void ResumeSchedule(const WCHAR *exePath)
{
    HKEY key = NULL;
    WCHAR value[MAX_PATH + 32];

    if (RegCreateKeyExW(HKEY_CURRENT_USER,
                        L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce",
                        0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL) != ERROR_SUCCESS)
        return;

    FormatW(value, MAX_PATH + 32, L"\"%s\" /resume", exePath);
    RegSetValueExW(key, L"NetFx48InstallerResume", 0, REG_SZ,
                   (const BYTE *)value, (DWORD)((lstrlenW(value) + 1) * sizeof(WCHAR)));
    RegCloseKey(key);
}

void ResumeClear(void)
{
    HKEY key = OpenCurrentUser(L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce", KEY_SET_VALUE);

    if (key != NULL)
    {
        RegDeleteValueW(key, L"NetFx48InstallerResume");
        RegCloseKey(key);
    }

    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\NetFx48Installer");
}

int ResumeAttempts(void)
{
    HKEY key = OpenCurrentUser(L"Software\\NetFx48Installer", KEY_QUERY_VALUE);
    DWORD value = 0;
    DWORD size = sizeof(value);
    DWORD type = 0;

    if (key == NULL)
        return 0;

    if (RegQueryValueExW(key, L"Attempts", NULL, &type, (LPBYTE)&value, &size) != ERROR_SUCCESS)
        value = 0;

    RegCloseKey(key);
    return (int)value;
}

void ResumeIncrement(void)
{
    HKEY key = NULL;
    DWORD value = (DWORD)(ResumeAttempts() + 1);

    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\NetFx48Installer",
                        0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL) != ERROR_SUCCESS)
        return;

    RegSetValueExW(key, L"Attempts", 0, REG_DWORD, (const BYTE *)&value, sizeof(value));
    RegCloseKey(key);
}
