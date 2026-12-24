//
// Tests for TaskDialog and TaskDialogIndirect (KxCctl.dll), and for the
// redirection of their imports (KexRedirectTaskDialogImport in KexDll.dll).
//
// usage: taskdlg.exe <dll directory> [native]
//   native  run the dialog box tests with the original functions of comctl32
//           version 6, to find out whether a result is normal
//
// Start it with win7-missing-api-build.cmd, which compiles this file several
// times: the test program, and helper files (HELPER_EXE, HELPER_DLL) which
// import TaskDialog from comctl32.dll with and without a manifest.
//
// The dialog boxes are really shown. They are operated by the test itself.
//

#define _WIN32_WINNT 0x0601
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>

#if defined(HELPER_DLL)

__declspec(dllexport) void *Imports[] = {
#ifndef NO_TASKDIALOG
    (void *) TaskDialogIndirect,
#endif
    (void *) InitCommonControlsEx };
BOOL WINAPI DllMain(HINSTANCE Instance, DWORD Reason, void *Reserved) { return TRUE; }

#elif defined(HELPER_EXE)

//
// Exit code: 100 if everything works. The other imports are here because they
// must keep working after the import was redirected: they are forwarded to
// version 5.82, by name and by ordinal.
//

static HRESULT CALLBACK Callback(HWND Window, UINT Message, WPARAM w, LPARAM l, LONG_PTR Data)
{
    if (Message == TDN_CREATED) PostMessageW(Window, TDM_CLICK_BUTTON, 1234, 0);
    return S_OK;
}
int wmain(void)
{
    TASKDIALOG_BUTTON Button = {1234, L"Helper"};
    TASKDIALOGCONFIG c = {sizeof(c)};
    INITCOMMONCONTROLSEX i = {sizeof(i), ICC_LISTVIEW_CLASSES};
    HIMAGELIST Images;
    HWND Window;
    int Result = 0;
    WCHAR Path[MAX_PATH] = L"";

    InitCommonControls();
    if (!InitCommonControlsEx(&i)) return 1;
    Images = ImageList_Create(16, 16, ILC_COLOR32, 3, 1);
    if (!Images || ImageList_GetImageCount(Images) != 0 || !ImageList_Destroy(Images)) return 2;
    Window = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
    if (!Window) return 3;
    GetModuleFileNameW((HMODULE) GetClassLongPtrW(Window, GCLP_HMODULE), Path, MAX_PATH);
    DestroyWindow(Window);
    // No manifest: the controls of the program must still be version 5.82.
    if (!wcsstr(Path, L"_5.82.")) return 4;
    c.pButtons = &Button; c.cButtons = 1; c.pszContent = L"Helper"; c.pfCallback = Callback;
    if (TaskDialogIndirect(&c, &Result, NULL, NULL) != S_OK) return 5;
    return Result == 1234 ? 100 : 6;
}

#else

static int g_Pass, g_Fail, g_Skip;

#define CHECK(x) do { \
    if (x) { ++g_Pass; printf("[PASS] %s\n", #x); } \
    else { DWORD e = GetLastError(); ++g_Fail; printf("[FAIL] line %d: %s (last error %lu)\n", __LINE__, #x, e); } \
} while (0)

typedef HRESULT (WINAPI *PFN_TD)(HWND, HINSTANCE, PCWSTR, PCWSTR, PCWSTR, TASKDIALOG_COMMON_BUTTON_FLAGS, PCWSTR, int *);
typedef HRESULT (WINAPI *PFN_TDI)(const TASKDIALOGCONFIG *, int *, int *, BOOL *);
typedef BOOLEAN (NTAPI *PFN_REDIRECT)(PVOID, PIMAGE_IMPORT_DESCRIPTOR);
static PFN_TD pTaskDialog;
static PFN_TDI pTaskDialogIndirect;
static PFN_REDIRECT pRedirect;
static WCHAR g_Dir[MAX_PATH];

// The file which contains the window procedure of a class.
static BOOL ClassFrom(HWND Window, PCWSTR Text)
{
    WCHAR Path[MAX_PATH] = L"";
    GetModuleFileNameW((HMODULE) GetClassLongPtrW(Window, GCLP_HMODULE), Path, MAX_PATH);
    return wcsstr(Path, Text) != NULL;
}

typedef struct { int Buttons, Version6; WCHAR Texts[400]; } CHILDREN;
static BOOL CALLBACK CountChild(HWND Window, LPARAM l)
{
    CHILDREN *c = (CHILDREN *) l;
    WCHAR Class[50], Text[100];
    GetClassNameW(Window, Class, 50);
    if (lstrcmpiW(Class, L"Button") == 0 && (GetWindowLongW(Window, GWL_STYLE) & WS_VISIBLE)) {
        ++c->Buttons;
        if (ClassFrom(Window, L"common-controls_6595b64144ccf1df_6.")) ++c->Version6;
        GetWindowTextW(Window, Text, 100);
        wcscat(c->Texts, Text); wcscat(c->Texts, L"|");
    }
    return TRUE;
}
static void PrintButtons(const CHILDREN *c)
{
    char Text[1200];
    WideCharToMultiByte(CP_UTF8, 0, c->Texts, -1, Text, sizeof(Text), NULL, NULL);
    printf("%d buttons, %d of version 6: %s\n", c->Buttons, c->Version6, Text);
}
static void Children(HWND Window, CHILDREN *c) { ZeroMemory(c, sizeof(*c)); EnumChildWindows(Window, CountChild, (LPARAM) c); }

// "native" mode: the same tests with the original functions, as a reference.
static BOOL g_Native;

static BOOL OwnContextUnchanged(void)
{
    HANDLE h = (HANDLE) 1;
    BOOL Ok = GetCurrentActCtx(&h) && h == NULL;
    if (h) ReleaseActCtx(h);
    return Ok || g_Native;
}

//
// TaskDialog. It has no callback, so a timer finds the dialog box and operates it.
//

static struct { HWND Dialog; int Button; CHILDREN c; WCHAR Title[100]; BOOL Enabled; HWND Owner; } g_Simple;
static BOOL CALLBACK FindDialog(HWND Window, LPARAM l)
{
    WCHAR Class[50];
    GetClassNameW(Window, Class, 50);
    if (lstrcmpW(Class, L"#32770") == 0 && IsWindowVisible(Window)) { *(HWND *) l = Window; return FALSE; }
    return TRUE;
}
static void CALLBACK Timer(HWND Window, UINT Message, UINT_PTR Id, DWORD Time)
{
    HWND Dialog = NULL;
    EnumThreadWindows(GetCurrentThreadId(), FindDialog, (LPARAM) &Dialog);
    if (!Dialog) return;
    KillTimer(NULL, Id);
    g_Simple.Dialog = Dialog;
    GetWindowTextW(Dialog, g_Simple.Title, 100);
    Children(Dialog, &g_Simple.c);
    g_Simple.Enabled = g_Simple.Owner && IsWindowEnabled(g_Simple.Owner);
    if (g_Simple.Button) PostMessageW(Dialog, TDM_CLICK_BUTTON, g_Simple.Button, 0);
    else PostMessageW(Dialog, WM_CLOSE, 0, 0);
}
static int Simple(HWND Owner, HINSTANCE Instance, PCWSTR Title, PCWSTR Main, PCWSTR Text, int Buttons, PCWSTR Icon, int Click, HRESULT *hr)
{
    int Result = -1;
    ZeroMemory(&g_Simple, sizeof(g_Simple));
    g_Simple.Button = Click; g_Simple.Owner = Owner;
    SetTimer(NULL, 0, 50, Timer);
    *hr = pTaskDialog(Owner, Instance, Title, Main, Text, Buttons, Icon, &Result);
    return Result;
}

static void TestTaskDialog(void)
{
    HWND Owner = CreateWindowExW(0, L"STATIC", L"Owner", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 300, 200, NULL, NULL, NULL, NULL);
    HRESULT hr;
    printf("\n== TaskDialog\n");
    CHECK(Simple(NULL, NULL, L"Title 1", L"Main", L"Content", TDCBF_YES_BUTTON | TDCBF_NO_BUTTON | TDCBF_CANCEL_BUTTON, TD_WARNING_ICON, IDNO, &hr) == IDNO && hr == S_OK);
    CHECK(lstrcmpW(g_Simple.Title, L"Title 1") == 0);
    PrintButtons(&g_Simple.c);
    CHECK(g_Simple.c.Buttons == 3 && g_Simple.c.Version6 == 3);
    CHECK(Simple(NULL, NULL, L"T", L"M", NULL, TDCBF_YES_BUTTON | TDCBF_NO_BUTTON, NULL, IDYES, &hr) == IDYES && hr == S_OK && g_Simple.c.Buttons == 2);
    CHECK(Simple(NULL, NULL, L"T", L"M", NULL, TDCBF_RETRY_BUTTON | TDCBF_CLOSE_BUTTON, TD_ERROR_ICON, IDRETRY, &hr) == IDRETRY && hr == S_OK);
    CHECK(Simple(NULL, NULL, NULL, NULL, NULL, 0, NULL, IDOK, &hr) == IDOK && hr == S_OK && g_Simple.c.Buttons == 1);
    CHECK(Simple(NULL, NULL, L"T", L"Closed with the X button", NULL, TDCBF_OK_BUTTON | TDCBF_CANCEL_BUTTON, NULL, 0, &hr) == IDCANCEL && hr == S_OK);
    CHECK(Simple(Owner, NULL, L"T", L"Modal", NULL, TDCBF_OK_BUTTON, NULL, IDOK, &hr) == IDOK && hr == S_OK && !g_Simple.Enabled);
    CHECK(IsWindowEnabled(Owner));
    // A string resource of a DLL as the title
    {
        HINSTANCE Dll = GetModuleHandleW(L"user32.dll");
        WCHAR Text[100] = L"";
        UINT Id;
        for (Id = 1; Id < 2000 && LoadStringW(Dll, Id, Text, 100) < 2; ++Id);
        CHECK(Simple(NULL, Dll, MAKEINTRESOURCEW(Id), L"M", NULL, TDCBF_OK_BUTTON, NULL, IDOK, &hr) == IDOK && hr == S_OK);
        CHECK(Text[0] && lstrcmpW(g_Simple.Title, Text) == 0);
    }
    CHECK(OwnContextUnchanged());
    DestroyWindow(Owner);
}

//
// TaskDialogIndirect
//

typedef struct {
    int Count[20];
    UINT Order[40]; int Orders;
    LONG_PTR Data; BOOL DataOk;
    CHILDREN c;
    int LastButton, LastRadio;
    BOOL Verified, Vetoed, Context, Version5, Nested;
    DWORD Ticks[4];
    int Page2;
    HRESULT NestedResult; int NestedButton;
    LRESULT Progress;
} STATE;
static STATE g_State;

static void Record(UINT Message)
{
    if (Message < 20) ++g_State.Count[Message];
    if (g_State.Orders < 40) g_State.Order[g_State.Orders++] = Message;
}

static HRESULT CALLBACK SecondPage(HWND Window, UINT Message, WPARAM w, LPARAM l, LONG_PTR Data)
{
    HWND Child;
    if (Data != 222) g_State.DataOk = FALSE;
    if (!OwnContextUnchanged()) g_State.Context = FALSE;
    if (Message == TDN_NAVIGATED) {
        ++g_State.Page2;
        Child = CreateWindowExW(0, L"BUTTON", L"", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
        if (!ClassFrom(Child, L"_5.82.") && !ClassFrom(Child, L"USER32") && !ClassFrom(Child, L"user32") && !g_Native) g_State.Version5 = FALSE;
        DestroyWindow(Child);
        PostMessageW(Window, TDM_CLICK_BUTTON, 77, 0);
    }
    return S_OK;
}

static HRESULT CALLBACK MainCallback(HWND Window, UINT Message, WPARAM w, LPARAM l, LONG_PTR Data)
{
    HWND Child;
    Record(Message);
    if (Data != g_State.Data) g_State.DataOk = FALSE;
    if (!OwnContextUnchanged()) g_State.Context = FALSE;
    switch (Message) {
    case TDN_CREATED:
        Children(Window, &g_State.c);
        // A window which the program creates now must not be a version 6 control.
        Child = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
        g_State.Version5 = Child && (ClassFrom(Child, L"_5.82.") || g_Native);
        DestroyWindow(Child);
        SendMessageW(Window, TDM_CLICK_VERIFICATION, TRUE, FALSE);
        SendMessageW(Window, TDM_SET_PROGRESS_BAR_RANGE, 0, MAKELPARAM(0, 200));
        SendMessageW(Window, TDM_SET_PROGRESS_BAR_POS, 150, 0);
        g_State.Progress = SendMessageW(Window, TDM_SET_PROGRESS_BAR_POS, 160, 0);
        break;
    case TDN_RADIO_BUTTON_CLICKED: g_State.LastRadio = (int) w; break;
    case TDN_VERIFICATION_CLICKED: g_State.Verified = (BOOL) w; break;
    case TDN_BUTTON_CLICKED:
        g_State.LastButton = (int) w;
        if (w == 101) { g_State.Vetoed = TRUE; return S_FALSE; }       // stays open
        break;
    case TDN_TIMER:
        if (g_State.Count[TDN_TIMER] < 4) g_State.Ticks[g_State.Count[TDN_TIMER]] = (DWORD) w;
        // In TDN_CREATED, the original function would send TDN_RADIO_BUTTON_CLICKED forever.
        if (g_State.Count[TDN_TIMER] == 1) { SendMessageW(Window, TDM_CLICK_RADIO_BUTTON, 202, 0); SendMessageW(Window, TDM_CLICK_BUTTON, 101, 0); }
        if (g_State.Count[TDN_TIMER] == 2) return S_FALSE;             // starts again from 0
        if (g_State.Count[TDN_TIMER] == 3) SendMessageW(Window, TDM_CLICK_BUTTON, 102, 0);
        break;
    }
    return S_OK;
}

static HRESULT CALLBACK NavigateCallback(HWND Window, UINT Message, WPARAM w, LPARAM l, LONG_PTR Data)
{
    TASKDIALOGCONFIG c = {sizeof(c)};
    TASKDIALOG_BUTTON Button = {77, L"Second"};
    if (Data != 111) g_State.DataOk = FALSE;
    if (!OwnContextUnchanged()) g_State.Context = FALSE;
    if (Message == TDN_CREATED) {
        c.pszMainInstruction = L"Second page"; c.pButtons = &Button; c.cButtons = 1;
        c.pfCallback = SecondPage; c.lpCallbackData = 222;
        SendMessageW(Window, TDM_NAVIGATE_PAGE, 0, (LPARAM) &c);
        // The caller may reuse the memory as soon as the message returned.
        FillMemory(&c, sizeof(c), 0xCC);
    }
    return S_OK;
}

static HRESULT CALLBACK InnerCallback(HWND Window, UINT Message, WPARAM w, LPARAM l, LONG_PTR Data)
{
    if (Message == TDN_CREATED) PostMessageW(Window, TDM_CLICK_BUTTON, IDYES, 0);
    return S_OK;
}
static HRESULT CALLBACK OuterCallback(HWND Window, UINT Message, WPARAM w, LPARAM l, LONG_PTR Data)
{
    TASKDIALOGCONFIG c = {sizeof(c)};
    if (Message == TDN_CREATED) {
        c.hwndParent = Window; c.pszContent = L"Inner"; c.dwCommonButtons = TDCBF_YES_BUTTON; c.pfCallback = InnerCallback;
        g_State.NestedResult = pTaskDialogIndirect(&c, &g_State.NestedButton, NULL, NULL);
        g_State.Nested = OwnContextUnchanged();
        PostMessageW(Window, TDM_CLICK_BUTTON, IDCANCEL, 0);
    }
    return S_OK;
}

static HRESULT CALLBACK CloseCallback(HWND Window, UINT Message, WPARAM w, LPARAM l, LONG_PTR Data)
{
    if (Message == TDN_CREATED) PostMessageW(Window, TDM_CLICK_BUTTON, (WPARAM) Data, 0);
    return S_OK;
}

// Save the dialog box as a picture, for people to look at.
static void SavePicture(HWND Window, PCWSTR Path)
{
    RECT r;
    HDC Dc = GetDC(NULL), Memory = CreateCompatibleDC(Dc);
    BITMAPINFO i = {sizeof(BITMAPINFOHEADER)};
    BITMAPFILEHEADER f = {0x4D42};
    void *Bits;
    HBITMAP Bitmap;
    HANDLE File;
    DWORD Size, Written;
    GetWindowRect(Window, &r);
    i.bmiHeader.biWidth = r.right - r.left; i.bmiHeader.biHeight = r.bottom - r.top;
    i.bmiHeader.biPlanes = 1; i.bmiHeader.biBitCount = 32;
    Bitmap = CreateDIBSection(Dc, &i, DIB_RGB_COLORS, &Bits, NULL, 0);
    SelectObject(Memory, Bitmap);
    PrintWindow(Window, Memory, 0);
    GdiFlush();
    Size = i.bmiHeader.biWidth * i.bmiHeader.biHeight * 4;
    f.bfOffBits = sizeof(f) + sizeof(BITMAPINFOHEADER); f.bfSize = f.bfOffBits + Size;
    File = CreateFileW(Path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    WriteFile(File, &f, sizeof(f), &Written, NULL);
    WriteFile(File, &i.bmiHeader, sizeof(BITMAPINFOHEADER), &Written, NULL);
    WriteFile(File, Bits, Size, &Written, NULL);
    CloseHandle(File);
    DeleteDC(Memory); DeleteObject(Bitmap); ReleaseDC(NULL, Dc);
}
static HRESULT CALLBACK PictureCallback(HWND Window, UINT Message, WPARAM w, LPARAM l, LONG_PTR Data)
{
    if (Message == TDN_TIMER && w > 300) { SavePicture(Window, (PCWSTR) Data); PostMessageW(Window, TDM_CLICK_BUTTON, IDCANCEL, 0); }
    return S_OK;
}

static void TestTaskDialogIndirect(void)
{
    static const TASKDIALOG_BUTTON Buttons[] = { {101, L"First"}, {102, L"Second"} };
    static const TASKDIALOG_BUTTON Radios[] = { {201, L"Radio 1"}, {202, L"Radio 2"}, {203, L"Radio 3"} };
    TASKDIALOGCONFIG c = {sizeof(c)}, Copy;
    int Button = -1, Radio = -1;
    BOOL Verified = -1;
    WCHAR Path[MAX_PATH];
    int i;

    printf("\n== TaskDialogIndirect\n");
    CHECK(pTaskDialogIndirect(NULL, &Button, NULL, NULL) == E_INVALIDARG);
    c.cbSize = 5;
    c.pfCallback = MainCallback;
    CHECK(pTaskDialogIndirect(&c, &Button, NULL, NULL) == E_INVALIDARG);
    c.cbSize = sizeof(c);

    ZeroMemory(&g_State, sizeof(g_State));
    g_State.DataOk = g_State.Context = TRUE; g_State.Data = 0x12345678;
    c.dwFlags = TDF_CALLBACK_TIMER | TDF_SHOW_PROGRESS_BAR | TDF_ALLOW_DIALOG_CANCELLATION;
    c.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    c.pszWindowTitle = L"Title"; c.pszMainInstruction = L"Main"; c.pszContent = L"Content";
    c.pszVerificationText = L"Verify"; c.pszFooter = L"Footer"; c.pszExpandedInformation = L"More";
    c.pButtons = Buttons; c.cButtons = 2; c.pRadioButtons = Radios; c.cRadioButtons = 3; c.nDefaultRadioButton = 201;
    c.lpCallbackData = 0x12345678;
    Copy = c;
    CHECK(pTaskDialogIndirect(&c, &Button, &Radio, &Verified) == S_OK);
    CHECK(memcmp(&c, &Copy, sizeof(c)) == 0);
    CHECK(Button == 102 && Radio == 202 && Verified == TRUE);
    CHECK(g_State.DataOk && g_State.Context && g_State.Version5);
    CHECK(g_State.Vetoed && g_State.LastButton == 102 && g_State.LastRadio == 202 && g_State.Verified);
    CHECK(g_State.Count[TDN_DIALOG_CONSTRUCTED] == 1 && g_State.Count[TDN_CREATED] == 1 && g_State.Count[TDN_DESTROYED] == 1 && g_State.Count[TDN_TIMER] >= 3);
    CHECK(g_State.Order[0] == TDN_DIALOG_CONSTRUCTED && g_State.Order[g_State.Orders - 1] == TDN_DESTROYED);
    printf("timer: %lu %lu %lu\n", g_State.Ticks[1], g_State.Ticks[2], g_State.Ticks[3]);
    CHECK(g_State.Progress == 150 && g_State.Ticks[1] < g_State.Ticks[2] && g_State.Ticks[3] < g_State.Ticks[2]);
    PrintButtons(&g_State.c);
    CHECK(wcsstr(g_State.c.Texts, L"First|") && wcsstr(g_State.c.Texts, L"Second|") && wcsstr(g_State.c.Texts, L"Radio 3|"));
    // The verification check box is no window of its own.
    CHECK(g_State.c.Version6 == 6 && g_State.c.Buttons == 6);
    CHECK(OwnContextUnchanged());

    // Without a callback
    ZeroMemory(&g_Simple, sizeof(g_Simple));
    g_Simple.Button = 101;
    c.dwFlags = TDF_USE_COMMAND_LINKS; c.pfCallback = NULL;
    SetTimer(NULL, 0, 50, Timer);
    CHECK(pTaskDialogIndirect(&c, &Button, &Radio, &Verified) == S_OK && Button == 101 && Radio == 201 && Verified == FALSE);
    CHECK(g_Simple.c.Version6 == g_Simple.c.Buttons);

    // All output parameters are optional.
    ZeroMemory(&c, sizeof(c)); c.cbSize = sizeof(c);
    c.pfCallback = CloseCallback; c.lpCallbackData = IDOK;
    CHECK(pTaskDialogIndirect(&c, NULL, NULL, NULL) == S_OK);

    // Second page
    ZeroMemory(&g_State, sizeof(g_State));
    g_State.DataOk = g_State.Context = g_State.Version5 = TRUE;
    c.pfCallback = NavigateCallback; c.lpCallbackData = 111; Button = -1;
    CHECK(pTaskDialogIndirect(&c, &Button, NULL, NULL) == S_OK && Button == 77);
    CHECK(g_State.Page2 == 1 && g_State.DataOk && g_State.Context && g_State.Version5);

    // A dialog box which is opened by the callback of another one
    ZeroMemory(&g_State, sizeof(g_State));
    c.pfCallback = OuterCallback; c.dwCommonButtons = TDCBF_CANCEL_BUTTON; Button = -1;
    CHECK(pTaskDialogIndirect(&c, &Button, NULL, NULL) == S_OK && Button == IDCANCEL);
    CHECK(g_State.NestedResult == S_OK && g_State.NestedButton == IDYES && g_State.Nested);

    // Repetition
    c.pfCallback = CloseCallback; c.lpCallbackData = IDCANCEL;
    {
        DWORD Before, After, Handles, HandlesAfter;
        for (i = 0; i < 3; ++i) pTaskDialogIndirect(&c, NULL, NULL, NULL);
        Before = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS) + GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
        GetProcessHandleCount(GetCurrentProcess(), &Handles);
        for (i = 0; i < 10; ++i) pTaskDialogIndirect(&c, NULL, NULL, NULL);
        After = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS) + GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
        GetProcessHandleCount(GetCurrentProcess(), &HandlesAfter);
        printf("GUI objects %lu -> %lu, handles %lu -> %lu\n", Before, After, Handles, HandlesAfter);
        CHECK(After <= Before + 3 && HandlesAfter <= Handles + 3);
    }

    // Picture
    wsprintfW(Path, L"%spicture.bmp", g_Dir);
    DeleteFileW(Path);
    ZeroMemory(&c, sizeof(c)); c.cbSize = sizeof(c);
    c.dwFlags = TDF_CALLBACK_TIMER | TDF_USE_COMMAND_LINKS | TDF_EXPANDED_BY_DEFAULT;
    c.dwCommonButtons = TDCBF_CANCEL_BUTTON; c.pszWindowTitle = L"VxKex"; c.pszMainIcon = TD_INFORMATION_ICON;
    c.pszMainInstruction = L"Main instruction"; c.pszContent = L"Content text"; c.pszExpandedInformation = L"Expanded information";
    c.pszVerificationText = L"Verification"; c.pszFooter = L"Footer"; c.pszFooterIcon = TD_SHIELD_ICON;
    c.pButtons = Buttons; c.cButtons = 2; c.pRadioButtons = Radios; c.cRadioButtons = 3;
    c.pfCallback = PictureCallback; c.lpCallbackData = (LONG_PTR) Path;
    CHECK(pTaskDialogIndirect(&c, &Button, NULL, NULL) == S_OK && Button == IDCANCEL && GetFileAttributesW(Path) != INVALID_FILE_ATTRIBUTES);
}

static DWORD WINAPI DialogThread(void *Parameter)
{
    TASKDIALOGCONFIG c = {sizeof(c)};
    int i, Button, Ok = 0;
    c.pszContent = L"Thread"; c.pfCallback = CloseCallback; c.lpCallbackData = IDOK;
    for (i = 0; i < 5; ++i) {
        HRESULT hr;
        Button = -1;
        SetLastError(0);
        hr = pTaskDialogIndirect(&c, &Button, NULL, NULL);
        if (hr == S_OK && Button == IDOK) ++Ok;
        else printf("thread %lu, call %d: %08lX, button %d, last error %lu\n", GetCurrentThreadId(), i, hr, Button, GetLastError());
    }
    return Ok;
}

static HANDLE g_Go;
static DWORD WINAPI LoadThread(void *Parameter)
{
    int Button = 0;
    WaitForSingleObject(g_Go, INFINITE);
    return pTaskDialogIndirect(NULL, &Button, NULL, NULL);
}

//
// The first calls come from several threads at once, so that they load version 6
// of comctl32 at the same time. They show no dialog box, because the original
// function doesn't support that: the first dialog boxes of a process sometimes
// fail with 800403E9 if several threads open them at once.
//
static void TestThreads(void)
{
    HANDLE Threads[8];
    DWORD Ok, i, Total = 0;
    printf("\n== threads\n");
    g_Go = CreateEventW(NULL, TRUE, FALSE, NULL);
    for (i = 0; i < 8; ++i) Threads[i] = CreateThread(NULL, 0, LoadThread, NULL, 0, NULL);
    Sleep(100);
    SetEvent(g_Go);
    WaitForMultipleObjects(8, Threads, TRUE, 60000);
    for (i = 0; i < 8; ++i) { GetExitCodeThread(Threads[i], &Ok); if (Ok == (DWORD) E_INVALIDARG) ++Total; CloseHandle(Threads[i]); }
    CHECK(Total == 8);
    CloseHandle(g_Go);
    CHECK(DialogThread(NULL) == 5);
    Total = 0;
    for (i = 0; i < 4; ++i) Threads[i] = CreateThread(NULL, 0, DialogThread, NULL, 0, NULL);
    CHECK(WaitForMultipleObjects(4, Threads, TRUE, 60000) == WAIT_OBJECT_0);
    for (i = 0; i < 4; ++i) { GetExitCodeThread(Threads[i], &Ok); Total += Ok; CloseHandle(Threads[i]); }
    CHECK(Total == 20);
}

//
// Redirection
//

static PIMAGE_IMPORT_DESCRIPTOR FindImport(BYTE *Base)
{
    IMAGE_NT_HEADERS *Nt = (IMAGE_NT_HEADERS *) (Base + ((IMAGE_DOS_HEADER *) Base)->e_lfanew);
    PIMAGE_IMPORT_DESCRIPTOR d = (PIMAGE_IMPORT_DESCRIPTOR) (Base + Nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; d->Name; ++d) if (_strnicmp((char *) Base + d->Name, "comctl32", 8) == 0 || _strnicmp((char *) Base + d->Name, "kxcctl", 6) == 0) return d;
    return NULL;
}
static BOOL Redirect(PCWSTR File, BOOL *Changed)
{
    WCHAR Path[MAX_PATH];
    HMODULE Module;
    PIMAGE_IMPORT_DESCRIPTOR d;
    BOOL Result;
    wsprintfW(Path, L"%s%s", g_Dir, File);
    Module = LoadLibraryExW(Path, NULL, DONT_RESOLVE_DLL_REFERENCES);
    d = Module ? FindImport((BYTE *) Module) : NULL;
    if (!d) { printf("%ls: no import of comctl32 (error %lu)\n", File, GetLastError()); FreeLibrary(Module); return -1; }
    Result = pRedirect(Module, d);
    *Changed = _stricmp((char *) Module + d->Name, "kxcctl.dll") == 0;
    if (!*Changed && _stricmp((char *) Module + d->Name, "comctl32.dll") != 0) Result = -1;
    // Other imports are never touched.
    while ((++d)->Name) if (pRedirect(Module, d)) Result = -1;
    FreeLibrary(Module);
    return Result;
}

static DWORD Run(PCWSTR Path, PCWSTR DllDirectory)
{
    STARTUPINFOW s = {sizeof(s)};
    PROCESS_INFORMATION p;
    WCHAR *Old = (WCHAR *) malloc(65536), *New = (WCHAR *) malloc(67000);
    DWORD Code = 0;
    GetEnvironmentVariableW(L"PATH", Old, 32767);
    swprintf(New, 33000, L"%s;%s", DllDirectory, Old);
    SetEnvironmentVariableW(L"PATH", New);
    if (CreateProcessW(Path, NULL, NULL, NULL, FALSE, 0, NULL, NULL, &s, &p)) {
        if (WaitForSingleObject(p.hProcess, 20000) != WAIT_OBJECT_0) TerminateProcess(p.hProcess, 999);
        WaitForSingleObject(p.hProcess, 5000);
        GetExitCodeProcess(p.hProcess, &Code);
        CloseHandle(p.hProcess); CloseHandle(p.hThread);
    }
    SetEnvironmentVariableW(L"PATH", Old);
    free(Old); free(New);
    return Code;
}

static void TestRedirection(PCWSTR DllDirectory)
{
    WCHAR From[MAX_PATH], To[MAX_PATH], ManifestPath[MAX_PATH];
    ACTCTXW a = {sizeof(a)};
    HANDLE Context, File;
    ULONG_PTR Cookie;
    BOOL Changed;
    BYTE *Data;
    DWORD Size, n, i, Count = 0, Code;

    printf("\n== redirection of imports\n");
    CHECK(Redirect(L"plain.dll", &Changed) == TRUE && Changed);
    CHECK(Redirect(L"plain.exe", &Changed) == TRUE && Changed);
    CHECK(Redirect(L"with-manifest.dll", &Changed) == FALSE && !Changed);
    CHECK(Redirect(L"unrelated.dll", &Changed) == FALSE && !Changed);
    // The program has a manifest for version 6: nothing must be changed.
    wsprintfW(ManifestPath, L"%scomctl6.manifest", g_Dir);
    a.lpSource = ManifestPath;
    Context = CreateActCtxW(&a);
    CHECK(Context != INVALID_HANDLE_VALUE && ActivateActCtx(Context, &Cookie));
    CHECK(Redirect(L"plain.dll", &Changed) == FALSE && !Changed);
    DeactivateActCtx(0, Cookie);
    ReleaseActCtx(Context);

    // The real DLL loader: the program can't start, but it can with the changed name.
    wsprintfW(From, L"%splain.exe", g_Dir);
    Code = Run(From, DllDirectory);
    printf("without redirection: %08lX\n", Code);
    CHECK(Code == 0xC0000138 || Code == 0xC0000139);
    File = CreateFileW(From, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    Size = GetFileSize(File, NULL);
    Data = (BYTE *) malloc(Size);
    ReadFile(File, Data, Size, &n, NULL);
    CloseHandle(File);
    for (i = 0; i + 13 < Size; ++i) if (_stricmp((char *) Data + i, "comctl32.dll") == 0) { strcpy((char *) Data + i, "kxcctl.dll"); ++Count; }
    CHECK(Count == 1);
    wsprintfW(To, L"%sredirected.exe", g_Dir);
    File = CreateFileW(To, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    WriteFile(File, Data, Size, &n, NULL);
    CloseHandle(File);
    free(Data);
    Code = Run(To, DllDirectory);
    printf("with redirection: %lu (%08lX)\n", Code, Code);
    CHECK(Code == 100);
    DeleteFileW(To);
}

// Every function of version 5.82, by name and by ordinal, must lead to the same address.
static void TestForwards(HMODULE KxCctl)
{
    HMODULE Comctl = LoadLibraryW(L"comctl32.dll");
    BYTE *b = (BYTE *) Comctl;
    IMAGE_NT_HEADERS *Nt = (IMAGE_NT_HEADERS *) (b + ((IMAGE_DOS_HEADER *) b)->e_lfanew);
    IMAGE_EXPORT_DIRECTORY *e = (IMAGE_EXPORT_DIRECTORY *) (b + Nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress);
    DWORD *Functions = (DWORD *) (b + e->AddressOfFunctions), *Names = (DWORD *) (b + e->AddressOfNames), i, Bad = 0, Ordinals = 0;
    WCHAR Path[MAX_PATH];
    printf("\n== other functions\n");
    GetModuleFileNameW(Comctl, Path, MAX_PATH);
    CHECK(wcsstr(Path, L"_5.82.") != NULL);
    for (i = 0; i < e->NumberOfFunctions; ++i) {
        if (!Functions[i]) continue;
        ++Ordinals;
        if (GetProcAddress(Comctl, MAKEINTRESOURCEA(e->Base + i)) != GetProcAddress(KxCctl, MAKEINTRESOURCEA(e->Base + i))) { ++Bad; printf("ordinal %lu\n", e->Base + i); }
    }
    for (i = 0; i < e->NumberOfNames; ++i)
        if (GetProcAddress(Comctl, (char *) b + Names[i]) != GetProcAddress(KxCctl, (char *) b + Names[i])) { ++Bad; printf("name %s\n", b + Names[i]); }
    printf("%lu ordinals, %lu names\n", Ordinals, e->NumberOfNames);
    CHECK(Ordinals > 150 && Bad == 0);
    CHECK(!GetProcAddress(Comctl, "TaskDialog") && !GetProcAddress(Comctl, "TaskDialogIndirect"));
    CHECK((FARPROC) pTaskDialog == GetProcAddress(KxCctl, MAKEINTRESOURCEA(344)) && (FARPROC) pTaskDialogIndirect == GetProcAddress(KxCctl, MAKEINTRESOURCEA(345)));
}

// A dialog box that nobody closes would block the test forever.
static DWORD WINAPI Watchdog(void *Parameter)
{
    int i;
    Sleep(60000);
    printf("\n[BLOCKED] the test did not finish. Notifications of the main dialog box:");
    for (i = 0; i < g_State.Orders; ++i) printf(" %u", g_State.Order[i]);
    printf("\n");
    ExitProcess(4);
    return 0;
}

static HMODULE LoadBuilt(PCWSTR Directory, PCWSTR Name)
{
    WCHAR Path[MAX_PATH], Actual[MAX_PATH] = L"";
    HMODULE Module;
    wsprintfW(Path, L"%s\\%s", Directory, Name);
    Module = LoadLibraryExW(Path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (Module) GetModuleFileNameW(Module, Actual, MAX_PATH);
    printf("%ls -> %ls (error %lu)\n", Name, Actual, Module ? 0 : GetLastError());
    // Guard against testing the installed copy by accident.
    if (Module && lstrcmpiW(Path, Actual) != 0) return NULL;
    return Module;
}

int wmain(int argc, wchar_t **argv)
{
    HMODULE KexDll, KxCctl;
    DWORD Start = GetTickCount();

    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) { printf("usage: %ls <dll directory>\n", argv[0]); return 2; }
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    printf("%u-bit test\n", (unsigned) sizeof(void *) * 8);
    CloseHandle(CreateThread(NULL, 0, Watchdog, NULL, 0, NULL));
    GetModuleFileNameW(NULL, g_Dir, MAX_PATH);
    *(wcsrchr(g_Dir, L'\\') + 1) = 0;
    KexDll = LoadBuilt(argv[1], L"KexDll.dll");
    KxCctl = LoadBuilt(argv[1], L"KxCctl.dll");
    if (!KexDll || !KxCctl) { printf("[BLOCKED] could not load the freshly built DLLs\n"); return 3; }
    pTaskDialog = (PFN_TD) GetProcAddress(KxCctl, "TaskDialog");
    pTaskDialogIndirect = (PFN_TDI) GetProcAddress(KxCctl, "TaskDialogIndirect");
    pRedirect = (PFN_REDIRECT) GetProcAddress(KexDll, "KexRedirectTaskDialogImport");
    if (argc > 2 && lstrcmpW(argv[2], L"native") == 0) {
        WCHAR ManifestPath[MAX_PATH];
        ACTCTXW a = {sizeof(a)};
        ULONG_PTR Cookie;
        HMODULE Comctl6;
        wsprintfW(ManifestPath, L"%scomctl6.manifest", g_Dir);
        a.lpSource = ManifestPath;
        ActivateActCtx(CreateActCtxW(&a), &Cookie);
        Comctl6 = LoadLibraryW(L"comctl32.dll");
        pTaskDialog = (PFN_TD) GetProcAddress(Comctl6, "TaskDialog");
        pTaskDialogIndirect = (PFN_TDI) GetProcAddress(Comctl6, "TaskDialogIndirect");
        g_Native = TRUE;
        if (argc > 3) { TestThreads(); return g_Fail ? 1 : 0; }
        TestTaskDialog();
        TestTaskDialogIndirect();
        printf("\nnative: %d passed, %d failed\n", g_Pass, g_Fail);
        return g_Fail ? 1 : 0;
    }
    if (!pTaskDialog || !pTaskDialogIndirect || !pRedirect) { printf("[BLOCKED] exports are missing\n"); return 3; }

    TestThreads();
    if (argc > 2 && lstrcmpW(argv[2], L"threads") == 0) return g_Fail ? 1 : 0;
    TestForwards(KxCctl);
    TestTaskDialog();
    TestTaskDialogIndirect();
    TestRedirection(argv[1]);

    printf("\n%d passed, %d failed, %d skipped (%lu ms)\n", g_Pass, g_Fail, g_Skip, GetTickCount() - Start);
    return g_Fail ? 1 : 0;
}

#endif
