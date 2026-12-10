#include "netfx48.h"
#include <stdlib.h>

static const WCHAR *kCurrentVersion = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
static const WCHAR *kNetKey = L"SOFTWARE\\Microsoft\\NET Framework Setup\\NDP\\v4\\Full";
static const WCHAR *kCbsPackages = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Component Based Servicing\\Packages";
static const WCHAR *kCbsReboot = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Component Based Servicing\\RebootPending";
static const WCHAR *kWuReboot = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\WindowsUpdate\\Auto Update\\RebootRequired";

static BOOL FileExists(const WCHAR *path)
{
    DWORD attr = GetFileAttributesW(path);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

static HKEY OpenHKLM(const WCHAR *sub)
{
    HKEY key = NULL;

    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, sub, 0, KEY_READ | KEY_WOW64_64KEY, &key) == ERROR_SUCCESS)
        return key;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, sub, 0, KEY_READ, &key) == ERROR_SUCCESS)
        return key;
    return NULL;
}

static int ReadIntValue(const WCHAR *keyPath, const WCHAR *name)
{
    HKEY key = OpenHKLM(keyPath);
    DWORD type = 0;
    DWORD size = 0;
    int result = 0;

    if (key == NULL)
        return 0;

    if (RegQueryValueExW(key, name, NULL, &type, NULL, &size) == ERROR_SUCCESS)
    {
        if (type == REG_DWORD && size == sizeof(DWORD))
        {
            DWORD value = 0;
            if (RegQueryValueExW(key, name, NULL, &type, (LPBYTE)&value, &size) == ERROR_SUCCESS)
                result = (int)value;
        }
        else if (type == REG_SZ || type == REG_EXPAND_SZ)
        {
            WCHAR text[64];
            DWORD cb = (DWORD)sizeof(text);
            ZeroMemory(text, sizeof(text));
            if (RegQueryValueExW(key, name, NULL, &type, (LPBYTE)text, &cb) == ERROR_SUCCESS)
                result = _wtoi(text);
        }
    }

    RegCloseKey(key);
    return result;
}

static void ReadStringValue(const WCHAR *keyPath, const WCHAR *name, WCHAR *out, int cch)
{
    HKEY key = OpenHKLM(keyPath);
    DWORD type = 0;
    DWORD cb;

    CopyW(out, cch, L"");
    if (key == NULL)
        return;

    cb = (DWORD)(cch * sizeof(WCHAR));
    if (RegQueryValueExW(key, name, NULL, &type, (LPBYTE)out, &cb) != ERROR_SUCCESS)
        CopyW(out, cch, L"");
    else
        out[cch - 1] = L'\0';

    RegCloseKey(key);
}

static BOOL KeyExists(const WCHAR *path)
{
    HKEY key = OpenHKLM(path);

    if (key == NULL)
        return FALSE;
    RegCloseKey(key);
    return TRUE;
}

static void DetectArch(WCHAR *out, int cch)
{
    WCHAR value[32];
    DWORD size;

    value[0] = L'\0';
    size = GetEnvironmentVariableW(L"PROCESSOR_ARCHITEW6432", value, 32);
    if (size == 0)
        GetEnvironmentVariableW(L"PROCESSOR_ARCHITECTURE", value, 32);

    if (_wcsicmp(value, L"AMD64") == 0)
        CopyW(out, cch, L"x64");
    else if (_wcsicmp(value, L"ARM64") == 0)
        CopyW(out, cch, L"ARM64");
    else
        CopyW(out, cch, L"x86");
}

BOOL IsElevated(void)
{
    HANDLE token = NULL;
    TOKEN_ELEVATION elevation;
    DWORD size = 0;
    BOOL elevated = FALSE;

    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return FALSE;

    if (GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size))
        elevated = elevation.TokenIsElevated ? TRUE : FALSE;

    CloseHandle(token);
    return elevated;
}

static long long FreeDiskGb(void)
{
    WCHAR windows[MAX_PATH];
    WCHAR root[4];
    ULARGE_INTEGER freeBytes;

    if (GetWindowsDirectoryW(windows, MAX_PATH) == 0)
        return 0;

    root[0] = windows[0];
    root[1] = L':';
    root[2] = L'\\';
    root[3] = L'\0';

    ZeroMemory(&freeBytes, sizeof(freeBytes));
    if (!GetDiskFreeSpaceExW(root, &freeBytes, NULL, NULL))
        return 0;
    return (long long)(freeBytes.QuadPart / 1073741824ULL);
}

static BOOL CbsHasKb(const WCHAR *kb)
{
    HKEY key = OpenHKLM(kCbsPackages);
    WCHAR name[512];
    DWORD index = 0;
    BOOL found = FALSE;

    if (key == NULL)
        return FALSE;

    for (;;)
    {
        DWORD size = (DWORD)(sizeof(name) / sizeof(WCHAR));
        LSTATUS status = RegEnumKeyExW(key, index, name, &size, NULL, NULL, NULL, NULL);
        if (status != ERROR_SUCCESS)
            break;
        if (ContainsNoCaseW(name, kb))
        {
            found = TRUE;
            break;
        }
        index++;
    }

    RegCloseKey(key);
    return found;
}

static BOOL ServicingHasKb(const WCHAR *kb)
{
    WCHAR windows[MAX_PATH];
    WCHAR pattern[MAX_PATH];
    WIN32_FIND_DATAW data;
    HANDLE handle;
    BOOL found = FALSE;

    if (GetWindowsDirectoryW(windows, MAX_PATH) == 0)
        return FALSE;
    FormatW(pattern, MAX_PATH, L"%s\\servicing\\Packages\\*", windows);

    handle = FindFirstFileW(pattern, &data);
    if (handle == INVALID_HANDLE_VALUE)
        return FALSE;

    do
    {
        if (ContainsNoCaseW(data.cFileName, kb))
        {
            found = TRUE;
            break;
        }
    } while (FindNextFileW(handle, &data));

    FindClose(handle);
    return found;
}

static BOOL HasD3DCompiler(void)
{
    WCHAR windows[MAX_PATH];
    WCHAR path[MAX_PATH];

    if (GetWindowsDirectoryW(windows, MAX_PATH) == 0)
        return FALSE;

    FormatW(path, MAX_PATH, L"%s\\System32\\d3dcompiler_47.dll", windows);
    if (FileExists(path))
        return TRUE;

    FormatW(path, MAX_PATH, L"%s\\Sysnative\\d3dcompiler_47.dll", windows);
    return FileExists(path);
}

BOOL ProbeEnvironment(EnvInfo *env)
{
    static const struct
    {
        const WCHAR *name;
        KbId id;
    } kKbProbes[] =
    {
        { L"KB2533552", KB_2533552 },
        { L"KB4490628", KB_4490628 },
        { L"KB4474419", KB_4474419 },
        { L"KB4019990", KB_4019990 },
        { L"KB5137282", KB_5137282 },
        { L"KB5137284", KB_5137284 },
        { L"KB5137285", KB_5137285 },
        { L"KB5137287", KB_5137287 },
        { L"KB5137288", KB_5137288 },
        { L"KB5137289", KB_5137289 },
        { L"KB5137295", KB_5137295 },
        { L"KB5137299", KB_5137299 }
    };
    WCHAR installType[32];
    int i;

    ZeroMemory(env, sizeof(*env));

    env->os.build = ReadIntValue(kCurrentVersion, L"CurrentBuildNumber");
    if (env->os.build <= 0)
        env->os.build = ReadIntValue(kCurrentVersion, L"CurrentBuild");

    ReadStringValue(kCurrentVersion, L"ProductName", env->os.product, 128);
    ReadStringValue(kCurrentVersion, L"InstallationType", installType, 32);
    env->os.isServer = (_wcsicmp(installType, L"Server") == 0)
        || ContainsNoCaseW(env->os.product, L"Server");

    DetectArch(env->os.arch, 16);
    env->net.release = ReadIntValue(kNetKey, L"Release");
    env->isAdmin = IsElevated();
    env->pendingReboot = KeyExists(kCbsReboot) || KeyExists(kWuReboot);
    env->freeGb = FreeDiskGb();

    for (i = 0; i < (int)(sizeof(kKbProbes) / sizeof(kKbProbes[0])); i++)
    {
        if (CbsHasKb(kKbProbes[i].name) || ServicingHasKb(kKbProbes[i].name))
            env->installedKbs |= 1u << kKbProbes[i].id;
    }
    if (HasD3DCompiler())
        env->installedKbs |= 1u << KB_4019990;

    return TRUE;
}

void GetNativeSystemDir(WCHAR *out, int cch)
{
    WCHAR windows[MAX_PATH];
    WCHAR path[MAX_PATH];

    if (GetWindowsDirectoryW(windows, MAX_PATH) == 0)
    {
        CopyW(out, cch, L"");
        return;
    }

    FormatW(out, cch, L"%s\\System32", windows);
    FormatW(path, MAX_PATH, L"%s\\Sysnative", windows);
    if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
        CopyW(out, cch, path);
}
