#include "netfx48.h"
#include <stdio.h>

static int g_failures;
static WCHAR g_report[8192];
static BOOL g_quiet;

static void Out(const WCHAR *line)
{
    if (g_quiet)
    {
        if (lstrlenW(g_report) + lstrlenW(line) + 2 < 8192)
        {
            lstrcatW(g_report, line);
            lstrcatW(g_report, L"\r\n");
        }
        return;
    }
    else
    {
        HANDLE stdoutHandle = GetStdHandle(STD_OUTPUT_HANDLE);
        char utf8[2048];
        int bytes;
        DWORD written;

        if (stdoutHandle == NULL || stdoutHandle == INVALID_HANDLE_VALUE)
            return;
        bytes = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, sizeof(utf8), NULL, NULL);
        if (bytes <= 1)
            return;
        utf8[bytes - 1] = '\n';
        WriteFile(stdoutHandle, utf8, (DWORD)bytes, &written, NULL);
    }
}

static void Expect(BOOL condition, const char *name)
{
    WCHAR line[256];

    if (condition)
    {
        FormatW(line, 256, L"ok   %S", name);
    }
    else
    {
        g_failures++;
        FormatW(line, 256, L"FAIL %S", name);
    }
    Out(line);
}

#define KB_BIT(id) (1u << (id))

static EnvInfo MakeEnvMask(int build, BOOL isServer, BOOL installed48, unsigned int installedKbs)
{
    EnvInfo env;

    ZeroMemory(&env, sizeof(env));
    env.os.build = build;
    env.os.isServer = isServer;
    CopyW(env.os.product, 128, L"Test Product");
    CopyW(env.os.arch, 16, L"x64");
    env.net.release = installed48 ? 528040 : 0;
    env.isAdmin = TRUE;
    env.pendingReboot = FALSE;
    env.freeGb = 100;
    env.installedKbs = installedKbs;
    return env;
}

static EnvInfo MakeEnv(int build, BOOL isServer, BOOL installed48,
                       BOOL kb2533552, BOOL kb4490628, BOOL kb4474419, BOOL kb4019990)
{
    unsigned int kbs = 0;

    if (kb2533552) kbs |= KB_BIT(KB_2533552);
    if (kb4490628) kbs |= KB_BIT(KB_4490628);
    if (kb4474419) kbs |= KB_BIT(KB_4474419);
    if (kb4019990) kbs |= KB_BIT(KB_4019990);
    return MakeEnvMask(build, isServer, installed48, kbs);
}

/* 已装 4.8/4.8.1、无 Win7 前置补丁的机器，用于验证 2026-12 更新映射。 */
static EnvInfo MakeInstalled(int build, BOOL isServer, int release, unsigned int kbs)
{
    EnvInfo env = MakeEnvMask(build, isServer, TRUE, kbs);

    env.net.release = release;
    return env;
}

static void ExpectPatchOnly(const DeployPlan *plan, const char *kb, const char *name)
{
    Expect(plan->stage == STAGE_READY && plan->stepCount == 1
               && lstrcmpA(plan->steps[0].id, kb) == 0, name);
}

static void RunPlanTests(void)
{
    EnvInfo env;
    DeployPlan plan;
    PackageInfo pkg;

    env = MakeEnv(7601, FALSE, TRUE, TRUE, TRUE, TRUE, TRUE);
    BuildPlan(&env, &plan);
    Expect(plan.stage == STAGE_INSTALLED && plan.stepCount == 0, "installed 4.8 has no steps");

    env = MakeEnv(7600, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE);
    BuildPlan(&env, &plan);
    Expect(plan.stage == STAGE_NEED_SP1 && plan.stepCount == 2, "win7 rtm lists two steps");
    Expect(lstrcmpA(plan.steps[0].id, "KB2533552") == 0, "win7 rtm starts with KB2533552");
    Expect(lstrcmpA(plan.steps[1].id, "SP1") == 0, "win7 rtm then SP1");

    env = MakeEnv(7600, FALSE, FALSE, TRUE, FALSE, FALSE, FALSE);
    BuildPlan(&env, &plan);
    Expect(plan.stepCount == 1 && lstrcmpA(plan.steps[0].id, "SP1") == 0, "win7 rtm with preupdate only SP1");

    env = MakeEnv(7600, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE);
    BuildPlan(&env, &plan);
    Expect(ContainsNoCaseW(plan.message, L"KB2533552") && ContainsNoCaseW(plan.message, L"SP1"),
           "win7 rtm message names both prerequisites");

    env = MakeEnv(7600, FALSE, FALSE, TRUE, FALSE, FALSE, FALSE);
    BuildPlan(&env, &plan);
    Expect(plan.stepCount == 1 && !ContainsNoCaseW(plan.message, L"KB2533552"),
           "win7 rtm message omits installed prerequisite");

    env = MakeEnv(7601, FALSE, FALSE, TRUE, FALSE, FALSE, FALSE);
    BuildPlan(&env, &plan);
    Expect(plan.stage == STAGE_NEED_PATCHES && plan.stepCount == 4, "win7 sp1 missing patches lists four steps");
    Expect(lstrcmpA(plan.steps[0].id, "KB4490628") == 0, "patch order starts with KB4490628");
    Expect(lstrcmpA(plan.steps[1].id, "KB4474419") == 0, "patch order then KB4474419");
    Expect(lstrcmpA(plan.steps[2].id, "KB4019990") == 0, "patch order then KB4019990");
    Expect(lstrcmpA(plan.steps[3].id, "NET48") == 0, "patch order ends with NET48");

    env = MakeEnv(7601, FALSE, FALSE, TRUE, TRUE, TRUE, TRUE);
    BuildPlan(&env, &plan);
    Expect(plan.stage == STAGE_READY && plan.stepCount == 1 && lstrcmpA(plan.steps[0].id, "NET48") == 0,
           "win7 sp1 with patches goes straight to NET48");

    env = MakeEnv(9200, FALSE, FALSE, TRUE, TRUE, TRUE, TRUE);
    BuildPlan(&env, &plan);
    Expect(plan.stage == STAGE_UNSUPPORTED, "windows 8 client unsupported");
    env = MakeEnv(9200, TRUE, FALSE, TRUE, TRUE, TRUE, TRUE);
    BuildPlan(&env, &plan);
    Expect(plan.stage == STAGE_READY && plan.stepCount == 1, "server 2012 ready");

    env = MakeEnv(9600, FALSE, FALSE, TRUE, TRUE, TRUE, TRUE);
    BuildPlan(&env, &plan);
    Expect(plan.stage == STAGE_READY && plan.stepCount == 1, "windows 8.1 ready");
    env = MakeEnv(14393, FALSE, FALSE, TRUE, TRUE, TRUE, TRUE);
    BuildPlan(&env, &plan);
    Expect(plan.stage == STAGE_READY && plan.stepCount == 2
               && lstrcmpA(plan.steps[0].id, "NET48") == 0
               && lstrcmpA(plan.steps[1].id, "KB5137295") == 0,
           "windows 10 1607 ready then KB5137295");
    env = MakeEnv(26100, FALSE, FALSE, TRUE, TRUE, TRUE, TRUE);
    BuildPlan(&env, &plan);
    Expect(plan.stage == STAGE_READY && plan.stepCount == 2
               && lstrcmpA(plan.steps[1].id, "KB5137282") == 0,
           "windows 11 24H2 ready then KB5137282");

    env = MakeEnv(10240, FALSE, FALSE, TRUE, TRUE, TRUE, TRUE);
    BuildPlan(&env, &plan);
    Expect(plan.stage == STAGE_UNSUPPORTED, "windows 10 1507 unsupported");

    CatalogGet("SP1", L"x86", &pkg);
    Expect(pkg.size == 563934504LL && ContainsNoCaseW(pkg.fileName, L"-x86.exe"), "sp1 x86 size and name");
    CatalogGet("SP1", L"x64", &pkg);
    Expect(pkg.size == 947070088LL && ContainsNoCaseW(pkg.fileName, L"-x64.exe"), "sp1 x64 size and name");

    CatalogGet("NET48", L"x86", &pkg);
    {
        WCHAR name86[64];
        CopyW(name86, 64, pkg.fileName);
        CatalogGet("NET48", L"x64", &pkg);
        Expect(lstrcmpW(name86, pkg.fileName) == 0 && pkg.size == 121346568LL, "net48 shared between architectures");
    }

    CatalogGet("KB4490628", L"x64", &pkg);
    Expect(ContainsNoCaseW(pkg.url, L"https://") && pkg.kind == PKG_MSU, "patch catalog has https url and msu kind");

    env = MakeInstalled(26300, FALSE, 528040, 0);
    BuildPlan(&env, &plan);
    ExpectPatchOnly(&plan, "KB5137299", "windows 11 26H2 needs KB5137299");

    env = MakeInstalled(26300, FALSE, 528040, KB_BIT(KB_5137299));
    BuildPlan(&env, &plan);
    Expect(plan.stage == STAGE_INSTALLED && plan.stepCount == 0,
           "windows 11 26H2 with KB5137299 is done");

    env = MakeInstalled(26200, FALSE, 528040, 0);
    BuildPlan(&env, &plan);
    ExpectPatchOnly(&plan, "KB5137282", "windows 11 25H2 needs KB5137282");

    env = MakeInstalled(26100, TRUE, 533320, 0);
    BuildPlan(&env, &plan);
    ExpectPatchOnly(&plan, "KB5137282", "server 2025 4.8.1 needs KB5137282");

    env = MakeInstalled(20348, TRUE, 528040, 0);
    BuildPlan(&env, &plan);
    ExpectPatchOnly(&plan, "KB5137287", "server 2022 4.8 needs KB5137287");

    env = MakeInstalled(20348, TRUE, 533320, 0);
    BuildPlan(&env, &plan);
    ExpectPatchOnly(&plan, "KB5137284", "server 2022 4.8.1 needs KB5137284");

    env = MakeInstalled(19045, FALSE, 528040, 0);
    BuildPlan(&env, &plan);
    ExpectPatchOnly(&plan, "KB5137288", "windows 10 22H2 4.8 needs KB5137288");

    CopyW(env.os.arch, 16, L"ARM64");
    BuildPlan(&env, &plan);
    ExpectPatchOnly(&plan, "KB5137288", "windows 10 22H2 arm64 4.8 needs KB5137288");

    env = MakeInstalled(19044, FALSE, 528040, 0);
    BuildPlan(&env, &plan);
    ExpectPatchOnly(&plan, "KB5137288", "windows 10 21H2 ltsc 4.8 needs KB5137288");

    env = MakeInstalled(19044, FALSE, 533320, 0);
    BuildPlan(&env, &plan);
    ExpectPatchOnly(&plan, "KB5137285", "windows 10 21H2 ltsc 4.8.1 needs KB5137285");

    env = MakeInstalled(19045, FALSE, 533320, 0);
    BuildPlan(&env, &plan);
    ExpectPatchOnly(&plan, "KB5137285", "windows 10 22H2 4.8.1 needs KB5137285");

    CopyW(env.os.arch, 16, L"ARM64");
    BuildPlan(&env, &plan);
    Expect(plan.stage == STAGE_INSTALLED && plan.stepCount == 0,
           "windows 10 22H2 arm64 4.8.1 has no 2026-12 package");

    env = MakeInstalled(17763, TRUE, 528040, 0);
    BuildPlan(&env, &plan);
    ExpectPatchOnly(&plan, "KB5137289", "server 2019 needs KB5137289");

    env = MakeInstalled(14393, TRUE, 528040, 0);
    BuildPlan(&env, &plan);
    ExpectPatchOnly(&plan, "KB5137295", "server 2016 needs KB5137295");

    env = MakeInstalled(9600, FALSE, 528040, 0);
    BuildPlan(&env, &plan);
    Expect(plan.stage == STAGE_INSTALLED, "windows 8.1 has no 2026-12 package");

    env = MakeInstalled(7601, FALSE, 528040, 0);
    BuildPlan(&env, &plan);
    Expect(plan.stage == STAGE_INSTALLED, "windows 7 sp1 has no 2026-12 package");

    CatalogGet("KB5137299", L"x64", &pkg);
    Expect(pkg.size == 106604901LL && pkg.kind == PKG_MSU && ContainsNoCaseW(pkg.fileName, L"x64")
               && ContainsNoCaseW(pkg.url, L"https://"), "kb5137299 x64 package");
    CatalogGet("KB5137299", L"ARM64", &pkg);
    Expect(pkg.size == 129933323LL && ContainsNoCaseW(pkg.fileName, L"arm64"),
           "kb5137299 arm64 package");
    CatalogGet("KB5137282", L"ARM64", &pkg);
    Expect(pkg.size == 116280352LL, "kb5137282 arm64 package");
    CatalogGet("KB5137285", L"x86", &pkg);
    Expect(pkg.size == 65126794LL, "kb5137285 x86 package");
    CatalogGet("KB5137288", L"ARM64", &pkg);
    Expect(pkg.size == 52491267LL, "kb5137288 arm64 package");
    CatalogGet("KB5137295", L"x86", &pkg);
    Expect(pkg.size == 36654206LL && CatalogMinSize("KB5137295", L"x86") < pkg.size,
           "kb5137295 x86 package passes minimum size check");
}

static const WCHAR *StageName(DeployStage stage)
{
    switch (stage)
    {
    case STAGE_INSTALLED: return L"Installed";
    case STAGE_READY: return L"Ready";
    case STAGE_NEED_SP1: return L"NeedSp1";
    case STAGE_NEED_PATCHES: return L"NeedPatches";
    default: return L"Unsupported";
    }
}

int RunCheck(BOOL toStdout, BOOL runTests)
{
    EnvInfo env;
    DeployPlan plan;
    WCHAR line[512];
    WCHAR text[256];
    int i;

    g_quiet = toStdout ? FALSE : TRUE;
    g_report[0] = L'\0';
    g_failures = 0;

    if (runTests)
        RunPlanTests();

    ProbeEnvironment(&env);
    BuildPlan(&env, &plan);

    OsDisplayNameWithProduct(&env.os, text, 256);
    FormatW(line, 512, L"os=%s", text);
    Out(line);
    FormatW(line, 512, L"build=%d", env.os.build);
    Out(line);
    FormatW(line, 512, L"server=%d", env.os.isServer ? 1 : 0);
    Out(line);
    FormatW(line, 512, L"arch=%s", env.os.arch);
    Out(line);
    FormatW(line, 512, L"admin=%d", env.isAdmin ? 1 : 0);
    Out(line);
    FormatW(line, 512, L"pending=%d", env.pendingReboot ? 1 : 0);
    Out(line);
    {
        WCHAR disk[64];
        _snwprintf(disk, 63, L"free_gb=%I64d", env.freeGb);
        disk[63] = L'\0';
        Out(disk);
    }
    FormatW(line, 512, L"net_release=%d", env.net.release);
    Out(line);
    NetDisplayName(&env.net, text, 256);
    FormatW(line, 512, L"net=%s", text);
    Out(line);
    FormatW(line, 512, L"kb2533552=%d", EnvHasKb(&env, KB_2533552) ? 1 : 0);
    Out(line);
    FormatW(line, 512, L"kb4490628=%d", EnvHasKb(&env, KB_4490628) ? 1 : 0);
    Out(line);
    FormatW(line, 512, L"kb4474419=%d", EnvHasKb(&env, KB_4474419) ? 1 : 0);
    Out(line);
    FormatW(line, 512, L"kb4019990=%d", EnvHasKb(&env, KB_4019990) ? 1 : 0);
    Out(line);
    FormatW(line, 512, L"kb5137282=%d", EnvHasKb(&env, KB_5137282) ? 1 : 0);
    Out(line);
    FormatW(line, 512, L"kb5137284=%d", EnvHasKb(&env, KB_5137284) ? 1 : 0);
    Out(line);
    FormatW(line, 512, L"kb5137285=%d", EnvHasKb(&env, KB_5137285) ? 1 : 0);
    Out(line);
    FormatW(line, 512, L"kb5137287=%d", EnvHasKb(&env, KB_5137287) ? 1 : 0);
    Out(line);
    FormatW(line, 512, L"kb5137288=%d", EnvHasKb(&env, KB_5137288) ? 1 : 0);
    Out(line);
    FormatW(line, 512, L"kb5137289=%d", EnvHasKb(&env, KB_5137289) ? 1 : 0);
    Out(line);
    FormatW(line, 512, L"kb5137295=%d", EnvHasKb(&env, KB_5137295) ? 1 : 0);
    Out(line);
    FormatW(line, 512, L"kb5137299=%d", EnvHasKb(&env, KB_5137299) ? 1 : 0);
    Out(line);
    FormatW(line, 512, L"stage=%s", StageName(plan.stage));
    Out(line);

    text[0] = L'\0';
    for (i = 0; i < plan.stepCount; i++)
    {
        WCHAR id[32];
        MultiByteToWideChar(CP_ACP, 0, plan.steps[i].id, -1, id, 32);
        if (i > 0)
            lstrcatW(text, L",");
        lstrcatW(text, id);
    }
    FormatW(line, 512, L"steps=%s", text);
    Out(line);
    FormatW(line, 512, L"message=%s", plan.message);
    Out(line);

    if (runTests)
    {
        FormatW(line, 512, L"tests_failed=%d", g_failures);
        Out(line);
    }

    if (!toStdout)
        MessageBoxW(NULL, g_report, APP_TITLE, MB_ICONINFORMATION | MB_OK);

    return g_failures;
}
