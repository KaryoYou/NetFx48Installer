#ifndef NETFX48_H
#define NETFX48_H

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>

#define APP_TITLE       L".NET Framework 4.8 安装工具"
#define MAX_STEPS       8
#define MAX_RESUME      5

typedef enum
{
    STAGE_INSTALLED = 0,
    STAGE_READY,
    STAGE_NEED_SP1,
    STAGE_NEED_PATCHES,
    STAGE_UNSUPPORTED
} DeployStage;

typedef enum
{
    STEP_RESULT_OK = 0,
    STEP_RESULT_REBOOT,
    STEP_RESULT_FAILED
} StepResult;

typedef enum
{
    OUTCOME_INSTALLED = 0,
    OUTCOME_REBOOT,
    OUTCOME_FAILED
} OutcomeStatus;

typedef enum
{
    PKG_MSU = 0,
    PKG_EXE
} PackageKind;

typedef struct
{
    char id[24];
    WCHAR title[96];
    char pkgKey[24];
} InstallStep;

typedef struct
{
    DeployStage stage;
    InstallStep steps[MAX_STEPS];
    int stepCount;
    WCHAR message[256];
} DeployPlan;

typedef struct
{
    WCHAR product[128];
    int build;
    BOOL isServer;
    WCHAR arch[16];
} OsInfo;

typedef struct
{
    int release;
} NetInfo;

typedef struct
{
    OsInfo os;
    NetInfo net;
    BOOL isAdmin;
    BOOL pendingReboot;
    long long freeGb;
    unsigned int installedKbs;
} EnvInfo;

typedef enum
{
    KB_2533552 = 0,
    KB_4490628,
    KB_4474419,
    KB_4019990,
    KB_5137282,
    KB_5137284,
    KB_5137285,
    KB_5137287,
    KB_5137288,
    KB_5137289,
    KB_5137295,
    KB_5137299,
    KB_ID_COUNT
} KbId;

typedef struct
{
    char key[24];
    WCHAR fileName[64];
    long long size;
    WCHAR url[512];
    PackageKind kind;
} PackageInfo;

typedef struct
{
    OutcomeStatus status;
    WCHAR message[256];
    int completedSteps;
} DeployOutcome;

typedef struct
{
    void (*message)(void *ctx, const WCHAR *text);
    void (*stepStarted)(void *ctx, int index);
    void (*stepCompleted)(void *ctx, int index, StepResult result);
    void (*downloadStarted)(void *ctx);
    void (*downloadProgress)(void *ctx, long long received, long long total);
} DeployReporter;

typedef void (*DownloadProgressCallback)(long long received, long long total, void *user);

extern WCHAR g_appDir[MAX_PATH];
extern const WCHAR *kLanguagePackFileName;

void FormatW(WCHAR *buffer, int cch, const WCHAR *format, ...);
void CopyW(WCHAR *dst, int cch, const WCHAR *src);
BOOL ContainsNoCaseW(const WCHAR *text, const WCHAR *token);

void OsDisplayName(const OsInfo *os, WCHAR *out, int cch);
void OsDisplayNameWithProduct(const OsInfo *os, WCHAR *out, int cch);
void NetDisplayName(const NetInfo *net, WCHAR *out, int cch);
BOOL NetIsInstalled48(const NetInfo *net);
BOOL EnvHasKb(const EnvInfo *env, KbId id);
void BuildPlan(const EnvInfo *env, DeployPlan *plan);

void CatalogGet(const char *key, const WCHAR *arch, PackageInfo *out);
long long CatalogMinSize(const char *key, const WCHAR *arch);

BOOL ProbeEnvironment(EnvInfo *env);
BOOL IsElevated(void);
void GetNativeSystemDir(WCHAR *out, int cch);

BOOL FindLocalPackage(const char *key, const WCHAR *arch, WCHAR *out, int cch);
BOOL GetPackageTargetPath(const char *key, const WCHAR *arch, WCHAR *out, int cch);
BOOL FindLanguagePack(WCHAR *out, int cch);
BOOL RunPackage(const PackageInfo *pkg, const WCHAR *path, StepResult *result, WCHAR *error, int cchError);

BOOL DownloadFile(const WCHAR *url, const WCHAR *target, long long minimumSize,
                  DownloadProgressCallback callback, void *user,
                  WCHAR *error, int cchError);

void ExecuteDeploy(const EnvInfo *env, const DeployPlan *plan,
                   const DeployReporter *reporter, void *ctx, DeployOutcome *outcome);

void ResumeSchedule(const WCHAR *exePath);
BOOL ResumePending(void);
void ResumeClear(void);
int ResumeAttempts(void);
void ResumeIncrement(void);

void LogInit(const WCHAR *path);
const WCHAR *LogPath(void);
void LogWrite(const WCHAR *format, ...);
void LogReset(void);

int RunUi(HINSTANCE instance, BOOL resumeMode);
int RunCheck(BOOL toStdout, BOOL runTests);

#endif
