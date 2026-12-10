#include "netfx48.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

static const WCHAR *kBaseUrl = L"https://catalog.s.download.windowsupdate.com/";

void CopyW(WCHAR *dst, int cch, const WCHAR *src)
{
    if (cch <= 0)
        return;
    if (src == NULL)
        src = L"";
    lstrcpynW(dst, src, cch);
    dst[cch - 1] = L'\0';
}

void FormatW(WCHAR *buffer, int cch, const WCHAR *format, ...)
{
    va_list args;

    if (cch <= 0)
        return;
    va_start(args, format);
    _vsnwprintf(buffer, (size_t)(cch - 1), format, args);
    va_end(args);
    buffer[cch - 1] = L'\0';
}

BOOL ContainsNoCaseW(const WCHAR *text, const WCHAR *token)
{
    size_t tokenLen;
    const WCHAR *p;

    if (text == NULL || token == NULL)
        return FALSE;
    tokenLen = lstrlenW(token);
    if (tokenLen == 0)
        return TRUE;

    for (p = text; *p != L'\0'; p++)
    {
        if (_wcsnicmp(p, token, tokenLen) == 0)
            return TRUE;
    }
    return FALSE;
}

void OsDisplayName(const OsInfo *os, WCHAR *out, int cch)
{
    BOOL server = os->isServer;

    switch (os->build)
    {
    case 7600: CopyW(out, cch, server ? L"Windows Server 2008 R2 RTM" : L"Windows 7 RTM"); return;
    case 7601: CopyW(out, cch, server ? L"Windows Server 2008 R2 SP1" : L"Windows 7 SP1"); return;
    case 9200: CopyW(out, cch, server ? L"Windows Server 2012" : L"Windows 8"); return;
    case 9600: CopyW(out, cch, server ? L"Windows Server 2012 R2" : L"Windows 8.1"); return;
    case 10240: CopyW(out, cch, L"Windows 10 1507"); return;
    case 10586: CopyW(out, cch, L"Windows 10 1511"); return;
    case 14393: CopyW(out, cch, server ? L"Windows Server 2016" : L"Windows 10 1607"); return;
    case 17763: CopyW(out, cch, server ? L"Windows Server 2019" : L"Windows 10 1809"); return;
    case 19044: CopyW(out, cch, L"Windows 10 21H2"); return;
    case 19045: CopyW(out, cch, L"Windows 10 22H2"); return;
    case 20348: CopyW(out, cch, L"Windows Server 2022"); return;
    case 22000: CopyW(out, cch, L"Windows 11 21H2"); return;
    case 22631: CopyW(out, cch, L"Windows 11 23H2"); return;
    case 26300: CopyW(out, cch, L"Windows 11 26H2"); return;
    case 26100: CopyW(out, cch, server ? L"Windows Server 2025" : L"Windows 11 24H2"); return;
    default:
        if (os->build >= 22000)
            FormatW(out, cch, server ? L"Windows Server (build %d)" : L"Windows 11 (build %d)", os->build);
        else
            FormatW(out, cch, L"build %d", os->build);
        return;
    }
}

void OsDisplayNameWithProduct(const OsInfo *os, WCHAR *out, int cch)
{
    WCHAR name[96];

    OsDisplayName(os, name, 96);
    if (os->product[0] == L'\0')
        CopyW(out, cch, name);
    else
        FormatW(out, cch, L"%s [%s]", name, os->product);
}

BOOL NetIsInstalled48(const NetInfo *net)
{
    return net->release >= 528040;
}

BOOL EnvHasKb(const EnvInfo *env, KbId id)
{
    if (id < 0 || id >= KB_ID_COUNT)
        return FALSE;
    return (env->installedKbs & (1u << id)) != 0;
}

void NetDisplayName(const NetInfo *net, WCHAR *out, int cch)
{
    int release = net->release;
    const WCHAR *name = L"4.x";

    if (release <= 0)
    {
        CopyW(out, cch, L"未安装 4.x");
        return;
    }

    if (release >= 533320)
        name = L"4.8.1";
    else if (release >= 528040)
        name = L"4.8";
    else if (release >= 461808)
        name = L"4.7.2";
    else if (release >= 461308)
        name = L"4.7.1";
    else if (release >= 460798)
        name = L"4.7";
    else if (release >= 394802)
        name = L"4.6.2";
    else if (release >= 394254)
        name = L"4.6.1";
    else if (release >= 393295)
        name = L"4.6";
    else if (release >= 379893)
        name = L"4.5.2";
    else if (release >= 378675)
        name = L"4.5.1";
    else if (release >= 378389)
        name = L"4.5";

    FormatW(out, cch, L"%s（Release %d）", name, release);
}

static void AddStep(DeployPlan *plan, const char *id, const WCHAR *title, const char *pkgKey)
{
    InstallStep *step;

    if (plan->stepCount >= MAX_STEPS)
        return;
    step = &plan->steps[plan->stepCount++];
    lstrcpynA(step->id, id, sizeof(step->id));
    CopyW(step->title, 96, title);
    lstrcpynA(step->pkgKey, pkgKey, sizeof(step->pkgKey));
}

static void AddNetStep(DeployPlan *plan)
{
    AddStep(plan, "NET48", L"安装 .NET Framework 4.8", "NET48");
}

static void AddPatchStep(DeployPlan *plan, const char *key)
{
    WCHAR title[96];
    WCHAR keyW[24];

    MultiByteToWideChar(CP_ACP, 0, key, -1, keyW, 24);
    keyW[23] = L'\0';
    FormatW(title, 96, L"安装 2026-12 .NET 安全更新 %s", keyW);
    AddStep(plan, key, title, key);
}

static const char *PatchKeyFor(const EnvInfo *env)
{
    BOOL has481 = env->net.release >= 533320;
    BOOL arm = _wcsicmp(env->os.arch, L"ARM64") == 0;

    switch (env->os.build)
    {
    case 26300: return "KB5137299";
    case 26200:
    case 26100: return "KB5137282";
    case 20348: return has481 ? "KB5137284" : "KB5137287";
    /* 19044 是 LTSC 2021，支持期到 2027-01，和 22H2 用同一组补丁。 */
    case 19044:
    case 19045:
        if (has481)
            return arm ? NULL : "KB5137285";
        return "KB5137288";
    case 17763: return "KB5137289";
    case 14393: return "KB5137295";
    default: return NULL;
    }
}

static KbId KbOfKey(const char *key)
{
    if (lstrcmpA(key, "KB5137282") == 0) return KB_5137282;
    if (lstrcmpA(key, "KB5137284") == 0) return KB_5137284;
    if (lstrcmpA(key, "KB5137285") == 0) return KB_5137285;
    if (lstrcmpA(key, "KB5137287") == 0) return KB_5137287;
    if (lstrcmpA(key, "KB5137288") == 0) return KB_5137288;
    if (lstrcmpA(key, "KB5137289") == 0) return KB_5137289;
    if (lstrcmpA(key, "KB5137295") == 0) return KB_5137295;
    if (lstrcmpA(key, "KB5137299") == 0) return KB_5137299;
    return KB_ID_COUNT;
}

static void AddPatchIfNeeded(const EnvInfo *env, DeployPlan *plan, const char *key)
{
    KbId id;

    if (key == NULL)
        return;
    id = KbOfKey(key);
    if (id != KB_ID_COUNT && EnvHasKb(env, id))
        return;
    AddPatchStep(plan, key);
}

static void ReadyPlan(const EnvInfo *env, DeployPlan *plan)
{
    plan->stage = STAGE_READY;
    AddNetStep(plan);
    AddPatchIfNeeded(env, plan, PatchKeyFor(env));
    CopyW(plan->message, 256, L"系统支持 .NET Framework 4.8，可以直接安装。");
}

static void UnsupportedPlan(DeployPlan *plan, const WCHAR *message)
{
    plan->stage = STAGE_UNSUPPORTED;
    plan->stepCount = 0;
    CopyW(plan->message, 256, message);
}

void BuildPlan(const EnvInfo *env, DeployPlan *plan)
{
    int build = env->os.build;
    WCHAR text[256];
    WCHAR net[96];
    WCHAR os[96];

    ZeroMemory(plan, sizeof(*plan));

    if (NetIsInstalled48(&env->net))
    {
        /* 已装 4.8/4.8.1 但缺本月安全更新时，仍然有活要干。
           月度更新换 KB 时需要同步替换包目录里的地址与大小。 */
        const char *patch = PatchKeyFor(env);
        KbId patchId = patch == NULL ? KB_ID_COUNT : KbOfKey(patch);

        if (patchId != KB_ID_COUNT && !EnvHasKb(env, patchId))
        {
            WCHAR patchW[24];
            MultiByteToWideChar(CP_ACP, 0, patch, -1, patchW, 24);
            patchW[23] = L'\0';
            NetDisplayName(&env->net, net, 96);
            plan->stage = STAGE_READY;
            AddPatchStep(plan, patch);
            FormatW(plan->message, 256,
                    L"已安装 .NET Framework %s，需要补 2026-12 安全更新（%s）。", net, patchW);
            return;
        }

        NetDisplayName(&env->net, net, 96);
        plan->stage = STAGE_INSTALLED;
        FormatW(plan->message, 256, L"已安装 .NET Framework %s，无需处理。", net);
        return;
    }

    if (build >= 14393 || build >= 22000 || build == 9600)
    {
        ReadyPlan(env, plan);
        return;
    }

    if (build == 9200)
    {
        if (env->os.isServer)
        {
            ReadyPlan(env, plan);
            return;
        }
        UnsupportedPlan(plan, L"Windows 8 不支持 .NET Framework 4.8，请先升级到 Windows 8.1。");
        return;
    }

    if (build == 7600)
    {
        plan->stage = STAGE_NEED_SP1;
        if (!EnvHasKb(env, KB_2533552))
            AddStep(plan, "KB2533552", L"安装 SP1 前置更新 KB2533552", "KB2533552");
        AddStep(plan, "SP1", L"安装 Windows 7 SP1", "SP1");
        CopyW(plan->message, 256, plan->stepCount > 1
            ? L"需要先安装 SP1 前置更新 KB2533552 和 Windows 7 SP1，完成后重启继续。"
            : L"需要先安装 Windows 7 SP1，完成后重启继续。");
        return;
    }

    if (build == 7601)
    {
        if (!EnvHasKb(env, KB_4490628))
            AddStep(plan, "KB4490628", L"安装补丁 KB4490628", "KB4490628");
        if (!EnvHasKb(env, KB_4474419))
            AddStep(plan, "KB4474419", L"安装补丁 KB4474419", "KB4474419");
        if (!EnvHasKb(env, KB_4019990))
            AddStep(plan, "KB4019990", L"安装补丁 KB4019990", "KB4019990");

        if (plan->stepCount == 0)
        {
            ReadyPlan(env, plan);
            return;
        }

        plan->stage = STAGE_NEED_PATCHES;
        AddNetStep(plan);
        AddPatchIfNeeded(env, plan, PatchKeyFor(env));
        CopyW(plan->message, 256, L"缺少前置补丁，安装完成后继续安装 .NET Framework 4.8。");
        return;
    }

    if (build >= 10240)
    {
        FormatW(text, 256, L"Windows 10 版本过旧（build %d），4.8 需要 1607/build 14393 及以上。", build);
        UnsupportedPlan(plan, text);
        return;
    }

    OsDisplayName(&env->os, os, 96);
    FormatW(text, 256, L"%s 不支持 .NET Framework 4.8，最低要求 Win7 SP1 / Server 2008 R2 SP1。", os);
    UnsupportedPlan(plan, text);
}

static void SetPackage(PackageInfo *out, const char *key, const WCHAR *fileName,
                       long long size, const WCHAR *url, PackageKind kind)
{
    ZeroMemory(out, sizeof(*out));
    lstrcpynA(out->key, key, sizeof(out->key));
    CopyW(out->fileName, 64, fileName);
    out->size = size;
    CopyW(out->url, 512, url);
    out->kind = kind;
}

typedef struct
{
    const char *key;
    const WCHAR *arch;
    const WCHAR *name;
    long long size;
    const WCHAR *url;
} PatchEntry;

/* 2026-12 .NET Framework 累积更新（CVE-2026-142748），按系统和架构区分。 */
static const PatchEntry kPatches[] =
{
    { "KB5137282", L"x64", L"windows11.0-kb5137282-x64-ndp481_bbcebf76a7279994641423104869a95bfff81be6.msu", 97073543LL,
      L"https://catalog.sf.dl.delivery.mp.microsoft.com/filestreamingservice/files/940be41d-b818-4d89-8567-4d27a94b54c4/public/windows11.0-kb5137282-x64-ndp481_bbcebf76a7279994641423104869a95bfff81be6.msu" },
    { "KB5137282", L"ARM64", L"windows11.0-kb5137282-arm64-ndp481_7f671204c0ce746532698d7c043c2101f7aa6872.msu", 116280352LL,
      L"https://catalog.sf.dl.delivery.mp.microsoft.com/filestreamingservice/files/877ca440-6a84-4758-85a8-c69169e0367c/public/windows11.0-kb5137282-arm64-ndp481_7f671204c0ce746532698d7c043c2101f7aa6872.msu" },
    { "KB5137284", L"x64", L"windows10.0-kb5137284-x64-ndp481_5c0042077c156198fe75e13ab56d5e8fdb854723.msu", 96858065LL,
      L"https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2026/12/windows10.0-kb5137284-x64-ndp481_5c0042077c156198fe75e13ab56d5e8fdb854723.msu" },
    { "KB5137285", L"x86", L"windows10.0-kb5137285-x86-ndp481_fcc4109424d73a9d3654034760162bb93d9abe02.msu", 65126794LL,
      L"https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2026/12/windows10.0-kb5137285-x86-ndp481_fcc4109424d73a9d3654034760162bb93d9abe02.msu" },
    { "KB5137285", L"x64", L"windows10.0-kb5137285-x64-ndp481_ec424eeaad54167700c09cf52e3b9eda1311eb41.msu", 97766539LL,
      L"https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2026/12/windows10.0-kb5137285-x64-ndp481_ec424eeaad54167700c09cf52e3b9eda1311eb41.msu" },
    { "KB5137287", L"x64", L"windows10.0-kb5137287-x64-ndp48_f158b8233dc919e1e05eee762672afcd5d8b2904.msu", 80673886LL,
      L"https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2026/12/windows10.0-kb5137287-x64-ndp48_f158b8233dc919e1e05eee762672afcd5d8b2904.msu" },
    { "KB5137288", L"x86", L"windows10.0-kb5137288-x86-ndp48_5398c9b40446999f7b17253eeb1fd9e5bd5c64ff.msu", 52501435LL,
      L"https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2026/12/windows10.0-kb5137288-x86-ndp48_5398c9b40446999f7b17253eeb1fd9e5bd5c64ff.msu" },
    { "KB5137288", L"x64", L"windows10.0-kb5137288-x64-ndp48_f5f423db3fcce3985ba509bb82f489bbfbcee03b.msu", 82544316LL,
      L"https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2026/12/windows10.0-kb5137288-x64-ndp48_f5f423db3fcce3985ba509bb82f489bbfbcee03b.msu" },
    { "KB5137288", L"ARM64", L"windows10.0-kb5137288-arm64-ndp48_114f0efdb315939e634436ad68d477ae7c325d1b.msu", 52491267LL,
      L"https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2026/12/windows10.0-kb5137288-arm64-ndp48_114f0efdb315939e634436ad68d477ae7c325d1b.msu" },
    { "KB5137289", L"x86", L"windows10.0-kb5137289-x86-ndp48_992ace88d0a02e9dbdbf996b155fdb4d27550ddd.msu", 55375513LL,
      L"https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2026/12/windows10.0-kb5137289-x86-ndp48_992ace88d0a02e9dbdbf996b155fdb4d27550ddd.msu" },
    { "KB5137289", L"x64", L"windows10.0-kb5137289-x64-ndp48_5d3b4f017d57280abb45c0854871a2cf447a75b4.msu", 96670925LL,
      L"https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2026/12/windows10.0-kb5137289-x64-ndp48_5d3b4f017d57280abb45c0854871a2cf447a75b4.msu" },
    { "KB5137295", L"x86", L"windows10.0-kb5137295-x86-ndp48_458ef246722e139b13b09506de04b1c659ce9c8e.msu", 36654206LL,
      L"https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2026/12/windows10.0-kb5137295-x86-ndp48_458ef246722e139b13b09506de04b1c659ce9c8e.msu" },
    { "KB5137295", L"x64", L"windows10.0-kb5137295-x64-ndp48_eb1ccfedc79b8ab6da4e1084f3139ee6e71c2205.msu", 64113632LL,
      L"https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2026/12/windows10.0-kb5137295-x64-ndp48_eb1ccfedc79b8ab6da4e1084f3139ee6e71c2205.msu" },
    { "KB5137299", L"x64", L"windows11.0-kb5137299-x64-ndp481_39076c826f79cf5f914c7765254f17ee244de294.msu", 106604901LL,
      L"https://catalog.sf.dl.delivery.mp.microsoft.com/filestreamingservice/files/51f1bd05-8077-4c13-910d-ec8425783132/public/windows11.0-kb5137299-x64-ndp481_39076c826f79cf5f914c7765254f17ee244de294.msu" },
    { "KB5137299", L"ARM64", L"windows11.0-kb5137299-arm64-ndp481_393b40fa7f421744e436747fb40051350a058eb9.msu", 129933323LL,
      L"https://catalog.sf.dl.delivery.mp.microsoft.com/filestreamingservice/files/a1a03745-346a-44b9-b2c6-40b0eff07c0b/public/windows11.0-kb5137299-arm64-ndp481_393b40fa7f421744e436747fb40051350a058eb9.msu" }
};

static BOOL FindPatchPackage(const char *key, const WCHAR *arch, PackageInfo *out)
{
    int i;

    for (i = 0; i < (int)(sizeof(kPatches) / sizeof(kPatches[0])); i++)
    {
        if (lstrcmpA(kPatches[i].key, key) == 0 && _wcsicmp(kPatches[i].arch, arch) == 0)
        {
            SetPackage(out, key, kPatches[i].name, kPatches[i].size, kPatches[i].url, PKG_MSU);
            return TRUE;
        }
    }
    return FALSE;
}

void CatalogGet(const char *key, const WCHAR *arch, PackageInfo *out)
{
    BOOL x64 = _wcsicmp(arch, L"x64") == 0;
    const WCHAR *bits = x64 ? L"x64" : L"x86";
    WCHAR name[64];
    WCHAR url[512];

    if (FindPatchPackage(key, arch, out))
        return;

    if (lstrcmpA(key, "KB2533552") == 0)
    {
        FormatW(name, 64, L"windows6.1-KB2533552-%s.msu", bits);
        if (x64)
            FormatW(url, 512, L"%smsdownload/update/software/crup/2011/05/windows6.1-kb2533552-x64_0ba5ac38d4e1c9588a1e53ad390d23c1e4ecd04d.msu", kBaseUrl);
        else
            FormatW(url, 512, L"%smsdownload/update/software/crup/2011/05/windows6.1-kb2533552-x86_f2061d1c40b34f88efbe55adf6803d278aa67064.msu", kBaseUrl);
        SetPackage(out, key, name, x64 ? 9676358LL : 4266799LL, url, PKG_MSU);
        return;
    }

    if (lstrcmpA(key, "SP1") == 0)
    {
        FormatW(name, 64, L"windows6.1-KB976932-%s.exe", bits);
        if (x64)
            FormatW(url, 512, L"%smsdownload/update/software/svpk/2011/02/windows6.1-kb976932-x64_74865ef2562006e51d7f9333b4a8d45b7a749dab.exe", kBaseUrl);
        else
            FormatW(url, 512, L"%smsdownload/update/software/svpk/2011/02/windows6.1-kb976932-x86_c3516bc5c9e69fee6d9ac4f981f5b95977a8a2fa.exe", kBaseUrl);
        SetPackage(out, key, name, x64 ? 947070088LL : 563934504LL, url, PKG_EXE);
        return;
    }

    if (lstrcmpA(key, "KB4490628") == 0)
    {
        FormatW(name, 64, L"windows6.1-KB4490628-%s.msu", bits);
        if (x64)
            FormatW(url, 512, L"%sc/msdownload/update/software/secu/2019/03/windows6.1-kb4490628-x64_d3de52d6987f7c8bdc2c015dca69eac96047c76e.msu", kBaseUrl);
        else
            FormatW(url, 512, L"%sc/msdownload/update/software/secu/2019/03/windows6.1-kb4490628-x86_3cdb3df55b9cd7ef7fcb24fc4e237ea287ad0992.msu", kBaseUrl);
        SetPackage(out, key, name, x64 ? 9543846LL : 4217422LL, url, PKG_MSU);
        return;
    }

    if (lstrcmpA(key, "KB4474419") == 0)
    {
        FormatW(name, 64, L"windows6.1-KB4474419-%s.msu", bits);
        if (x64)
            FormatW(url, 512, L"%sc/msdownload/update/software/secu/2019/09/windows6.1-kb4474419-v3-x64_b5614c6cea5cb4e198717789633dca16308ef79c.msu", kBaseUrl);
        else
            FormatW(url, 512, L"%sc/msdownload/update/software/secu/2019/09/windows6.1-kb4474419-v3-x86_0f687d50402790f340087c576886501b3223bec6.msu", kBaseUrl);
        SetPackage(out, key, name, x64 ? 55853327LL : 35919018LL, url, PKG_MSU);
        return;
    }

    if (lstrcmpA(key, "KB4019990") == 0)
    {
        FormatW(name, 64, L"windows6.1-KB4019990-%s.msu", bits);
        if (x64)
            FormatW(url, 512, L"%sc/msdownload/update/software/updt/2017/05/windows6.1-kb4019990-x64_35cc310e81ef23439ba0ec1f11d7b71dd34adfe5.msu", kBaseUrl);
        else
            FormatW(url, 512, L"%sc/msdownload/update/software/updt/2017/05/windows6.1-kb4019990-x86_1365fb557d5e5917cbf59b507eac066ad89ea3f7.msu", kBaseUrl);
        SetPackage(out, key, name, x64 ? 2873529LL : 1424481LL, url, PKG_MSU);
        return;
    }

    if (lstrcmpA(key, "NET48") == 0)
    {
        SetPackage(out, key, L"NDP48-x86-x64-AllOS-ENU.exe", 121346568LL,
                   L"http://download.microsoft.com/download/f/3/a/f3a6af84-da23-40a5-8d1c-49cc10c8e76f/NDP48-x86-x64-AllOS-ENU.exe",
                   PKG_EXE);
        return;
    }

    ZeroMemory(out, sizeof(*out));
    lstrcpynA(out->key, key, sizeof(out->key));
}

long long CatalogMinSize(const char *key, const WCHAR *arch)
{
    if (lstrcmpA(key, "SP1") == 0)
        return 300000000LL;
    if (lstrcmpA(key, "NET48") == 0)
        return 50000000LL;
    if (strncmp(key, "KB5137", 6) == 0)
    {
        /* 月度补丁体积从 36MB 到 130MB 不等，按目录体积留 10% 余量，
           既能识别下载截断，又不会把完整的 x86 包判成不完整。 */
        PackageInfo info;

        CatalogGet(key, arch, &info);
        if (info.size > 0)
            return info.size - info.size / 10;
    }
    if (lstrcmpA(key, "KB2533552") == 0)
        return 1000000LL;
    return 500000LL;
}
