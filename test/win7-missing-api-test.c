// Tests for the functions described in
// docx\ (design document of 2026-12-24 about 13 missing functions)
//
// Usage: win7-missing-api-test.exe <directory with the freshly built Kx DLLs>
// Build and run with test\win7-missing-api-build.cmd (x64 and Win32).

#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <winioctl.h>
#include <stdio.h>

static int g_Pass, g_Fail, g_Skip;

#define CHECK(x) do { \
    if (x) { ++g_Pass; printf("[PASS] %s\n", #x); } \
    else { DWORD e_ = GetLastError(); ++g_Fail; printf("[FAIL] line %d: %s (last error %lu)\n", __LINE__, #x, e_); } \
    } while (0)
#define SKIP(why) do { ++g_Skip; printf("[SKIP] %s\n", why); } while (0)

#define CHILD_TITLE L"VxKexMissingApiTestChildDialog"

typedef struct {
    ULONGLONG ActualTotal, ActualAvailable, ActualPoolUnavailable;
    ULONGLONG CallerTotal, CallerAvailable, CallerPoolUnavailable;
    ULONGLONG Used, TotalReserved, VolumeStorageReserve, AvailableCommitted, PoolAvailable;
    DWORD SectorsPerUnit, BytesPerSector;
} DISK_INFO;

typedef BOOL (WINAPI *PFN_VHD)(PBOOL);
typedef HRESULT (WINAPI *PFN_DISKW)(PCWSTR, DISK_INFO *);
typedef HRESULT (WINAPI *PFN_DISKA)(PCSTR, DISK_INFO *);
typedef BOOL (WINAPI *PFN_CAP)(HANDLE, PSID, PBOOL);
typedef int (WINAPI *PFN_SETHOST)(int);
typedef int (WINAPI *PFN_GETHOST)(void);
typedef int (WINAPI *PFN_WNDHOST)(HWND);
typedef BOOL (WINAPI *PFN_SETDLG)(HWND, int, int);
typedef int (WINAPI *PFN_GETDLG)(HWND);
typedef BOOL (WINAPI *PFN_INHERIT)(HWND, HWND);
typedef HMONITOR (WINAPI *PFN_MONITOR)(HWND, DWORD);

static PFN_SETHOST pSetHost;
static PFN_GETHOST pGetHost;
static PFN_WNDHOST pWndHost;
static int g_NcCreateValue, g_CreateValue, g_DialogValue;

///////////////////////////////////////////////////////////////////////////////
// kernel32

static void TestVhd(HMODULE KxBase)
{
    PFN_VHD pVhd = (PFN_VHD) GetProcAddress(KxBase, "IsNativeVhdBoot");
    BOOL Value = 12345;

    printf("\n--- IsNativeVhdBoot ---\n");
    CHECK(pVhd != NULL);
    if (!pVhd) return;
    CHECK(pVhd(&Value) == TRUE);
    CHECK(Value == TRUE || Value == FALSE);
    printf("       booted from VHD: %d\n", Value);
    {
        // Independent answer: is the Windows volume stored in a VHD?
        typedef DWORD (WINAPI *PFN_DEP)(HANDLE, ULONG, ULONG, PVOID, PULONG);
        PFN_DEP pDep = (PFN_DEP) GetProcAddress(LoadLibraryW(L"virtdisk.dll"), "GetStorageDependencyInformation");
        ULONGLONG Buffer[32] = {1};
        ULONG Used = 0;
        DWORD Error;
        WCHAR Root[MAX_PATH];
        HANDLE Volume;
        GetWindowsDirectoryW(Root, MAX_PATH);
        Root[3] = 0;
        Volume = CreateFileW(Root, FILE_READ_ATTRIBUTES, 7, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
        Error = pDep ? pDep(Volume, 1, sizeof(Buffer), Buffer, &Used) : ERROR_PROC_NOT_FOUND;
        CloseHandle(Volume);
        printf("       virtdisk says 0x%08lx\n", Error);
        CHECK((Error == 0xC03A0015 && !Value) || ((Error == 0 || Error == ERROR_INSUFFICIENT_BUFFER) && Value));
        if (!Value) SKIP("the TRUE result needs a machine booted from a VHD");
    }
    SetLastError(0);
    CHECK(pVhd(NULL) == FALSE && GetLastError() == ERROR_INVALID_PARAMETER);
}

static BOOL Near(ULONGLONG a, ULONGLONG b)
{
    // Free space may change while the test is running.
    ULONGLONG d = a > b ? a - b : b - a;
    return d < 256ull * 1024 * 1024;
}

static void TestDisk(HMODULE KxBase)
{
    PFN_DISKW pW = (PFN_DISKW) GetProcAddress(KxBase, "GetDiskSpaceInformationW");
    PFN_DISKA pA = (PFN_DISKA) GetProcAddress(KxBase, "GetDiskSpaceInformationA");
    DISK_INFO Info, InfoA;
    ULARGE_INTEGER CallerFree, Total, Free;
    WCHAR Drives[256], Windows[MAX_PATH], Root[4], Guid[64], OldDir[MAX_PATH];
    int Substituted = 0;
    PWSTR Drive;
    HRESULT hr;
    ULONGLONG Unit;

    printf("\n--- GetDiskSpaceInformation ---\n");
    CHECK(sizeof(DISK_INFO) == 96);
    CHECK(pW != NULL && pA != NULL);
    if (!pW || !pA) return;

    GetWindowsDirectoryW(Windows, MAX_PATH);
    lstrcpynW(Root, Windows, 4);
    GetLogicalDriveStringsW(256, Drives);

    for (Drive = Drives; *Drive; Drive += lstrlenW(Drive) + 1) {
        WCHAR Fs[32] = L"?";
        UINT Type = GetDriveTypeW(Drive);
        WCHAR Device[3], Target[MAX_PATH] = L"";
        if (!GetDiskFreeSpaceExW(Drive, &CallerFree, &Total, &Free)) {
            // For example a CD drive without a disc.
            HRESULT Expected = HRESULT_FROM_WIN32(GetLastError());
            hr = pW(Drive, &Info);
            printf("       %ls type %u not available: 0x%08lx\n", Drive, Type, hr);
            CHECK(hr == Expected);
            continue;
        }
        // A drive letter created by SUBST is the root of a volume as well.
        lstrcpynW(Device, Drive, 3);
        QueryDosDeviceW(Device, Target, MAX_PATH);
        if (!memcmp(Target, L"\\??\\", 8)) ++Substituted;
        GetVolumeInformationW(Drive, NULL, 0, NULL, NULL, NULL, Fs, 32);
        memset(&Info, 0xCC, sizeof(Info));
        hr = pW(Drive, &Info);
        Unit = (ULONGLONG) Info.SectorsPerUnit * Info.BytesPerSector;
        printf("       %ls type %u fs %ls hr 0x%08lx total %I64u avail %I64u used %I64u reserved %I64u unit %I64u\n",
            Drive, Type, Fs, hr, Info.ActualTotal, Info.ActualAvailable, Info.Used, Info.TotalReserved, Unit);
        CHECK(hr == S_OK);
        if (hr != S_OK) continue;
        CHECK(Info.CallerTotal * Unit == Total.QuadPart);
        CHECK(Near(Info.CallerAvailable * Unit, CallerFree.QuadPart));
        CHECK(Near(Info.ActualAvailable * Unit, Free.QuadPart));
        CHECK(Info.ActualTotal >= Info.CallerTotal);
        // NTFS keeps some free clusters reserved. They are neither used nor available.
        CHECK(Near((Info.Used + Info.ActualAvailable + Info.TotalReserved) * Unit, Info.ActualTotal * Unit));
        CHECK(Info.ActualPoolUnavailable == 0 && Info.CallerPoolUnavailable == 0 &&
              Info.VolumeStorageReserve == 0 && Info.AvailableCommitted == 0 && Info.PoolAvailable == 0);
    }

    if (!Substituted) SKIP("no SUBST drive (create one with subst.exe before running the test)");

    // The root can also be named by volume GUID, and NULL means the current drive.
    CHECK(pW(Root, &Info) == S_OK);
    if (GetVolumeNameForVolumeMountPointW(Root, Guid, 64)) {
        CHECK(pW(Guid, &InfoA) == S_OK && InfoA.ActualTotal == Info.ActualTotal);
    }
    GetCurrentDirectoryW(MAX_PATH, OldDir);
    SetCurrentDirectoryW(Windows);
    CHECK(pW(NULL, &InfoA) == S_OK && InfoA.ActualTotal == Info.ActualTotal);
    CHECK(pA(NULL, &InfoA) == S_OK && InfoA.ActualTotal == Info.ActualTotal);
    CHECK(pW(L"\\", &InfoA) == S_OK && InfoA.ActualTotal == Info.ActualTotal);
    SetCurrentDirectoryW(OldDir);
    {
        CHAR RootA[4];
        WideCharToMultiByte(CP_ACP, 0, Root, -1, RootA, 4, NULL, NULL);
        CHECK(pA(RootA, &InfoA) == S_OK && InfoA.ActualTotal == Info.ActualTotal);
    }

    // Failures.
    CHECK(pW(Windows, &Info) == HRESULT_FROM_WIN32(ERROR_DIR_NOT_ROOT) && GetLastError() == ERROR_DIR_NOT_ROOT);
    CHECK(FAILED(pW(L"", &Info)));
    CHECK(FAILED(pW(L"C:\\no-such-directory\\", &Info)));
    CHECK(pW(Root, NULL) == HRESULT_FROM_WIN32(ERROR_INVALID_PARAMETER));
    {
        WCHAR Missing[4] = L"?:\\";
        DWORD Mask = GetLogicalDrives();
        int i;
        for (i = 25; i > 2; --i) if (!(Mask & (1u << i))) break;
        Missing[0] = (WCHAR) (L'A' + i);
        hr = pW(Missing, &Info);
        printf("       missing drive: 0x%08lx\n", hr);
        CHECK(FAILED(hr));
    }
}

static void TestCapability(HMODULE KxBase)
{
    PFN_CAP pCap = (PFN_CAP) GetProcAddress(KxBase, "CheckTokenCapability");
    SID_IDENTIFIER_AUTHORITY AppAuthority = {0, 0, 0, 0, 0, 15};
    SID_IDENTIFIER_AUTHORITY WorldAuthority = SECURITY_WORLD_SID_AUTHORITY;
    PSID Capability = NULL, World = NULL;
    BYTE BadSid[SECURITY_MAX_SID_SIZE];
    HANDLE Primary = NULL, Impersonation = NULL;
    BOOL Value;

    printf("\n--- CheckTokenCapability ---\n");
    CHECK(pCap != NULL);
    if (!pCap) return;

    AllocateAndInitializeSid(&AppAuthority, 2, 3, 1, 0, 0, 0, 0, 0, 0, &Capability);
    AllocateAndInitializeSid(&WorldAuthority, 1, 0, 0, 0, 0, 0, 0, 0, 0, &World);
    OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE, &Primary);
    DuplicateToken(Primary, SecurityIdentification, &Impersonation);

    Value = TRUE;
    CHECK(pCap(NULL, Capability, &Value) && Value == FALSE);
    Value = TRUE;
    CHECK(pCap(Impersonation, Capability, &Value) && Value == FALSE);
    // A SID that is present in the token shows that a real access check is made.
    Value = FALSE;
    CHECK(pCap(Impersonation, World, &Value) && Value == TRUE);
    SetLastError(0);
    CHECK(!pCap(Primary, Capability, &Value) && GetLastError() == ERROR_NO_IMPERSONATION_TOKEN);
    SetLastError(0);
    CHECK(!pCap(NULL, NULL, &Value) && GetLastError() == ERROR_INVALID_SID);
    memset(BadSid, 0xFF, sizeof(BadSid));
    SetLastError(0);
    CHECK(!pCap(NULL, BadSid, &Value) && GetLastError() == ERROR_INVALID_SID);
    SetLastError(0);
    CHECK(!pCap(NULL, Capability, NULL) && GetLastError() == ERROR_INVALID_PARAMETER);
    SetLastError(0);
    CHECK(!pCap((HANDLE) 0x7FFFFFF0, Capability, &Value) && GetLastError() == ERROR_INVALID_HANDLE);

    CloseHandle(Impersonation);
    CloseHandle(Primary);
    FreeSid(Capability);
    FreeSid(World);
}

///////////////////////////////////////////////////////////////////////////////
// user32

static LRESULT CALLBACK TestWndProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
{
    if (pWndHost && Message == WM_NCCREATE) g_NcCreateValue = pWndHost(Window);
    if (pWndHost && Message == WM_CREATE) g_CreateValue = pWndHost(Window);
    return DefWindowProcW(Window, Message, WParam, LParam);
}

static INT_PTR CALLBACK TestDlgProc(HWND Dialog, UINT Message, WPARAM WParam, LPARAM LParam)
{
    if (Message == WM_INITDIALOG) {
        if (pWndHost) g_DialogValue = pWndHost(Dialog);
        if (LParam) EndDialog(Dialog, 77);
        return TRUE;
    }
    return FALSE;
}

typedef struct { DLGTEMPLATE t; WORD menu, cls, title; } DIALOG_TEMPLATE;

static HWND MakeDialog(void)
{
    DIALOG_TEMPLATE Template = {{WS_POPUP | WS_CAPTION, 0, 0, 0, 0, 50, 50}, 0, 0, 0};
    return CreateDialogIndirectParamW(GetModuleHandleW(NULL), &Template.t, NULL, TestDlgProc, 0);
}

static HWND MakeWindow(PCWSTR Class, int x)
{
    return CreateWindowExW(0, Class, L"", WS_POPUP, x, 10, 50, 50, NULL, NULL, GetModuleHandleW(NULL), NULL);
}

static DWORD WINAPI OtherThread(PVOID Parameter)
{
    HWND Window;
    int *Result = (int *) Parameter;
    Result[0] = pGetHost();
    Window = MakeWindow(L"VxKexTestClass", 10);
    Result[1] = pWndHost(Window);
    DestroyWindow(Window);
    return 0;
}

static void TestHosting(HMODULE KxUser)
{
    HWND Before, Mixed, After;
    HANDLE Thread;
    DWORD ThreadId;
    int Other[2] = {-9, -9};
    int i;
    BOOL Ok;
    DIALOG_TEMPLATE Template = {{WS_POPUP | WS_CAPTION, 0, 0, 0, 0, 50, 50}, 0, 0, 0};

    printf("\n--- DPI hosting behavior ---\n");
    pSetHost = (PFN_SETHOST) GetProcAddress(KxUser, "SetThreadDpiHostingBehavior");
    pGetHost = (PFN_GETHOST) GetProcAddress(KxUser, "GetThreadDpiHostingBehavior");
    pWndHost = (PFN_WNDHOST) GetProcAddress(KxUser, "GetWindowDpiHostingBehavior");
    CHECK(pSetHost && pGetHost && pWndHost);
    if (!pSetHost || !pGetHost || !pWndHost) { pWndHost = NULL; return; }

    CHECK(pGetHost() == 0);
    Before = MakeWindow(L"VxKexTestClass", 10);
    CHECK(Before && pWndHost(Before) == 0);
    SetLastError(0);
    CHECK(pSetHost(2) == -1 && GetLastError() == ERROR_INVALID_PARAMETER);
    CHECK(pSetHost(-1) == -1 && pGetHost() == 0);

    CHECK(pSetHost(1) == 0);
    CHECK(pGetHost() == 1);
    CHECK(pSetHost(1) == 1);
    g_NcCreateValue = g_CreateValue = g_DialogValue = -9;
    Mixed = MakeWindow(L"VxKexTestClass", 10);
    CHECK(Mixed != NULL);
    CHECK(g_NcCreateValue == 1);
    CHECK(g_CreateValue == 1);
    CHECK(pWndHost(Mixed) == 1);
    CHECK(pWndHost(Before) == 0);

    // Window created by user32 itself.
    CHECK(DialogBoxIndirectParamW(GetModuleHandleW(NULL), &Template.t, NULL, TestDlgProc, 1) == 77);
    CHECK(g_DialogValue == 1);

    // Other threads are not affected.
    Thread = CreateThread(NULL, 0, OtherThread, Other, 0, &ThreadId);
    while (MsgWaitForMultipleObjects(1, &Thread, FALSE, 10000, QS_ALLINPUT) == WAIT_OBJECT_0 + 1) {
        MSG Msg;
        while (PeekMessageW(&Msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&Msg);
    }
    CloseHandle(Thread);
    CHECK(Other[0] == 0 && Other[1] == 0);

    CHECK(pSetHost(0) == 1);
    CHECK(pGetHost() == 0);
    CHECK(pWndHost(Mixed) == 1);
    After = MakeWindow(L"VxKexTestClass", 10);
    CHECK(pWndHost(After) == 0);

    for (i = 0, Ok = TRUE; i < 2000; ++i) Ok = Ok && pSetHost(1) == 0 && pSetHost(0) == 1;
    CHECK(Ok && "2000 switches");

    DestroyWindow(Before);
    DestroyWindow(After);
    DestroyWindow(Mixed);
    SetLastError(0);
    CHECK(pWndHost(Mixed) == -1 && GetLastError() == ERROR_INVALID_WINDOW_HANDLE);
    CHECK(pWndHost(NULL) == -1);
}

static HWND StartChild(PROCESS_INFORMATION *Process)
{
    WCHAR Command[MAX_PATH + 32], Exe[MAX_PATH];
    STARTUPINFOW Startup = {sizeof(Startup)};
    HWND Window = NULL;
    int i;

    GetModuleFileNameW(NULL, Exe, MAX_PATH);
    wsprintfW(Command, L"\"%s\" --child", Exe);
    if (!CreateProcessW(NULL, Command, NULL, NULL, FALSE, 0, NULL, NULL, &Startup, Process)) return NULL;
    for (i = 0; i < 100 && !Window; ++i) {
        Sleep(50);
        Window = FindWindowW(NULL, CHILD_TITLE);
    }
    return Window;
}

static void TestDialogBehavior(HMODULE KxUser, HWND Foreign)
{
    PFN_SETDLG pSet = (PFN_SETDLG) GetProcAddress(KxUser, "SetDialogDpiChangeBehavior");
    PFN_GETDLG pGet = (PFN_GETDLG) GetProcAddress(KxUser, "GetDialogDpiChangeBehavior");
    HWND Dialog, Custom, Plain;

    printf("\n--- Dialog DPI change behavior ---\n");
    CHECK(pSet && pGet);
    if (!pSet || !pGet) return;

    Dialog = MakeDialog();
    Custom = MakeWindow(L"VxKexTestDialogClass", 10);
    Plain = MakeWindow(L"VxKexTestClass", 10);
    CHECK(Dialog && Custom && Plain);

    SetLastError(1234);
    CHECK(pGet(Dialog) == 0 && GetLastError() == ERROR_SUCCESS);
    CHECK(pSet(Dialog, 3, 7) && pGet(Dialog) == 3);
    CHECK(pSet(Dialog, 4, 4) && pGet(Dialog) == 7);
    CHECK(pSet(Dialog, 1, 0) && pGet(Dialog) == 6);
    CHECK(pSet(Dialog, 0, 7) && pGet(Dialog) == 6);
    CHECK(pSet(Dialog, 7, 0) && pGet(Dialog) == 0);
    CHECK(pSet(Custom, 2, 2) && pGet(Custom) == 2);
    SetLastError(0);
    CHECK(!pSet(Plain, 1, 1) && GetLastError() == ERROR_INVALID_HANDLE);
    SetLastError(0);
    CHECK(pGet(Plain) == 0 && GetLastError() == ERROR_INVALID_HANDLE);
    CHECK(!pSet(NULL, 1, 1));
    if (Foreign) {
        SetLastError(0);
        CHECK(!pSet(Foreign, 1, 1) && GetLastError() == ERROR_ACCESS_DENIED);
    } else {
        SKIP("no dialog in another process");
    }
    DestroyWindow(Dialog);
    SetLastError(0);
    CHECK(pGet(Dialog) == 0 && GetLastError() == ERROR_INVALID_HANDLE);
    DestroyWindow(Custom);
    DestroyWindow(Plain);
}

static void TestInherit(HMODULE KxUser, HWND Foreign)
{
    PFN_INHERIT pInherit = (PFN_INHERIT) GetProcAddress(KxUser, "InheritWindowMonitor");
    PFN_MONITOR pMonitor = (PFN_MONITOR) GetProcAddress(KxUser, "MonitorFromWindow");
    HWND On, Off, Off2;
    HMONITOR Primary;
    RECT r1, r2;

    printf("\n--- InheritWindowMonitor ---\n");
    CHECK(pInherit && pMonitor);
    if (!pInherit || !pMonitor) return;

    // A window outside of all monitors has no monitor of its own, which makes
    // the effect visible on machines with a single monitor.
    On = MakeWindow(L"VxKexTestClass", 10);
    Off = MakeWindow(L"VxKexTestClass", -30000);
    Off2 = MakeWindow(L"VxKexTestClass", -30000);
    Primary = MonitorFromWindow(On, MONITOR_DEFAULTTONULL);
    CHECK(Primary != NULL);
    CHECK(pMonitor(On, MONITOR_DEFAULTTONULL) == Primary);
    CHECK(pMonitor(Off, MONITOR_DEFAULTTONULL) == NULL);
    CHECK(pMonitor(NULL, MONITOR_DEFAULTTOPRIMARY) == MonitorFromWindow(NULL, MONITOR_DEFAULTTOPRIMARY));

    GetWindowRect(Off, &r1);
    CHECK(pInherit(Off, On));
    CHECK(pMonitor(Off, MONITOR_DEFAULTTONULL) == Primary);
    GetWindowRect(Off, &r2);
    CHECK(EqualRect(&r1, &r2));
    CHECK(pInherit(Off2, Off) && pMonitor(Off2, MONITOR_DEFAULTTONULL) == Primary);
    CHECK(pInherit(Off, NULL) && pMonitor(Off, MONITOR_DEFAULTTONULL) == NULL);
    CHECK(pMonitor(Off2, MONITOR_DEFAULTTONULL) == NULL);

    // Circular inheritance must not hang.
    CHECK(pInherit(Off, Off2) && pMonitor(Off, MONITOR_DEFAULTTONULL) == NULL);

    CHECK(pInherit(Off, On));
    DestroyWindow(On);
    CHECK(pMonitor(Off, MONITOR_DEFAULTTONULL) == NULL);
    SetLastError(0);
    CHECK(!pInherit(Off, On) && GetLastError() == ERROR_INVALID_WINDOW_HANDLE);
    SetLastError(0);
    CHECK(!pInherit(NULL, Off) && GetLastError() == ERROR_INVALID_WINDOW_HANDLE);
    if (Foreign) {
        SetLastError(0);
        CHECK(!pInherit(Foreign, Off) && GetLastError() == ERROR_ACCESS_DENIED);
    } else {
        SKIP("no window in another process");
    }
    DestroyWindow(Off);
    DestroyWindow(Off2);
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
    WNDCLASSW Class = {0};
    HMODULE KxBase, KxUser;
    PROCESS_INFORMATION Child = {0};
    HWND Foreign;

    setvbuf(stdout, NULL, _IONBF, 0);

    if (argc == 2 && !lstrcmpW(argv[1], L"--child")) {
        MSG Msg;
        HWND Dialog = MakeDialog();
        BOOL Titled = SetWindowTextW(Dialog, CHILD_TITLE);
        // Other components may use timers too, so compare the timer ID.
        UINT_PTR Timer = SetTimer(NULL, 0, 60000, NULL);
        while (GetMessageW(&Msg, NULL, 0, 0) > 0 &&
            !(Msg.message == WM_TIMER && !Msg.hwnd && Msg.wParam == Timer)) DispatchMessageW(&Msg);
        return 0;
    }

    if (argc != 2) {
        printf("usage: %ls <dll directory>\n", argv[0]);
        return 2;
    }

    SetErrorMode(SEM_FAILCRITICALERRORS);
    printf("%u-bit test\n", (unsigned) sizeof(void *) * 8);
    LoadBuilt(argv[1], L"KexDll.dll");
    KxBase = LoadBuilt(argv[1], L"KxBase.dll");
    KxUser = LoadBuilt(argv[1], L"KxUser.dll");
    if (!KxBase || !KxUser) {
        printf("[BLOCKED] could not load the freshly built DLLs\n");
        return 3;
    }

    Class.lpfnWndProc = TestWndProc;
    Class.hInstance = GetModuleHandleW(NULL);
    Class.lpszClassName = L"VxKexTestClass";
    RegisterClassW(&Class);
    Class.lpfnWndProc = DefDlgProcW;
    Class.cbWndExtra = DLGWINDOWEXTRA;
    Class.lpszClassName = L"VxKexTestDialogClass";
    RegisterClassW(&Class);

    TestVhd(KxBase);
    TestDisk(KxBase);
    TestCapability(KxBase);
    TestHosting(KxUser);
    Foreign = StartChild(&Child);
    TestDialogBehavior(KxUser, Foreign);
    TestInherit(KxUser, Foreign);
    if (Child.hProcess) {
        TerminateProcess(Child.hProcess, 0);
        CloseHandle(Child.hThread);
        CloseHandle(Child.hProcess);
    }

    printf("\n%d passed, %d failed, %d skipped\n", g_Pass, g_Fail, g_Skip);
    return g_Fail ? 1 : 0;
}
