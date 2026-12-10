#include "netfx48.h"
#include <shlobj.h>

static void AsciiToWide(const char *src, WCHAR *dst, int cch)
{
    MultiByteToWideChar(CP_ACP, 0, src, -1, dst, cch);
    dst[cch - 1] = L'\0';
}

static void PackagesDir(WCHAR *out, int cch)
{
    FormatW(out, cch, L"%s\\packages", g_appDir);
}

static long long FileSize(const WCHAR *path)
{
    WIN32_FILE_ATTRIBUTE_DATA data;

    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data))
        return 0;
    if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        return 0;
    return ((long long)data.nFileSizeHigh << 32) | data.nFileSizeLow;
}

static BOOL FileExists(const WCHAR *path)
{
    DWORD attr = GetFileAttributesW(path);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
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

BOOL FindLocalPackage(const char *key, const WCHAR *arch, WCHAR *out, int cch)
{
    PackageInfo package;
    WCHAR dir[MAX_PATH];
    WCHAR pattern[MAX_PATH];
    WCHAR keyW[32];
    WIN32_FIND_DATAW data;
    HANDLE handle;

    CatalogGet(key, arch, &package);
    PackagesDir(dir, MAX_PATH);

    FormatW(out, cch, L"%s\\%s", dir, package.fileName);
    if (FileExists(out))
        return TRUE;

    AsciiToWide(key, keyW, 32);
    FormatW(pattern, MAX_PATH, L"%s\\*%s*%s*", dir, keyW, arch);
    handle = FindFirstFileW(pattern, &data);
    if (handle == INVALID_HANDLE_VALUE)
        return FALSE;

    FormatW(out, cch, L"%s\\%s", dir, data.cFileName);
    FindClose(handle);
    return TRUE;
}

BOOL GetPackageTargetPath(const char *key, const WCHAR *arch, WCHAR *out, int cch)
{
    PackageInfo package;
    WCHAR dir[MAX_PATH];

    CatalogGet(key, arch, &package);
    PackagesDir(dir, MAX_PATH);
    SHCreateDirectoryExW(NULL, dir, NULL);
    FormatW(out, cch, L"%s\\%s", dir, package.fileName);
    return TRUE;
}

BOOL FindLanguagePack(WCHAR *out, int cch)
{
    WCHAR dir[MAX_PATH];
    WCHAR pattern[MAX_PATH];
    WIN32_FIND_DATAW data;
    HANDLE handle;

    PackagesDir(dir, MAX_PATH);
    FormatW(pattern, MAX_PATH, L"%s\\ndp48*chs*.exe", dir);
    handle = FindFirstFileW(pattern, &data);
    if (handle == INVALID_HANDLE_VALUE)
        return FALSE;

    FormatW(out, cch, L"%s\\%s", dir, data.cFileName);
    FindClose(handle);
    return TRUE;
}

static StepResult MapExitCode(DWORD code, const char *key)
{
    if (code == 0)
    {
        /* SP1 装完必须重启才算生效，返回 0 也要停下来提示重启。 */
        return lstrcmpA(key, "SP1") == 0 ? STEP_RESULT_REBOOT : STEP_RESULT_OK;
    }
    if (code == 3010)
        return STEP_RESULT_REBOOT;
    if (code == 0x80240017u)
    {
        /* WU_E_NOT_APPLICABLE：对 KB5137299 表示包与系统版本不匹配，必须报错，
           否则会静默宣称已修补。老补丁把它当“已安装”处理。 */
        return lstrcmpA(key, "KB5137299") == 0 ? STEP_RESULT_FAILED : STEP_RESULT_OK;
    }
    if (code == 2359302 || code == 5100)
        return STEP_RESULT_OK;
    return STEP_RESULT_FAILED;
}

BOOL RunPackage(const PackageInfo *pkg, const WCHAR *path, StepResult *result, WCHAR *error, int cchError)
{
    const WCHAR *quiet = L"/q";
    WCHAR exePath[MAX_PATH];
    WCHAR command[32768];
    WCHAR cwd[MAX_PATH];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    DWORD code = 0;

    *result = STEP_RESULT_FAILED;
    CopyW(error, cchError, L"");

    if (pkg->kind == PKG_MSU)
    {
        WCHAR sysDir[MAX_PATH];
        GetNativeSystemDir(sysDir, MAX_PATH);
        FormatW(exePath, MAX_PATH, L"%s\\wusa.exe", sysDir);
        FormatW(command, 32768, L"\"%s\" \"%s\" /quiet /norestart", exePath, path);
    }
    else
    {
        /* Win7 SP1 是 SPInstall.exe，只认 /quiet；/q 会被当作未知参数并弹出帮助窗口。 */
        if (lstrcmpA(pkg->key, "SP1") == 0)
            quiet = L"/quiet";
        CopyW(exePath, MAX_PATH, path);
        FormatW(command, 32768, L"\"%s\" %s /norestart", path, quiet);
    }

    DirectoryOf(path, cwd, MAX_PATH);

    LogWrite(L"执行：%s", command);

    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessW(exePath, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, cwd, &si, &pi))
    {
        FormatW(error, cchError, L"无法启动安装程序（错误码 %lu）", GetLastError());
        return FALSE;
    }

    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    LogWrite(L"退出码：0x%08lX（%S）", (unsigned long)code, pkg->key);
    *result = MapExitCode(code, pkg->key);
    return TRUE;
}

typedef struct
{
    const DeployReporter *reporter;
    void *ctx;
} ProgressBridge;

static void BridgeProgress(long long received, long long total, void *user)
{
    ProgressBridge *bridge = (ProgressBridge *)user;
    if (bridge->reporter->downloadProgress)
        bridge->reporter->downloadProgress(bridge->ctx, received, total);
}

static void RunLanguagePack(const DeployReporter *reporter, void *ctx)
{
    WCHAR path[MAX_PATH];
    PackageInfo package;
    StepResult result;
    WCHAR error[512];

    if (!FindLanguagePack(path, MAX_PATH))
        return;

    ZeroMemory(&package, sizeof(package));
    lstrcpynA(package.key, "LANGPACK", sizeof(package.key));
    CopyW(package.fileName, 64, kLanguagePackFileName);
    package.kind = PKG_EXE;

    if (reporter->message)
        reporter->message(ctx, L"正在安装中文语言包 ...");

    if (!RunPackage(&package, path, &result, error, 512) || result == STEP_RESULT_FAILED)
    {
        if (reporter->message)
            reporter->message(ctx, L"中文语言包未安装，不影响 .NET 4.8 使用。");
    }
}

static void SetFailure(DeployOutcome *outcome, const WCHAR *message, int completed)
{
    outcome->status = OUTCOME_FAILED;
    CopyW(outcome->message, 256, message);
    outcome->completedSteps = completed;
}

void ExecuteDeploy(const EnvInfo *env, const DeployPlan *plan,
                   const DeployReporter *reporter, void *ctx, DeployOutcome *outcome)
{
    int completed = 0;
    int i;

    ZeroMemory(outcome, sizeof(*outcome));
    outcome->status = OUTCOME_INSTALLED;
    CopyW(outcome->message, 256, L"安装完成。");

    for (i = 0; i < plan->stepCount; i++)
    {
        const InstallStep *step = &plan->steps[i];
        PackageInfo package;
        WCHAR path[MAX_PATH];
        WCHAR text[512];
        StepResult result;
        long long minimum;

        CatalogGet(step->pkgKey, env->os.arch, &package);
        if (reporter->stepStarted)
            reporter->stepStarted(ctx, i);
        LogWrite(L"步骤 %d/%d：%s", i + 1, plan->stepCount, step->title);

        if (!FindLocalPackage(package.key, env->os.arch, path, MAX_PATH))
        {
            ProgressBridge bridge;
            WCHAR error[512];

            if (!GetPackageTargetPath(package.key, env->os.arch, path, MAX_PATH))
            {
                if (reporter->stepCompleted)
                    reporter->stepCompleted(ctx, i, STEP_RESULT_FAILED);
                SetFailure(outcome, L"无法创建 packages 目录，请检查程序所在位置的写入权限。", completed);
                return;
            }

            FormatW(text, 512, L"正在下载 %s ...", step->title);
            if (reporter->message)
                reporter->message(ctx, text);
            if (reporter->downloadStarted)
                reporter->downloadStarted(ctx);

            bridge.reporter = reporter;
            bridge.ctx = ctx;
            if (!DownloadFile(package.url, path, CatalogMinSize(package.key, env->os.arch),
                              BridgeProgress, &bridge, error, 512))
            {
                if (reporter->stepCompleted)
                    reporter->stepCompleted(ctx, i, STEP_RESULT_FAILED);
                SetFailure(outcome, error, completed);
                return;
            }
        }

        minimum = CatalogMinSize(package.key, env->os.arch);
        if (FileSize(path) < minimum)
        {
            if (reporter->stepCompleted)
                reporter->stepCompleted(ctx, i, STEP_RESULT_FAILED);
            FormatW(text, 512, L"安装包不完整：%s，请重新下载或手动放入 packages 目录。", path);
            SetFailure(outcome, text, completed);
            return;
        }

        if (!RunPackage(&package, path, &result, text, 512))
            result = STEP_RESULT_FAILED;

        if (reporter->stepCompleted)
            reporter->stepCompleted(ctx, i, result);

        if (result == STEP_RESULT_FAILED)
        {
            FormatW(text, 512, L"%s 执行失败，请查看日志。", step->title);
            SetFailure(outcome, text, completed);
            return;
        }

        completed++;

        if (result == STEP_RESULT_REBOOT)
        {
            if (lstrcmpA(package.key, "NET48") == 0)
            {
                RunLanguagePack(reporter, ctx);
                outcome->status = OUTCOME_INSTALLED;
                CopyW(outcome->message, 256, L"安装完成，需要重启电脑。");
                outcome->completedSteps = completed;
            }
            else
            {
                outcome->status = OUTCOME_REBOOT;
                CopyW(outcome->message, 256, L"本阶段完成，需要重启电脑后继续。");
                outcome->completedSteps = completed;
            }
            return;
        }

        if (lstrcmpA(package.key, "NET48") == 0)
            RunLanguagePack(reporter, ctx);
    }

    outcome->status = OUTCOME_INSTALLED;
    CopyW(outcome->message, 256, L"安装完成。");
    outcome->completedSteps = completed;
}
