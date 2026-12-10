#include "netfx48.h"

static BOOL HasArgument(const WCHAR *commandLine, const WCHAR *argument)
{
    const WCHAR *p = commandLine;

    while (*p != L'\0')
    {
        WCHAR token[64];
        int i = 0;

        while (*p == L' ' || *p == L'\t')
            p++;
        if (*p == L'\0')
            break;

        if (*p == L'"')
        {
            p++;
            while (*p != L'\0' && *p != L'"')
                p++;
            if (*p == L'"')
                p++;
            continue;
        }

        while (*p != L'\0' && *p != L' ' && *p != L'\t' && i < 63)
            token[i++] = *p++;
        token[i] = L'\0';

        if (lstrcmpiW(token, argument) == 0)
            return TRUE;
    }
    return FALSE;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR cmdLine, int show)
{
    WCHAR exePath[MAX_PATH];
    WCHAR logPath[MAX_PATH];
    const WCHAR *commandLine = GetCommandLineW();
    BOOL resume;

    (void)previous;
    (void)cmdLine;
    (void)show;

    if (GetModuleFileNameW(NULL, exePath, MAX_PATH) == 0)
        return 1;

    CopyW(g_appDir, MAX_PATH, exePath);
    {
        int i;
        int last = -1;
        for (i = 0; g_appDir[i] != L'\0'; i++)
        {
            if (g_appDir[i] == L'\\')
                last = i;
        }
        if (last > 0)
            g_appDir[last] = L'\0';
    }

    GetTempPathW(MAX_PATH, logPath);
    lstrcatW(logPath, L"NetFx48Installer.log");
    LogInit(logPath);

    if (HasArgument(commandLine, L"/check") || HasArgument(commandLine, L"-check"))
    {
        RunCheck(FALSE, FALSE);
        return 0;
    }

    resume = HasArgument(commandLine, L"/resume");
    return RunUi(instance, resume);
}
