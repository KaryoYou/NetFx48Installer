#include "netfx48.h"
#include <commctrl.h>
#include <shellapi.h>

#define MSG_TEXT      (WM_APP + 1)
#define MSG_STEP      (WM_APP + 2)
#define MSG_STEP_DONE (WM_APP + 3)
#define MSG_DL_START  (WM_APP + 4)
#define MSG_DL_PROG   (WM_APP + 5)
#define MSG_FINISHED  (WM_APP + 6)

#define IDC_STEPS     2001
#define IDC_START     2002
#define IDC_REFRESH   2003
#define IDC_LOG       2004
#define IDC_REBOOT    2005
#define IDT_ELAPSED   1

#define COLOR_OK      RGB(34, 139, 34)
#define COLOR_FAIL    RGB(178, 34, 34)
#define COLOR_RUN     RGB(65, 105, 225)
#define COLOR_REBOOT  RGB(255, 140, 0)
#define COLOR_GRAY    RGB(128, 128, 128)
#define COLOR_ADVICE  RGB(109, 109, 109)

typedef struct
{
    HWND hwnd;
    HWND lblTitle;
    HWND lblSystem;
    HWND lblStepTitle;
    HWND lvSteps;
    HWND pb;
    HWND lblProgress;
    HWND lblElapsed;
    HWND txtTail;
    HWND btnStart;
    HWND btnRefresh;
    HWND btnLog;
    HWND btnReboot;
    HWND lblAdvice;
    HFONT fontUi;
    HFONT fontTitle;
    HFONT fontMono;
    EnvInfo env;
    DeployPlan plan;
    DeployOutcome outcome;
    DeployReporter reporter;
    BOOL running;
    BOOL resumeMode;
    DWORD startedTick;
    int lastPercent;
    DWORD lastPaintTick;
    COLORREF itemColors[16];
    HANDLE worker;
} AppState;

static void SetMarquee(AppState *s, BOOL on)
{
    LONG style = GetWindowLongW(s->pb, GWL_STYLE);
    LONG wanted = on ? (style | PBS_MARQUEE) : (style & ~PBS_MARQUEE);

    if (wanted != style)
    {
        SetWindowLongW(s->pb, GWL_STYLE, wanted);
        SetWindowPos(s->pb, NULL, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    SendMessageW(s->pb, PBM_SETMARQUEE, on ? TRUE : FALSE, 30);
}

static void SetProgress(AppState *s, int value)
{
    SetMarquee(s, FALSE);
    SendMessageW(s->pb, PBM_SETPOS, (WPARAM)(value < 0 ? 0 : value), 0);
}

static void SetStepState(AppState *s, int index, const WCHAR *text, COLORREF color)
{
    if (index < 0 || index >= ListView_GetItemCount(s->lvSteps))
        return;
    ListView_SetItemText(s->lvSteps, index, 1, (LPWSTR)text);
    if (index < 16)
        s->itemColors[index] = color;
    InvalidateRect(s->lvSteps, NULL, FALSE);
}

static int InsertStep(AppState *s, const WCHAR *title, const WCHAR *state, COLORREF color)
{
    LVITEMW item;
    int row;

    ZeroMemory(&item, sizeof(item));
    item.mask = LVIF_TEXT;
    item.pszText = (LPWSTR)title;
    row = ListView_InsertItem(s->lvSteps, &item);
    if (row < 0)
        return row;

    ListView_SetItemText(s->lvSteps, row, 1, (LPWSTR)state);
    if (row < 16)
        s->itemColors[row] = color;
    return row;
}

static void AppendTail(AppState *s, const WCHAR *text)
{
    WCHAR existing[1024];
    WCHAR merged[2048];
    int length;

    existing[0] = L'\0';
    GetWindowTextW(s->txtTail, existing, 1024);
    if (existing[0] == L'\0')
        CopyW(merged, 2048, text);
    else
        FormatW(merged, 2048, L"%s\r\n%s", text, existing);

    length = lstrlenW(merged);
    if (length > 900)
        CopyW(merged, 2048, merged + (length - 900));
    SetWindowTextW(s->txtTail, merged);
}

static void RenderPlan(AppState *s)
{
    WCHAR os[160];
    WCHAR net[128];
    WCHAR line[1024];
    int i;

    OsDisplayNameWithProduct(&s->env.os, os, 160);
    NetDisplayName(&s->env.net, net, 128);
    FormatW(line, 1024, L"%s  ·  %s  ·  当前 .NET：%s  ·  待重启：%s",
            os, s->env.os.arch, net, s->env.pendingReboot ? L"是" : L"否");
    SetWindowTextW(s->lblSystem, line);

    ListView_DeleteAllItems(s->lvSteps);
    if (s->plan.stepCount == 0)
    {
        InsertStep(s, s->plan.message,
                   s->plan.stage == STAGE_INSTALLED ? L"已完成" : L"不可用",
                   s->plan.stage == STAGE_INSTALLED ? COLOR_OK : COLOR_FAIL);
    }
    else
    {
        for (i = 0; i < s->plan.stepCount; i++)
            InsertStep(s, s->plan.steps[i].title, L"等待", COLOR_GRAY);
    }

    EnableWindow(s->btnStart, s->plan.stepCount > 0);
    SetWindowTextW(s->btnStart, s->plan.stage == STAGE_NEED_SP1 ? L"开始安装 SP1" : L"开始安装");
    SetMarquee(s, FALSE);
    SendMessageW(s->pb, PBM_SETPOS, 0, 0);
    SetWindowTextW(s->lblProgress, s->plan.message);
    SetWindowTextW(s->txtTail, L"");
}

static void RefreshState(AppState *s)
{
    if (s->running)
        return;

    SetCursor(LoadCursorW(NULL, IDC_WAIT));
    if (!ProbeEnvironment(&s->env))
    {
        SetWindowTextW(s->lblSystem, L"检测失败，请查看日志。");
        EnableWindow(s->btnStart, FALSE);
        SetCursor(LoadCursorW(NULL, IDC_ARROW));
        return;
    }

    BuildPlan(&s->env, &s->plan);
    RenderPlan(s);
    SetCursor(LoadCursorW(NULL, IDC_ARROW));

    if (s->plan.stage == STAGE_INSTALLED)
        ResumeClear();
}

static void MarkRunningDone(AppState *s)
{
    int count = ListView_GetItemCount(s->lvSteps);
    int i;
    WCHAR state[32];

    for (i = 0; i < count; i++)
    {
        state[0] = L'\0';
        ListView_GetItemText(s->lvSteps, i, 1, state, 32);
        if (lstrcmpW(state, L"进行中") == 0)
            SetStepState(s, i, L"已完成", COLOR_OK);
    }
}

static void MarkStepRunning(AppState *s, int index)
{
    int i;

    if (index < 0 || index >= s->plan.stepCount)
        return;
    for (i = 0; i < index; i++)
        SetStepState(s, i, L"已完成", COLOR_OK);
    SetStepState(s, index, L"进行中", COLOR_RUN);
}

static void MarkStepFinished(AppState *s, int index, StepResult result)
{
    if (result == STEP_RESULT_OK)
        SetStepState(s, index, L"已完成", COLOR_OK);
    else if (result == STEP_RESULT_REBOOT)
        SetStepState(s, index, L"需重启", COLOR_REBOOT);
    else
        SetStepState(s, index, L"失败", COLOR_FAIL);
}

static BOOL ScheduleResume(BOOL countAttempt)
{
    WCHAR exePath[MAX_PATH];

    if (countAttempt && ResumeAttempts() >= MAX_RESUME)
        return FALSE;

    if (GetModuleFileNameW(NULL, exePath, MAX_PATH) == 0)
        return FALSE;

    ResumeSchedule(exePath);
    if (countAttempt)
        ResumeIncrement();
    return TRUE;
}

static void Finish(AppState *s)
{
    s->running = FALSE;
    KillTimer(s->hwnd, IDT_ELAPSED);
    EnableWindow(s->btnRefresh, TRUE);
    SetWindowTextW(s->lblElapsed, L"");
    SetMarquee(s, FALSE);

    if (s->outcome.status == OUTCOME_INSTALLED)
    {
        int count = ListView_GetItemCount(s->lvSteps);
        int i;

        for (i = 0; i < count; i++)
            SetStepState(s, i, L"已完成", COLOR_OK);
        SendMessageW(s->pb, PBM_SETPOS, 100, 0);
        SetWindowTextW(s->lblProgress, s->outcome.message);
        SetWindowTextW(s->lblAdvice, L"重启后再次打开本程序可确认结果。");
        LogWrite(L"结果：Installed / %s", s->outcome.message);
        ResumeClear();
        ShowWindow(s->btnReboot, SW_SHOW);
        return;
    }

    if (s->outcome.status == OUTCOME_REBOOT)
    {
        BOOL scheduled;

        MarkRunningDone(s);
        SendMessageW(s->pb, PBM_SETPOS, 100, 0);
        SetWindowTextW(s->lblProgress, s->outcome.message);
        scheduled = ScheduleResume(TRUE);
        SetWindowTextW(s->lblAdvice, scheduled
            ? L"重启后会自动继续（会弹一次管理员确认，请点「是」）。"
            : L"自动继续次数已达上限，请重启后手动打开本程序。");
        LogWrite(L"结果：RebootRequired / %s", s->outcome.message);
        ShowWindow(s->btnReboot, SW_SHOW);
        return;
    }

    SendMessageW(s->pb, PBM_SETPOS, 0, 0);
    SetWindowTextW(s->lblProgress, L"安装未完成");
    SetWindowTextW(s->lblAdvice, s->outcome.message);
    LogWrite(L"失败：%s", s->outcome.message);
    SetFocus(s->btnLog);
}

static void BeginInstall(AppState *s);

static void ResumeInstall(AppState *s)
{
    if (s->plan.stage == STAGE_INSTALLED)
    {
        ResumeClear();
        MessageBoxW(s->hwnd, L"系统已安装 .NET Framework 4.8，无需再处理。", APP_TITLE,
                    MB_ICONINFORMATION | MB_OK);
        return;
    }
    if (s->plan.stage == STAGE_UNSUPPORTED)
    {
        ResumeClear();
        return;
    }
    if (s->env.pendingReboot)
    {
        ScheduleResume(FALSE);
        MessageBoxW(s->hwnd, L"系统还有更新未完成重启，请重新启动电脑后再继续。", APP_TITLE,
                    MB_ICONINFORMATION | MB_OK);
        return;
    }
    BeginInstall(s);
}

static void RepMessage(void *ctx, const WCHAR *text)
{
    AppState *s = (AppState *)ctx;
    DWORD bytes = (DWORD)((lstrlenW(text) + 1) * sizeof(WCHAR));
    WCHAR *copy = (WCHAR *)HeapAlloc(GetProcessHeap(), 0, bytes);

    if (copy == NULL)
        return;
    CopyMemory(copy, text, bytes);
    if (!PostMessageW(s->hwnd, MSG_TEXT, 0, (LPARAM)copy))
        HeapFree(GetProcessHeap(), 0, copy);
}

static void RepStepStarted(void *ctx, int index)
{
    AppState *s = (AppState *)ctx;
    PostMessageW(s->hwnd, MSG_STEP, (WPARAM)index, 0);
}

static void RepStepCompleted(void *ctx, int index, StepResult result)
{
    AppState *s = (AppState *)ctx;
    PostMessageW(s->hwnd, MSG_STEP_DONE, (WPARAM)index, (LPARAM)result);
}

static void RepDownloadStarted(void *ctx)
{
    AppState *s = (AppState *)ctx;
    PostMessageW(s->hwnd, MSG_DL_START, 0, 0);
}

static void RepDownloadProgress(void *ctx, long long received, long long total)
{
    AppState *s = (AppState *)ctx;
    int percent;
    DWORD now = GetTickCount();
    long long receivedMb;
    long long totalMb;

    if (total <= 0)
        return;
    percent = (int)(received * 100 / total);
    if (percent > 99 && received < total)
        percent = 99;
    if (percent == s->lastPercent && now - s->lastPaintTick < 300)
        return;
    s->lastPercent = percent;
    s->lastPaintTick = now;

    receivedMb = received >> 20;
    totalMb = total >> 20;
    if (receivedMb > 65535) receivedMb = 65535;
    if (totalMb > 65535) totalMb = 65535;

    PostMessageW(s->hwnd, MSG_DL_PROG, (WPARAM)percent,
                 (LPARAM)(((DWORD)receivedMb << 16) | (DWORD)totalMb));
}

static DWORD WINAPI WorkerProc(LPVOID param)
{
    AppState *s = (AppState *)param;

    ExecuteDeploy(&s->env, &s->plan, &s->reporter, s, &s->outcome);
    PostMessageW(s->hwnd, MSG_FINISHED, 0, 0);
    return 0;
}

static void BeginInstall(AppState *s)
{
    if (s->running || s->plan.stepCount == 0)
        return;

    if (s->env.pendingReboot)
    {
        MessageBoxW(s->hwnd, L"系统还有更新没完成重启，请先重启电脑再安装。", APP_TITLE,
                    MB_ICONINFORMATION | MB_OK);
        return;
    }

    s->running = TRUE;
    s->lastPercent = -1;
    s->lastPaintTick = 0;
    s->startedTick = GetTickCount();

    EnableWindow(s->btnStart, FALSE);
    EnableWindow(s->btnRefresh, FALSE);
    ShowWindow(s->btnReboot, SW_HIDE);
    {
        int count = ListView_GetItemCount(s->lvSteps);
        int i;
        for (i = 0; i < count; i++)
            SetStepState(s, i, L"等待", COLOR_GRAY);
    }
    SetMarquee(s, TRUE);
    SendMessageW(s->pb, PBM_SETPOS, 0, 0);
    SetWindowTextW(s->lblProgress, L"正在准备安装 ...");
    SetWindowTextW(s->lblElapsed, L"");
    LogReset();
    {
        WCHAR os[96];
        OsDisplayName(&s->env.os, os, 96);
        LogWrite(L"开始安装：%s / %s", os, s->env.os.arch);
    }
    SetTimer(s->hwnd, IDT_ELAPSED, 500, NULL);

    s->worker = CreateThread(NULL, 0, WorkerProc, s, 0, NULL);
    if (s->worker == NULL)
    {
        s->outcome.status = OUTCOME_FAILED;
        CopyW(s->outcome.message, 256, L"无法启动安装线程。");
        Finish(s);
    }
}

static void OpenLog(AppState *s)
{
    const WCHAR *path = LogPath();

    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES)
    {
        MessageBoxW(s->hwnd, L"日志还没生成，请先执行一次检测或安装。", APP_TITLE,
                    MB_ICONINFORMATION | MB_OK);
        return;
    }
    ShellExecuteW(s->hwnd, L"open", L"notepad.exe", path, NULL, SW_SHOWNORMAL);
}

static void Reboot(AppState *s)
{
    if (MessageBoxW(s->hwnd, L"现在重启电脑吗？未保存的工作请先处理。", APP_TITLE,
                    MB_YESNO | MB_ICONQUESTION) != IDYES)
        return;

    ShellExecuteW(NULL, L"open", L"shutdown.exe",
                  L"/r /t 15 /c \"安装程序需要重启电脑以继续。\"", NULL, SW_HIDE);
}

static HWND MakeControl(AppState *s, const WCHAR *className, const WCHAR *text, DWORD style,
                        int x, int y, int width, int height, HFONT font)
{
    HWND control = CreateWindowExW(0, className, text, WS_CHILD | WS_VISIBLE | style,
                                   x, y, width, height, s->hwnd, NULL,
                                   (HINSTANCE)GetWindowLongPtrW(s->hwnd, GWLP_HINSTANCE), NULL);
    if (control != NULL && font != NULL)
        SendMessageW(control, WM_SETFONT, (WPARAM)font, TRUE);
    return control;
}

static HWND MakeButton(AppState *s, const WCHAR *text, int id, int x, int y, int width)
{
    HWND button = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                  x, y, width, 30, s->hwnd, (HMENU)(INT_PTR)id,
                                  (HINSTANCE)GetWindowLongPtrW(s->hwnd, GWLP_HINSTANCE), NULL);
    if (button != NULL)
        SendMessageW(button, WM_SETFONT, (WPARAM)s->fontUi, TRUE);
    return button;
}

static void BuildUi(AppState *s)
{
    LVCOLUMNW column;
    HINSTANCE instance = (HINSTANCE)GetWindowLongPtrW(s->hwnd, GWLP_HINSTANCE);

    s->fontUi = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
    s->fontTitle = CreateFontW(-18, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
    s->fontMono = CreateFontW(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");

    s->lblTitle = MakeControl(s, L"STATIC", L"安装 .NET Framework 4.8", SS_LEFT,
                              16, 14, 300, 26, s->fontTitle);
    s->lblSystem = MakeControl(s, L"STATIC", L"", SS_LEFT,
                               18, 50, 624, 38, s->fontUi);
    s->lblStepTitle = MakeControl(s, L"STATIC", L"安装步骤", SS_LEFT,
                                  16, 94, 200, 18, s->fontUi);

    s->lvSteps = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                                 WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL
                                     | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
                                 18, 116, 624, 172, s->hwnd, (HMENU)IDC_STEPS,
                                 instance, NULL);
    ListView_SetExtendedListViewStyle(s->lvSteps, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    SendMessageW(s->lvSteps, WM_SETFONT, (WPARAM)s->fontUi, TRUE);

    ZeroMemory(&column, sizeof(column));
    column.mask = LVCF_TEXT | LVCF_WIDTH;
    column.pszText = L"步骤";
    column.cx = 462;
    ListView_InsertColumn(s->lvSteps, 0, &column);
    column.pszText = L"状态";
    column.cx = 132;
    ListView_InsertColumn(s->lvSteps, 1, &column);

    s->pb = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE,
                            18, 300, 624, 18, s->hwnd, NULL, instance, NULL);
    SendMessageW(s->pb, PBM_SETRANGE32, 0, 100);
    SendMessageW(s->pb, PBM_SETPOS, 0, 0);

    s->lblProgress = MakeControl(s, L"STATIC", L"等待开始", SS_LEFT,
                                 18, 322, 470, 20, s->fontUi);
    s->lblElapsed = MakeControl(s, L"STATIC", L"", SS_RIGHT,
                                492, 322, 150, 20, s->fontUi);

    s->txtTail = CreateWindowExW(0, L"EDIT", L"",
                                 WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE
                                     | ES_READONLY | WS_VSCROLL,
                                 18, 348, 624, 58, s->hwnd, NULL, instance, NULL);
    SendMessageW(s->txtTail, WM_SETFONT, (WPARAM)s->fontMono, TRUE);

    s->btnStart = MakeButton(s, L"开始安装", IDC_START, 18, 416, 132);
    s->btnRefresh = MakeButton(s, L"重新检测", IDC_REFRESH, 160, 416, 120);
    s->btnLog = MakeButton(s, L"打开日志", IDC_LOG, 290, 416, 110);
    s->btnReboot = MakeButton(s, L"立即重启", IDC_REBOOT, 410, 416, 110);
    ShowWindow(s->btnReboot, SW_HIDE);

    s->lblAdvice = MakeControl(s, L"STATIC", L"需要重启时会记住进度，重启后自动继续。", SS_LEFT,
                               18, 452, 624, 34, s->fontUi);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    AppState *s = (AppState *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    if (message == WM_CREATE)
    {
        CREATESTRUCTW *create = (CREATESTRUCTW *)lParam;
        s = (AppState *)create->lpCreateParams;
        s->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)s);

        s->reporter.message = RepMessage;
        s->reporter.stepStarted = RepStepStarted;
        s->reporter.stepCompleted = RepStepCompleted;
        s->reporter.downloadStarted = RepDownloadStarted;
        s->reporter.downloadProgress = RepDownloadProgress;

        BuildUi(s);
        RefreshState(s);
        if (s->resumeMode)
            ResumeInstall(s);
        else if (ResumePending())
        {
            /* 上次没走完但重启时没自动起来（比如没点管理员确认），打开就提醒继续。 */
            if (s->plan.stage == STAGE_INSTALLED || s->plan.stage == STAGE_UNSUPPORTED)
                ResumeClear();
            else if (MessageBoxW(hwnd, L"检测到上次安装还没完成，现在继续吗？", APP_TITLE,
                                 MB_YESNO | MB_ICONQUESTION) == IDYES)
                ResumeInstall(s);
        }
        return 0;
    }

    if (s == NULL)
        return DefWindowProcW(hwnd, message, wParam, lParam);

    switch (message)
    {
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDC_START:
            BeginInstall(s);
            return 0;
        case IDC_REFRESH:
            RefreshState(s);
            return 0;
        case IDC_LOG:
            OpenLog(s);
            return 0;
        case IDC_REBOOT:
            Reboot(s);
            return 0;
        }
        break;

    case WM_TIMER:
        if (wParam == IDT_ELAPSED && s->running)
        {
            DWORD elapsed = (GetTickCount() - s->startedTick) / 1000;
            WCHAR text[32];
            FormatW(text, 32, L"已用时 %02d:%02d", (int)(elapsed / 60), (int)(elapsed % 60));
            SetWindowTextW(s->lblElapsed, text);
        }
        return 0;

    case MSG_TEXT:
    {
        WCHAR *text = (WCHAR *)lParam;
        SetWindowTextW(s->lblProgress, text);
        AppendTail(s, text);
        LogWrite(L"%s", text);
        HeapFree(GetProcessHeap(), 0, text);
        return 0;
    }

    case MSG_STEP:
        if ((int)wParam >= 0 && (int)wParam < s->plan.stepCount)
        {
            WCHAR text[160];
            MarkStepRunning(s, (int)wParam);
            SetMarquee(s, TRUE);
            FormatW(text, 160, L"正在执行：%s", s->plan.steps[wParam].title);
            SetWindowTextW(s->lblProgress, text);
        }
        return 0;

    case MSG_STEP_DONE:
        MarkStepFinished(s, (int)wParam, (StepResult)lParam);
        SetMarquee(s, TRUE);
        return 0;

    case MSG_DL_START:
        SetProgress(s, 0);
        s->lastPercent = -1;
        return 0;

    case MSG_DL_PROG:
    {
        int percent = (int)wParam;
        DWORD receivedMb = ((DWORD)lParam >> 16) & 0xFFFF;
        DWORD totalMb = (DWORD)lParam & 0xFFFF;
        WCHAR text[160];

        SetProgress(s, percent);
        FormatW(text, 160, L"下载中：%lu / %lu MB（%d%%）", receivedMb, totalMb, percent);
        SetWindowTextW(s->lblProgress, text);
        return 0;
    }

    case MSG_FINISHED:
        Finish(s);
        if (s->worker)
        {
            CloseHandle(s->worker);
            s->worker = NULL;
        }
        return 0;

    case WM_CTLCOLORSTATIC:
    {
        HDC dc = (HDC)wParam;
        SetBkColor(dc, GetSysColor(COLOR_WINDOW));
        SetTextColor(dc, (HWND)lParam == s->lblAdvice
            ? COLOR_ADVICE
            : GetSysColor(COLOR_WINDOWTEXT));
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    }

    case WM_NOTIFY:
    {
        LPNMHDR header = (LPNMHDR)lParam;
        if (header->idFrom == IDC_STEPS && header->code == NM_CUSTOMDRAW)
        {
            LPNMLVCUSTOMDRAW draw = (LPNMLVCUSTOMDRAW)lParam;
            if (draw->nmcd.dwDrawStage == CDDS_PREPAINT)
                return CDRF_NOTIFYITEMDRAW;
            if (draw->nmcd.dwDrawStage == CDDS_ITEMPREPAINT)
            {
                int index = (int)draw->nmcd.dwItemSpec;
                if (index >= 0 && index < 16)
                    draw->clrText = s->itemColors[index];
                return CDRF_NEWFONT;
            }
        }
        break;
    }

    case WM_DESTROY:
        if (s->fontUi) DeleteObject(s->fontUi);
        if (s->fontTitle) DeleteObject(s->fontTitle);
        if (s->fontMono) DeleteObject(s->fontMono);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}

int RunUi(HINSTANCE instance, BOOL resumeMode)
{
    WNDCLASSEXW windowClass;
    INITCOMMONCONTROLSEX controls;
    AppState *state;
    RECT rect;
    HWND hwnd;
    MSG message;
    int width;
    int height;
    int x;
    int y;

    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&controls);

    ZeroMemory(&windowClass, sizeof(windowClass));
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = WndProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(NULL, IDC_ARROW);
    windowClass.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    windowClass.lpszClassName = L"NetFx48InstallerWindow";
    windowClass.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    windowClass.hIconSm = windowClass.hIcon;
    RegisterClassExW(&windowClass);

    state = (AppState *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(AppState));
    if (state == NULL)
        return 1;
    state->resumeMode = resumeMode;

    rect.left = 0;
    rect.top = 0;
    rect.right = 660;
    rect.bottom = 492;
    AdjustWindowRectEx(&rect, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE, 0);
    width = rect.right - rect.left;
    height = rect.bottom - rect.top;
    x = (GetSystemMetrics(SM_CXSCREEN) - width) / 2;
    y = (GetSystemMetrics(SM_CYSCREEN) - height) / 2;

    hwnd = CreateWindowExW(0, windowClass.lpszClassName, APP_TITLE,
                           WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                           x, y, width, height, NULL, NULL, instance, state);
    if (hwnd == NULL)
        return 1;

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    while (GetMessageW(&message, NULL, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    HeapFree(GetProcessHeap(), 0, state);
    return 0;
}
