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

static const WCHAR *kRunOnceKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce";
static const WCHAR *kResumeValue = L"NetFx48InstallerResume";
static const WCHAR *kStateKey = L"Software\\NetFx48Installer";

/* 运行端是 32 位程序，64 位系统上要显式写 64 位视图，否则登录时系统读不到。 */
static REGSAM ViewFlags(HKEY root, REGSAM access)
{
    return root == HKEY_LOCAL_MACHINE ? (access | KEY_WOW64_64KEY) : access;
}

static HKEY CreateKeyBothViews(HKEY root, const WCHAR *sub, REGSAM access)
{
    HKEY key = NULL;
    REGSAM sam = ViewFlags(root, access);

    if (RegCreateKeyExW(root, sub, 0, NULL, 0, sam, NULL, &key, NULL) == ERROR_SUCCESS)
        return key;
    if (sam != access && RegCreateKeyExW(root, sub, 0, NULL, 0, access, NULL, &key, NULL) == ERROR_SUCCESS)
        return key;
    return NULL;
}

static BOOL WriteRunOnce(HKEY root, const WCHAR *exePath)
{
    HKEY key = CreateKeyBothViews(root, kRunOnceKey, KEY_SET_VALUE);
    WCHAR value[MAX_PATH + 32];
    LONG status;

    if (key == NULL)
        return FALSE;

    FormatW(value, MAX_PATH + 32, L"\"%s\" /resume", exePath);
    status = RegSetValueExW(key, kResumeValue, 0, REG_SZ,
                            (const BYTE *)value,
                            (DWORD)((lstrlenW(value) + 1) * sizeof(WCHAR)));
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

void ResumeSchedule(const WCHAR *exePath)
{
    /* 先写机器级 RunOnce：以其他管理员身份提权时，用户级 RunOnce 不会触发。 */
    if (WriteRunOnce(HKEY_LOCAL_MACHINE, exePath))
        return;
    WriteRunOnce(HKEY_CURRENT_USER, exePath);
}

BOOL ResumePending(void)
{
    HKEY key = NULL;
    DWORD size = 0;

    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kRunOnceKey, 0,
                      KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key) == ERROR_SUCCESS
        || RegOpenKeyExW(HKEY_LOCAL_MACHINE, kRunOnceKey, 0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS)
    {
        LONG status = RegQueryValueExW(key, kResumeValue, NULL, NULL, NULL, &size);
        RegCloseKey(key);
        if (status == ERROR_SUCCESS)
            return TRUE;
    }

    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunOnceKey, 0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS)
    {
        LONG status;

        size = 0;
        status = RegQueryValueExW(key, kResumeValue, NULL, NULL, NULL, &size);
        RegCloseKey(key);
        if (status == ERROR_SUCCESS)
            return TRUE;
    }
    return FALSE;
}

static void DeleteRunOnce(HKEY root)
{
    HKEY key = NULL;
    REGSAM sam = ViewFlags(root, KEY_SET_VALUE);

    if (RegOpenKeyExW(root, kRunOnceKey, 0, sam, &key) == ERROR_SUCCESS
        || (sam != KEY_SET_VALUE
            && RegOpenKeyExW(root, kRunOnceKey, 0, KEY_SET_VALUE, &key) == ERROR_SUCCESS))
    {
        RegDeleteValueW(key, kResumeValue);
        RegCloseKey(key);
    }
}

void ResumeClear(void)
{
    DeleteRunOnce(HKEY_LOCAL_MACHINE);
    DeleteRunOnce(HKEY_CURRENT_USER);
    if (RegDeleteKeyExW(HKEY_LOCAL_MACHINE, kStateKey, KEY_WOW64_64KEY, 0) != ERROR_SUCCESS)
        RegDeleteKeyW(HKEY_LOCAL_MACHINE, kStateKey);
    RegDeleteKeyW(HKEY_CURRENT_USER, kStateKey);
}

int ResumeAttempts(void)
{
    HKEY key = NULL;
    DWORD value = 0;
    DWORD size = sizeof(value);
    DWORD type = 0;

    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kStateKey, 0,
                      KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key) == ERROR_SUCCESS
        || RegOpenKeyExW(HKEY_LOCAL_MACHINE, kStateKey, 0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS)
    {
        if (RegQueryValueExW(key, L"Attempts", NULL, &type, (LPBYTE)&value, &size) == ERROR_SUCCESS)
        {
            RegCloseKey(key);
            return (int)value;
        }
        RegCloseKey(key);
    }

    if (RegOpenKeyExW(HKEY_CURRENT_USER, kStateKey, 0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS)
    {
        value = 0;
        size = sizeof(value);
        type = 0;
        if (RegQueryValueExW(key, L"Attempts", NULL, &type, (LPBYTE)&value, &size) != ERROR_SUCCESS)
            value = 0;
        RegCloseKey(key);
    }
    return (int)value;
}

static BOOL WriteAttempts(HKEY root, DWORD value)
{
    HKEY key = CreateKeyBothViews(root, kStateKey, KEY_SET_VALUE);
    LONG status;

    if (key == NULL)
        return FALSE;
    status = RegSetValueExW(key, L"Attempts", 0, REG_DWORD, (const BYTE *)&value, sizeof(value));
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

void ResumeIncrement(void)
{
    DWORD value = (DWORD)(ResumeAttempts() + 1);

    if (!WriteAttempts(HKEY_LOCAL_MACHINE, value))
        WriteAttempts(HKEY_CURRENT_USER, value);
}
