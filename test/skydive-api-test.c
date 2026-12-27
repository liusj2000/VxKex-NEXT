// Tests for the functions described in
// docx\ (design document of 2026-12-27 about the functions Open Skydive 0.6.5 needs)
//
// Usage: skydive-api-test.exe <directory with the freshly built Kx DLLs>
// Build and run with test\win7-missing-api-build.cmd (x64 and Win32).
//
// The suspend and resume events are simulated: the test sends WM_POWERBROADCAST to
// its own windows only. The computer doesn't go to sleep.

#define _WIN32_WINNT 0x0601
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#ifndef CONSOLE_ONLY
#include <mfapi.h>
#include <mfidl.h>
#endif

static int g_Pass, g_Fail, g_Skip;

#define CHECK(x) do { \
    if (x) { ++g_Pass; printf("[PASS] %s\n", #x); } \
    else { DWORD e_ = GetLastError(); ++g_Fail; printf("[FAIL] line %d: %s (last error %lu)\n", __LINE__, #x, e_); } \
    } while (0)
#define SKIP(why) do { ++g_Skip; printf("[SKIP] %s\n", why); } while (0)

static void *Get(HMODULE Module, const char *Name)
{
    void *Address = (void *) GetProcAddress(Module, Name);
    printf("\n--- %s ---\n", Name);
    CHECK(Address != NULL);
    return Address;
}

static HMODULE Load(PCWSTR Directory, PCWSTR Name)
{
    WCHAR Path[MAX_PATH];
    HMODULE Module;
    _snwprintf_s(Path, MAX_PATH, _TRUNCATE, L"%s\\%s", Directory, Name);
    Module = LoadLibraryExW(Path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!Module) { printf("cannot load %ls: error %lu\n", Path, GetLastError()); ++g_Fail; }
    return Module;
}

///////////////////////////////////////////////////////////////////////////////
// Suspend and resume

typedef ULONG (CALLBACK *PFN_EVENT)(void *Context, ULONG Type, void *Setting);
typedef struct { PFN_EVENT Callback; void *Context; } SUBSCRIBE;
typedef ULONG (WINAPI *PFN_ON)(ULONG, HANDLE, HPOWERNOTIFY *);
typedef ULONG (WINAPI *PFN_OFF)(HPOWERNOTIFY);
typedef HPOWERNOTIFY (WINAPI *PFN_USER_ON)(HANDLE, ULONG);
typedef BOOL (WINAPI *PFN_USER_OFF)(HPOWERNOTIFY);

typedef struct {
    volatile LONG Calls;
    volatile ULONG Last;
    void *Setting;
    DWORD ThreadId;
    PFN_OFF Off;            // unregister inside the callback
    HPOWERNOTIFY Handle;
    ULONG OffResult;
} EVENTS;

static ULONG CALLBACK EventCallback(void *Context, ULONG Type, void *Setting)
{
    EVENTS *Events = (EVENTS *) Context;
    Events->Last = Type;
    Events->Setting = Setting;
    Events->ThreadId = GetCurrentThreadId();
    InterlockedIncrement(&Events->Calls);
    if (Events->Off) Events->OffResult = Events->Off(Events->Handle);
    return 0;
}

#ifndef CONSOLE_ONLY

typedef struct { HWND Windows[16]; int Count; int Visible; } HIDDEN;

static BOOL CALLBACK FindHidden(HWND Window, LPARAM Param)
{
    HIDDEN *Hidden = (HIDDEN *) Param;
    WCHAR Name[64];
    DWORD ProcessId;
    GetWindowThreadProcessId(Window, &ProcessId);
    if (ProcessId == GetCurrentProcessId() && GetClassNameW(Window, Name, 64) &&
        !wcscmp(Name, L"VxKexEffectivePowerMode") && Hidden->Count < 16) {
        Hidden->Windows[Hidden->Count++] = Window;
        if (IsWindowVisible(Window)) ++Hidden->Visible;
    }
    return TRUE;
}

// What Windows does for a real event, but only for the windows of KxMi in this process.
static int Broadcast(ULONG Event)
{
    HIDDEN Hidden = {0};
    int i;
    EnumWindows(FindHidden, (LPARAM) &Hidden);
    for (i = 0; i < Hidden.Count; ++i) SendMessageW(Hidden.Windows[i], WM_POWERBROADCAST, Event, 0);
    return Hidden.Count;
}

static int CountHidden(void)
{
    HIDDEN Hidden = {0};
    EnumWindows(FindHidden, (LPARAM) &Hidden);
    if (Hidden.Visible) { ++g_Fail; printf("[FAIL] a window of KxMi is visible\n"); }
    return Hidden.Count;
}

#endif

#ifdef CONSOLE_ONLY

// This program doesn't use user32. Registering must not load it.
int wmain(int argc, WCHAR **argv)
{
    EVENTS Events = {0};
    SUBSCRIBE Subscribe = { EventCallback, &Events };
    HPOWERNOTIFY Handle = (HPOWERNOTIFY) 1;
    HMODULE Mi;
    PFN_ON pOn;

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) return 2;
    CHECK(GetModuleHandleW(L"user32.dll") == NULL);
    Mi = Load(argv[1], L"KxMi.dll");
    if (!Mi) return 1;
    pOn = (PFN_ON) Get(Mi, "PowerRegisterSuspendResumeNotification");
    if (GetModuleHandleW(L"user32.dll") != NULL) {
        SKIP("loading KxMi.dll has already loaded user32.dll");
    } else {
        CHECK(pOn(2, &Subscribe, &Handle) == ERROR_NOT_SUPPORTED && Handle == NULL);
        CHECK(GetModuleHandleW(L"user32.dll") == NULL);
    }
    printf("\n%d passed, %d failed, %d skipped\n", g_Pass, g_Fail, g_Skip);
    return g_Fail != 0;
}

#else

static void TestSuspendCallback(PFN_ON pOn, PFN_OFF pOff)
{
    static const ULONG Good[] = { PBT_APMSUSPEND, PBT_APMRESUMESUSPEND, PBT_APMRESUMEAUTOMATIC };
    static const ULONG Other[] = { PBT_APMPOWERSTATUSCHANGE, PBT_POWERSETTINGCHANGE, PBT_APMQUERYSUSPEND };
    EVENTS First = {0}, Second = {0};
    SUBSCRIBE Subscribe = { EventCallback, &First };
    HPOWERNOTIFY Handle = (HPOWERNOTIFY) 1, Handle2 = NULL;
    HIDDEN Hidden = {0};
    int i;

    CHECK(pOn(DEVICE_NOTIFY_WINDOW_HANDLE, &Subscribe, &Handle) == ERROR_INVALID_PARAMETER && Handle == NULL);
    CHECK(pOn(2, NULL, &Handle) == ERROR_INVALID_PARAMETER);
    CHECK(pOn(2, &Subscribe, NULL) == ERROR_INVALID_PARAMETER);
    Subscribe.Callback = NULL;
    CHECK(pOn(2, &Subscribe, &Handle) == ERROR_INVALID_PARAMETER);
    Subscribe.Callback = EventCallback;

    CHECK(pOn(2, &Subscribe, &Handle) == ERROR_SUCCESS && Handle != NULL);
    // The parameters are copied.
    memset(&Subscribe, 0xCC, sizeof(Subscribe));
    CHECK(CountHidden() == 1);

    for (i = 0; i < ARRAYSIZE(Good); ++i) {
        First.Calls = 0;
        First.Setting = (void *) 1;
        CHECK(Broadcast(Good[i]) == 1);
        CHECK(First.Calls == 1 && First.Last == Good[i] && First.Setting == NULL);
    }
    CHECK(First.ThreadId != GetCurrentThreadId());
    First.Calls = 0;
    for (i = 0; i < ARRAYSIZE(Other); ++i) Broadcast(Other[i]);
    CHECK(First.Calls == 0);

    // Other programs can't end it.
    EnumWindows(FindHidden, (LPARAM) &Hidden);
    SendMessageW(Hidden.Windows[0], WM_CLOSE, 0, 0);
    PostMessageW(Hidden.Windows[0], WM_CLOSE, 0, 0);
    CHECK(SendMessageW(Hidden.Windows[0], WM_QUERYENDSESSION, 0, 0) == TRUE);
    Sleep(200);
    Broadcast(PBT_APMSUSPEND);
    CHECK(First.Calls == 1);

    // Two registrations are independent.
    Subscribe.Callback = EventCallback;
    Subscribe.Context = &Second;
    CHECK(pOn(2, &Subscribe, &Handle2) == ERROR_SUCCESS && Handle2 != Handle);
    First.Calls = 0;
    CHECK(Broadcast(PBT_APMSUSPEND) == 2);
    CHECK(First.Calls == 1 && Second.Calls == 1);
    CHECK(pOff(Handle) == ERROR_SUCCESS);
    CHECK(pOff(Handle) == ERROR_INVALID_HANDLE);
    CHECK(Broadcast(PBT_APMRESUMESUSPEND) == 1);
    CHECK(First.Calls == 1 && Second.Calls == 2);

    // Unregister inside the callback.
    Second.Off = pOff;
    Second.Handle = Handle2;
    Second.OffResult = 77;
    Broadcast(PBT_APMSUSPEND);
    CHECK(Second.Calls == 3 && Second.OffResult == ERROR_SUCCESS);
    for (i = 0; i < 100 && CountHidden(); ++i) Sleep(20);
    CHECK(CountHidden() == 0);
    CHECK(pOff(Handle2) == ERROR_INVALID_HANDLE);
    CHECK(pOff(NULL) == ERROR_INVALID_HANDLE);
    CHECK(pOff((HPOWERNOTIFY) (ULONG_PTR) 0x7ffffff0) == ERROR_INVALID_HANDLE);
}

static volatile LONG g_Messages;
static volatile WPARAM g_LastMessage;
static PFN_USER_OFF g_OffInWindow;
static HPOWERNOTIFY g_WindowHandle;
static BOOL g_OffInWindowResult;

static LRESULT CALLBACK TargetProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
{
    if (Message == WM_POWERBROADCAST) {
        g_LastMessage = WParam;
        InterlockedIncrement(&g_Messages);
        if (g_OffInWindow) {
            g_OffInWindowResult = g_OffInWindow(g_WindowHandle);
            g_OffInWindow = NULL;
        }
        return TRUE;
    }
    return DefWindowProcW(Window, Message, WParam, LParam);
}

typedef struct { HWND Parent; DWORD Style; HWND Window; HANDLE Ready, Go; DWORD Busy; } TARGET;

// A window with a message loop in its own thread, like in a browser.
static DWORD WINAPI TargetThread(void *Parameter)
{
    TARGET *Target = (TARGET *) Parameter;
    MSG Message;
    Target->Window = CreateWindowExW(0, L"SkydiveTarget", L"", Target->Style, 0, 0, 10, 10, Target->Parent, NULL, GetModuleHandleW(NULL), NULL);
    SetEvent(Target->Ready);
    while (GetMessageW(&Message, NULL, 0, 0) > 0) {
        if (Message.message == WM_APP) { Sleep(Target->Busy); continue; }
        DispatchMessageW(&Message);
    }
    return 0;
}

static HANDLE StartTarget(TARGET *Target, HWND Parent, DWORD Style)
{
    HANDLE Thread;
    memset(Target, 0, sizeof(*Target));
    Target->Parent = Parent;
    Target->Style = Style;
    Target->Ready = CreateEvent(NULL, FALSE, FALSE, NULL);
    Thread = CreateThread(NULL, 0, TargetThread, Target, 0, NULL);
    WaitForSingleObject(Target->Ready, INFINITE);
    CloseHandle(Target->Ready);
    return Thread;
}

static void StopTarget(TARGET *Target, HANDLE Thread)
{
    PostThreadMessageW(GetThreadId(Thread), WM_QUIT, 0, 0);
    CHECK(WaitForSingleObject(Thread, 5000) == WAIT_OBJECT_0);
    CloseHandle(Thread);
}

static void TestSuspendWindow(PFN_USER_ON pOn, PFN_USER_OFF pOff)
{
    WNDCLASSW Class = {0};
    TARGET Target;
    HANDLE Thread;
    HPOWERNOTIFY Handle;
    EVENTS Events = {0};
    SUBSCRIBE Subscribe = { EventCallback, &Events };
    DWORD Time;
    int i;

    Class.lpfnWndProc = TargetProc;
    Class.hInstance = GetModuleHandleW(NULL);
    Class.lpszClassName = L"SkydiveTarget";
    CHECK(RegisterClassW(&Class) != 0);

    SetLastError(0);
    CHECK(pOn((HANDLE) (ULONG_PTR) 0x12345678, DEVICE_NOTIFY_WINDOW_HANDLE) == NULL && GetLastError() == ERROR_INVALID_WINDOW_HANDLE);
    CHECK(pOn(NULL, DEVICE_NOTIFY_WINDOW_HANDLE) == NULL && GetLastError() == ERROR_INVALID_WINDOW_HANDLE);
    CHECK(pOn(&Subscribe, 1) == NULL && GetLastError() == ERROR_INVALID_PARAMETER);
    CHECK(pOn(NULL, 2) == NULL && GetLastError() == ERROR_INVALID_PARAMETER);
    CHECK(!pOff(NULL) && GetLastError() == ERROR_INVALID_HANDLE);

    // A callback function
    Handle = pOn(&Subscribe, 2);
    CHECK(Handle != NULL && Handle != (HPOWERNOTIFY) 1);
    Broadcast(PBT_APMSUSPEND);
    CHECK(Events.Calls == 1 && Events.Last == PBT_APMSUSPEND);
    CHECK(pOff(Handle));
    CHECK(!pOff(Handle) && GetLastError() == ERROR_INVALID_HANDLE);

    // A message-only window. This is what Chromium has.
    printf("       message-only window\n");
    Thread = StartTarget(&Target, HWND_MESSAGE, 0);
    Handle = pOn(Target.Window, DEVICE_NOTIFY_WINDOW_HANDLE);
    CHECK(Handle != NULL && Handle != (HPOWERNOTIFY) 1);
    g_Messages = 0;
    Broadcast(PBT_APMSUSPEND);
    CHECK(g_Messages == 1 && g_LastMessage == PBT_APMSUSPEND);
    Broadcast(PBT_APMRESUMEAUTOMATIC);
    Broadcast(PBT_APMRESUMESUSPEND);
    CHECK(g_Messages == 3 && g_LastMessage == PBT_APMRESUMESUSPEND);
    Broadcast(PBT_APMPOWERSTATUSCHANGE);
    CHECK(g_Messages == 3);

    // A busy window delays the event, but not for longer than 1.5 seconds.
    Target.Busy = 4000;
    PostMessageW(Target.Window, WM_APP, 0, 0);
    Sleep(200);
    Time = GetTickCount();
    Broadcast(PBT_APMSUSPEND);
    Time = GetTickCount() - Time;
    printf("       busy window: %lu ms\n", Time);
    CHECK(Time >= 1000 && Time < 3500);
    // Unregistering doesn't wait for the busy window.
    Time = GetTickCount();
    CHECK(pOff(Handle));
    Time = GetTickCount() - Time;
    CHECK(Time < 1000);
    SendMessageW(Target.Window, WM_NULL, 0, 0);

    // Unregister while the window handles the event.
    g_WindowHandle = pOn(Target.Window, DEVICE_NOTIFY_WINDOW_HANDLE);
    CHECK(g_WindowHandle != NULL);
    g_Messages = 0;
    g_OffInWindowResult = FALSE;
    g_OffInWindow = pOff;
    Time = GetTickCount();
    Broadcast(PBT_APMSUSPEND);
    Time = GetTickCount() - Time;
    CHECK(g_Messages == 1 && g_OffInWindowResult && Time < 1000);
    for (i = 0; i < 100 && CountHidden(); ++i) Sleep(20);
    Broadcast(PBT_APMRESUMESUSPEND);
    CHECK(g_Messages == 1);

    // The window goes away first.
    Handle = pOn(Target.Window, DEVICE_NOTIFY_WINDOW_HANDLE);
    StopTarget(&Target, Thread);
    CHECK(!IsWindow(Target.Window));
    Broadcast(PBT_APMSUSPEND);
    CHECK(g_Messages == 1);
    CHECK(pOff(Handle));

    // Windows itself sends broadcasts to top-level windows, so we must not.
    printf("       top-level window\n");
    Thread = StartTarget(&Target, NULL, WS_POPUP);
    Handle = pOn(Target.Window, DEVICE_NOTIFY_WINDOW_HANDLE);
    CHECK(Handle != NULL);
    g_Messages = 0;
    Broadcast(PBT_APMSUSPEND);
    CHECK(g_Messages == 0);
    CHECK(pOff(Handle));
    StopTarget(&Target, Thread);

    for (i = 0; i < 100 && CountHidden(); ++i) Sleep(20);
    CHECK(CountHidden() == 0);
}

///////////////////////////////////////////////////////////////////////////////
// DPI functions
//
// This program exports functions with the names of shcore and user32 functions.
// KxUser used to call them, because shcore.dll doesn't exist in Windows 7.

static volatile LONG g_Wrong;

#ifdef _M_IX86
// Without this, the names would be exported with a decoration.
#pragma comment(linker, "/EXPORT:GetDpiForMonitor=_GetDpiForMonitor@16")
#pragma comment(linker, "/EXPORT:GetProcessDpiAwareness=_GetProcessDpiAwareness@8")
#pragma comment(linker, "/EXPORT:GetScaleFactorForDevice=_GetScaleFactorForDevice@4")
#pragma comment(linker, "/EXPORT:GetScaleFactorForMonitor=_GetScaleFactorForMonitor@8")
#endif

__declspec(dllexport) HRESULT WINAPI GetDpiForMonitor(HMONITOR m, int t, UINT *x, UINT *y) { ++g_Wrong; *x = *y = 1; return S_OK; }
__declspec(dllexport) HRESULT WINAPI GetProcessDpiAwareness(HANDLE p, int *a) { ++g_Wrong; *a = 99; return S_OK; }
__declspec(dllexport) int WINAPI GetScaleFactorForDevice(int d) { ++g_Wrong; return 999; }
__declspec(dllexport) HRESULT WINAPI GetScaleFactorForMonitor(HMONITOR m, int *s) { ++g_Wrong; *s = 999; return S_OK; }

static void TestDpi(HMODULE Kx)
{
    HRESULT (WINAPI *pMonitor)(HMONITOR, int, UINT *, UINT *) = Get(Kx, "GetDpiForMonitor");
    HRESULT (WINAPI *pAwareness)(HANDLE, int *) = Get(Kx, "GetProcessDpiAwareness");
    int (WINAPI *pDevice)(int) = Get(Kx, "GetScaleFactorForDevice");
    HRESULT (WINAPI *pFactor)(HMONITOR, int *) = Get(Kx, "GetScaleFactorForMonitor");
    UINT (WINAPI *pSystem)(void) = Get(Kx, "GetDpiForSystem");
    UINT (WINAPI *pWindow)(HWND) = Get(Kx, "GetDpiForWindow");
    int (WINAPI *pMetrics)(int, UINT) = Get(Kx, "GetSystemMetricsForDpi");
    BOOL (WINAPI *pMouse)(void) = Get(Kx, "IsMouseInPointerEnabled");
    POINT Origin = {0, 0};
    HMONITOR Monitor = MonitorFromPoint(Origin, MONITOR_DEFAULTTOPRIMARY);
    HDC Screen = GetDC(NULL);
    int Real = GetDeviceCaps(Screen, LOGPIXELSX), Awareness, Aware, Factor, Pass, i;
    UINT X, Y, Dpi;
    LARGE_INTEGER Begin, End, Frequency;

    ReleaseDC(NULL, Screen);
    if (!pMonitor || !pAwareness || !pDevice || !pFactor || !pSystem || !pWindow || !pMetrics || !pMouse) return;

    // This program has no manifest. Up to 125 % (120 DPI), Windows 7 usually treats
    // such programs as DPI aware too, so ask Windows what to expect.
    for (Pass = 0; Pass < 2; ++Pass) {
        if (Pass) CHECK(SetProcessDPIAware());
        Aware = IsProcessDPIAware() != FALSE;
        Dpi = Aware ? (UINT) Real : 96;
        printf("       DPI aware: %d, expected DPI %u\n", Aware, Dpi);
        X = Y = 0;
        CHECK(pMonitor(Monitor, 0, &X, &Y) == S_OK && X == Dpi && Y == Dpi);
        Awareness = -1;
        CHECK(pAwareness(NULL, &Awareness) == S_OK && Awareness == Aware);
        CHECK(pSystem() == Dpi);
        CHECK(pWindow(GetDesktopWindow()) == Dpi);
        CHECK(pMetrics(SM_CXSCREEN, Dpi) == GetSystemMetrics(SM_CXSCREEN));
        CHECK(pMetrics(SM_CYCAPTION, Dpi) == GetSystemMetrics(SM_CYCAPTION));
        CHECK(pMetrics(SM_CYCAPTION, 2 * Dpi) == 2 * GetSystemMetrics(SM_CYCAPTION));
    }
    CHECK(pWindow((HWND) (ULONG_PTR) 0x12345678) == 0);
    CHECK(pMonitor(NULL, 0, &X, &Y) == E_INVALIDARG);
    CHECK(pMonitor(Monitor, 3, &X, &Y) == E_INVALIDARG);
    CHECK(pMonitor(Monitor, 0, NULL, &Y) == E_INVALIDARG);
    Factor = 0;
    CHECK(pFactor(Monitor, &Factor) == S_OK && Factor == Real * 100 / 96);
    CHECK(pDevice(0) == Real * 100 / 96);
    CHECK(pMouse() == FALSE);
    CHECK(g_Wrong == 0);

    QueryPerformanceFrequency(&Frequency);
    QueryPerformanceCounter(&Begin);
    for (i = 0; i < 10000; ++i) pMonitor(Monitor, 0, &X, &Y);
    QueryPerformanceCounter(&End);
    printf("       10000 calls of GetDpiForMonitor: %ld ms\n", (LONG) ((End.QuadPart - Begin.QuadPart) * 1000 / Frequency.QuadPart));
    CHECK(X == (UINT) Real && g_Wrong == 0);
}

///////////////////////////////////////////////////////////////////////////////
// Fiber and thread local storage, shadow stacks

typedef struct { PVOID (WINAPI *Fls)(ULONG); PVOID (WINAPI *Tls)(ULONG); DWORD FlsIndex, TlsIndex; LONG Good; } STORAGE;

static DWORD WINAPI StorageThread(void *Parameter)
{
    STORAGE *Storage = (STORAGE *) Parameter;
    void *Mine = (void *) (ULONG_PTR) GetCurrentThreadId();
    int i;
    if (Storage->Fls(Storage->FlsIndex) != NULL || Storage->Tls(Storage->TlsIndex) != NULL) return 1;
    FlsSetValue(Storage->FlsIndex, Mine);
    TlsSetValue(Storage->TlsIndex, Mine);
    for (i = 0; i < 100000; ++i)
        if (Storage->Fls(Storage->FlsIndex) != Mine || Storage->Tls(Storage->TlsIndex) != Mine) return 1;
    InterlockedIncrement(&Storage->Good);
    return 0;
}

static void TestStorage(HMODULE Kx)
{
    STORAGE Storage = {0};
    HANDLE Threads[4];
    int i;

    Storage.Fls = Get(Kx, "FlsGetValue2");
    Storage.Tls = Get(Kx, "TlsGetValue2");
    if (!Storage.Fls || !Storage.Tls) return;
    Storage.FlsIndex = FlsAlloc(NULL);
    Storage.TlsIndex = TlsAlloc();

    SetLastError(1234);
    CHECK(Storage.Fls(Storage.FlsIndex) == NULL && GetLastError() == 1234);
    CHECK(Storage.Tls(Storage.TlsIndex) == NULL && GetLastError() == 1234);
    FlsSetValue(Storage.FlsIndex, (void *) 0x55);
    TlsSetValue(Storage.TlsIndex, (void *) 0x66);
    SetLastError(1234);
    CHECK(Storage.Fls(Storage.FlsIndex) == (void *) 0x55 && GetLastError() == 1234);
    CHECK(Storage.Tls(Storage.TlsIndex) == (void *) 0x66 && GetLastError() == 1234);
    CHECK(Storage.Fls(0x7fffffff) == NULL && GetLastError() == 1234);
    CHECK(Storage.Fls(FLS_OUT_OF_INDEXES) == NULL && GetLastError() == 1234);
    CHECK(Storage.Tls(0x7fffffff) == NULL && GetLastError() == 1234);

    for (i = 0; i < 4; ++i) Threads[i] = CreateThread(NULL, 0, StorageThread, &Storage, 0, NULL);
    WaitForMultipleObjects(4, Threads, TRUE, INFINITE);
    CHECK(Storage.Good == 4);
    FlsFree(Storage.FlsIndex);
    TlsFree(Storage.TlsIndex);
}

static void TestCet(HMODULE Kx)
{
    BOOL (WINAPI *pCet)(DWORD) = Get(Kx, "IsUserCetAvailableInEnvironment");
    if (!pCet) return;
    CHECK(pCet(0) == FALSE);        // USER_CET_ENVIRONMENT_WIN32_PROCESS
    CHECK(pCet(2) == FALSE);        // USER_CET_ENVIRONMENT_SGX2_ENCLAVE
    CHECK(pCet(0xffffffff) == FALSE);
}

///////////////////////////////////////////////////////////////////////////////
// Media Foundation

typedef HRESULT (WINAPI *PFN_ENUMEX)(GUID, UINT32, const MFT_REGISTER_TYPE_INFO *, const MFT_REGISTER_TYPE_INFO *, IMFActivate ***, UINT32 *);
typedef HRESULT (WINAPI *PFN_ENUM2)(GUID, UINT32, const MFT_REGISTER_TYPE_INFO *, const MFT_REGISTER_TYPE_INFO *, IMFAttributes *, IMFActivate ***, UINT32 *);

static const GUID AdapterLuid = {0x1D39518C, 0xE220, 0x4DA8, {0xA0, 0x7F, 0xBA, 0x17, 0x25, 0x52, 0xD6, 0xB1}};
static const GUID NoCategory = {0x11111111, 0x2222, 0x3333, {1, 2, 3, 4, 5, 6, 7, 8}};
static const GUID ClassId = {0x6821c42b, 0x65a4, 0x4e82, {0x99, 0xbc, 0x9a, 0x88, 0x20, 0x5e, 0xcd, 0x0c}}; // MFT_TRANSFORM_CLSID_Attribute

static void Release(IMFActivate **List, UINT32 Count)
{
    UINT32 i;
    for (i = 0; i < Count; ++i) IMFActivate_Release(List[i]);
    CoTaskMemFree(List);
}

static BOOL SameList(PFN_ENUM2 pEnum2, PFN_ENUMEX pEnumEx, GUID Category, UINT32 Flags2, UINT32 FlagsEx, IMFAttributes *Attributes, UINT32 *Total)
{
    IMFActivate **A = NULL, **B = NULL;
    UINT32 CountA = 99, CountB = 99, i;
    GUID IdA, IdB;
    HRESULT ResultA = pEnum2(Category, Flags2, NULL, NULL, Attributes, &A, &CountA);
    HRESULT ResultB = pEnumEx(Category, FlagsEx, NULL, NULL, &B, &CountB);
    BOOL Same = ResultA == ResultB && CountA == CountB;
    printf("       MFTEnum2: 0x%08lx, %u found; MFTEnumEx: 0x%08lx, %u found\n", ResultA, CountA, ResultB, CountB);
    if (FAILED(ResultA) || FAILED(ResultB)) return Same;
    for (i = 0; Same && i < CountA; ++i) {
        if (FAILED(IMFActivate_GetGUID(A[i], &ClassId, &IdA)) || FAILED(IMFActivate_GetGUID(B[i], &ClassId, &IdB)) || memcmp(&IdA, &IdB, sizeof(GUID))) Same = FALSE;
    }
    *Total = CountA;
    Release(A, CountA);
    Release(B, CountB);
    return Same;
}

static void TestEnum(HMODULE Kx)
{
    PFN_ENUM2 pEnum2 = (PFN_ENUM2) Get(Kx, "MFTEnum2");
    PFN_ENUMEX pEnumEx = (PFN_ENUMEX) GetProcAddress(LoadLibraryW(L"mfplat.dll"), "MFTEnumEx");
    IMFAttributes *Attributes = NULL, *Empty = NULL;
    IMFActivate **List;
    LUID Luid = {1, 0};
    UINT32 Count;

    if (!pEnum2) return;
    if (!pEnumEx) { SKIP("this computer has no Media Foundation"); return; }
    CHECK(MFStartup(MF_VERSION, MFSTARTUP_FULL) == S_OK);
    CHECK(MFCreateAttributes(&Empty, 1) == S_OK && MFCreateAttributes(&Attributes, 1) == S_OK);

    Count = 0;
    CHECK(SameList(pEnum2, pEnumEx, MFT_CATEGORY_VIDEO_DECODER, MFT_ENUM_FLAG_ALL, MFT_ENUM_FLAG_ALL, NULL, &Count) && Count > 0);
    CHECK(SameList(pEnum2, pEnumEx, MFT_CATEGORY_VIDEO_DECODER, 0, 0, NULL, &Count) && Count > 0);
    CHECK(SameList(pEnum2, pEnumEx, MFT_CATEGORY_AUDIO_DECODER, MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_SORTANDFILTER, MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_SORTANDFILTER, NULL, &Count) && Count > 0);
    CHECK(SameList(pEnum2, pEnumEx, MFT_CATEGORY_VIDEO_ENCODER, MFT_ENUM_FLAG_HARDWARE, MFT_ENUM_FLAG_HARDWARE, Empty, &Count));

    // No match
    List = (IMFActivate **) 1; Count = 99;
    CHECK(pEnum2(NoCategory, MFT_ENUM_FLAG_ALL, NULL, NULL, NULL, &List, &Count) == S_OK && Count == 0);
    if (List != (IMFActivate **) 1) CoTaskMemFree(List);

    // One adapter
    CHECK(IMFAttributes_SetBlob(Attributes, &AdapterLuid, (const UINT8 *) &Luid, sizeof(Luid)) == S_OK);
    List = (IMFActivate **) 1; Count = 99;
    CHECK(pEnum2(MFT_CATEGORY_VIDEO_DECODER, MFT_ENUM_FLAG_SYNCMFT, NULL, NULL, Attributes, &List, &Count) == E_INVALIDARG && Count == 0 && List == NULL);
    List = (IMFActivate **) 1; Count = 99;
    CHECK(pEnum2(MFT_CATEGORY_VIDEO_DECODER, MFT_ENUM_FLAG_HARDWARE, NULL, NULL, Attributes, &List, &Count) == S_OK && Count == 0 && List == NULL);
    CHECK(SameList(pEnum2, pEnumEx, MFT_CATEGORY_VIDEO_DECODER, MFT_ENUM_FLAG_ALL, MFT_ENUM_FLAG_ALL & ~MFT_ENUM_FLAG_HARDWARE, Attributes, &Count) && Count > 0);

    CHECK(pEnum2(MFT_CATEGORY_VIDEO_DECODER, 0, NULL, NULL, NULL, NULL, &Count) == E_POINTER);
    CHECK(pEnum2(MFT_CATEGORY_VIDEO_DECODER, 0, NULL, NULL, NULL, &List, NULL) == E_POINTER);
    IMFAttributes_Release(Attributes);
    IMFAttributes_Release(Empty);
    MFShutdown();
}

int wmain(int argc, WCHAR **argv)
{
    HMODULE Base, User, Mi, Dx;

    // A crash must end the test, not open a window.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) { printf("usage: skydive-api-test <Kx DLL directory>\n"); return 2; }
    CoInitializeEx(NULL, COINIT_MULTITHREADED);

    Base = Load(argv[1], L"KxBase.dll");
    User = Load(argv[1], L"KxUser.dll");
    Mi = Load(argv[1], L"KxMi.dll");
    Dx = Load(argv[1], L"KxDx.dll");
    if (!Base || !User || !Mi || !Dx) return 1;

    TestDpi(User);
    TestStorage(Base);
    TestCet(Base);
    {
        PFN_ON pOn = (PFN_ON) Get(Mi, "PowerRegisterSuspendResumeNotification");
        PFN_OFF pOff = (PFN_OFF) Get(Mi, "PowerUnregisterSuspendResumeNotification");
        if (pOn && pOff) TestSuspendCallback(pOn, pOff);
    }
    {
        PFN_USER_ON pOn = (PFN_USER_ON) Get(User, "RegisterSuspendResumeNotification");
        PFN_USER_OFF pOff = (PFN_USER_OFF) Get(User, "UnregisterSuspendResumeNotification");
        if (pOn && pOff) TestSuspendWindow(pOn, pOff);
    }
    TestEnum(Dx);

    printf("\n%d passed, %d failed, %d skipped\n", g_Pass, g_Fail, g_Skip);
    return g_Fail != 0;
}

#endif
