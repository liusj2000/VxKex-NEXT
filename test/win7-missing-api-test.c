// Tests for the functions described in
// docx\ (design document of 2026-12-24 about 13 missing functions)
//
// Usage: win7-missing-api-test.exe <directory with the freshly built Kx DLLs>
// Build and run with test\win7-missing-api-build.cmd (x64 and Win32).

#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <winioctl.h>
#include <objbase.h>
#include <objidl.h>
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

//
// CreateRandomAccessStreamOnFile
//
// Interface methods are called by vtable slot, so that a wrong layout in the
// implementation is noticed instead of being shared with the test.
//

#define SLOT(o, n) ((*(void ***) (o))[n])
typedef HRESULT (STDMETHODCALLTYPE *PFN_M0)(void *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_M1P)(void *, void *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_M1Q)(void *, ULONGLONG);
typedef HRESULT (STDMETHODCALLTYPE *PFN_M2P)(void *, const void *, void *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_MQP)(void *, ULONGLONG, void *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_READ)(void *, void *, ULONG, ULONG, void *);
#define CALL0(o, n) (((PFN_M0) SLOT(o, n))(o))
#define CALL1P(o, n, a) (((PFN_M1P) SLOT(o, n))(o, a))
#define CALL1Q(o, n, a) (((PFN_M1Q) SLOT(o, n))(o, a))
#define CALLQP(o, n, a, b) (((PFN_MQP) SLOT(o, n))(o, a, b))
#define QUERY(o, iid, out) (((PFN_M2P) SLOT(o, 0))(o, iid, out))
#define ADDREF(o) ((ULONG) CALL0(o, 1))
#define RELEASE(o) ((ULONG) CALL0(o, 2))
#define READ_ASYNC(o, buf, n, op) (((PFN_READ) SLOT(o, 6))(o, buf, n, 0, op))

enum { RasGetSize = 6, RasPutSize, RasInputAt, RasOutputAt, RasGetPosition, RasSeek, RasClone, RasCanRead, RasCanWrite };
enum { OutWrite = 6, OutFlush };
enum { ProgPutProgress = 6, ProgGetProgress, ProgPutCompleted, ProgGetCompleted, ProgGetResults };
enum { OpPutCompleted = 6, OpGetCompleted, OpGetResults };
enum { InfoId = 6, InfoStatus, InfoError, InfoCancel, InfoClose };

static const GUID G_Inspectable = {0xAF86E2E0,0xB12D,0x4C6A,{0x9C,0x5A,0xD7,0xAA,0x65,0x10,0x1E,0x90}};
static const GUID G_Agile = {0x94EA2B94,0xE9CC,0x49E0,{0xC0,0xFF,0xEE,0x64,0xCA,0x8F,0x5B,0x90}};
static const GUID G_AsyncInfo = {0x00000036,0,0,{0xC0,0,0,0,0,0,0,0x46}};
static const GUID G_Closable = {0x30D5A829,0x7FA4,0x4026,{0x83,0xBB,0xD7,0x5B,0xAE,0x4E,0xA9,0x9E}};
static const GUID G_Buffer = {0x905A0FE0,0xBC53,0x11DF,{0x8C,0x49,0,0x1E,0x4F,0xC6,0x86,0xDA}};
static const GUID G_Bytes = {0x905A0FEF,0xBC53,0x11DF,{0x8C,0x49,0,0x1E,0x4F,0xC6,0x86,0xDA}};
static const GUID G_Ras = {0x905A0FE1,0xBC53,0x11DF,{0x8C,0x49,0,0x1E,0x4F,0xC6,0x86,0xDA}};
static const GUID G_Input = {0x905A0FE2,0xBC53,0x11DF,{0x8C,0x49,0,0x1E,0x4F,0xC6,0x86,0xDA}};
static const GUID G_Output = {0x905A0FE6,0xBC53,0x11DF,{0x8C,0x49,0,0x1E,0x4F,0xC6,0x86,0xDA}};
static const GUID G_OpRead = {0xD26B2819,0x897F,0x5C7D,{0x84,0xD6,0x56,0xD7,0x96,0x56,0x14,0x31}};
static const GUID G_OpWrite = {0xECCB574A,0xC684,0x5572,{0xA6,0x79,0x6B,0x08,0x42,0xCF,0xB5,0x7F}};
static const GUID G_OpFlush = {0xCDB5EFB3,0x5788,0x509D,{0x9B,0xE1,0x71,0xCC,0xB8,0xA3,0x36,0x2A}};

typedef HRESULT (WINAPI *PFN_STREAM)(PCWSTR, DWORD, REFIID, void **);
typedef PCWSTR (WINAPI *PFN_RAWSTRING)(void *, UINT32 *);
typedef HRESULT (WINAPI *PFN_DELSTRING)(void *);

#define H_EOF_LOCKED HRESULT_FROM_WIN32(ERROR_LOCK_VIOLATION)
#define H_CLOSED ((HRESULT) 0x80000013L)
#define H_METHOD_CALL ((HRESULT) 0x8000000EL)
#define H_STATE_CHANGE ((HRESULT) 0x8000000DL)
#define H_DELEGATE ((HRESULT) 0x80000018L)

static HRESULT STDMETHODCALLTYPE NotCalled(void *This) { return E_NOTIMPL; }

//
// A buffer with an optional gate: put_Length, which a read calls just before
// it finishes, waits for the gate. That keeps an operation running for as long
// as a test needs it.
//
typedef struct {
    void **Vtbl, **BytesVtbl;
    LONG Ref;
    ULONG Capacity, Length;
    BYTE *Data;
    BOOL NoBytes;
    HANDLE Gate, Reached;
} TEST_BUFFER;

static ULONG STDMETHODCALLTYPE BufAddRef(TEST_BUFFER *b) { return InterlockedIncrement(&b->Ref); }
static ULONG STDMETHODCALLTYPE BufRelease(TEST_BUFFER *b) { return InterlockedDecrement(&b->Ref); }
static HRESULT STDMETHODCALLTYPE BufQuery(TEST_BUFFER *b, REFIID iid, void **out)
{
    *out = NULL;
    if (IsEqualIID(iid, &IID_IUnknown) || IsEqualIID(iid, &G_Inspectable) || IsEqualIID(iid, &G_Buffer)) *out = &b->Vtbl;
    else if (IsEqualIID(iid, &G_Bytes) && !b->NoBytes) *out = &b->BytesVtbl;
    else return E_NOINTERFACE;
    BufAddRef(b);
    return S_OK;
}
#define FROM_BYTES(p) CONTAINING_RECORD(p, TEST_BUFFER, BytesVtbl)
static HRESULT STDMETHODCALLTYPE BytesQuery(void *p, REFIID iid, void **out) { return BufQuery(FROM_BYTES(p), iid, out); }
static ULONG STDMETHODCALLTYPE BytesAddRef(void *p) { return BufAddRef(FROM_BYTES(p)); }
static ULONG STDMETHODCALLTYPE BytesRelease(void *p) { return BufRelease(FROM_BYTES(p)); }
static HRESULT STDMETHODCALLTYPE BytesGet(void *p, BYTE **out) { *out = FROM_BYTES(p)->Data; return S_OK; }
static HRESULT STDMETHODCALLTYPE BufCapacity(TEST_BUFFER *b, ULONG *out) { *out = b->Capacity; return S_OK; }
static HRESULT STDMETHODCALLTYPE BufGetLength(TEST_BUFFER *b, ULONG *out) { *out = b->Length; return S_OK; }
static HRESULT STDMETHODCALLTYPE BufPutLength(TEST_BUFFER *b, ULONG n)
{
    if (b->Gate) { SetEvent(b->Reached); WaitForSingleObject(b->Gate, 30000); }
    if (n > b->Capacity) return E_INVALIDARG;
    b->Length = n;
    return S_OK;
}
static void *BufVtbl[] = { BufQuery, BufAddRef, BufRelease, NotCalled, NotCalled, NotCalled, BufCapacity, BufGetLength, BufPutLength };
static void *BytesVtbl[] = { BytesQuery, BytesAddRef, BytesRelease, BytesGet };

static void InitBuffer(TEST_BUFFER *b, ULONG Capacity)
{
    ZeroMemory(b, sizeof(*b));
    b->Vtbl = BufVtbl;
    b->BytesVtbl = BytesVtbl;
    b->Ref = 1;
    b->Capacity = Capacity;
    b->Data = (BYTE *) HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, Capacity + 1);
}

typedef struct {
    void **Vtbl;
    LONG Ref;
    LONG Calls;
    ULONG Last;
    BOOL Ordered;
    void *Sender;
    HANDLE Event;
} TEST_HANDLER;

static ULONG STDMETHODCALLTYPE HandlerAddRef(TEST_HANDLER *h) { return InterlockedIncrement(&h->Ref); }
static ULONG STDMETHODCALLTYPE HandlerRelease(TEST_HANDLER *h) { return InterlockedDecrement(&h->Ref); }
static HRESULT STDMETHODCALLTYPE HandlerQuery(TEST_HANDLER *h, REFIID iid, void **out)
{
    if (!IsEqualIID(iid, &IID_IUnknown) && !IsEqualIID(iid, &G_Agile)) { *out = NULL; return E_NOINTERFACE; }
    *out = h;
    HandlerAddRef(h);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE HandlerInvoke(TEST_HANDLER *h, void *Sender, ULONG Value)
{
    if (h->Calls && Value <= h->Last) h->Ordered = FALSE;
    h->Sender = Sender;
    h->Last = Value;
    InterlockedIncrement(&h->Calls);
    SetEvent(h->Event);
    return S_OK;
}
static void *HandlerVtbl[] = { HandlerQuery, HandlerAddRef, HandlerRelease, HandlerInvoke };

static void InitHandler(TEST_HANDLER *h)
{
    ZeroMemory(h, sizeof(*h));
    h->Vtbl = HandlerVtbl;
    h->Ref = 1;
    h->Ordered = TRUE;
    h->Event = CreateEventW(NULL, TRUE, FALSE, NULL);
}

// The worker drops its last references just after it has called the handler.
static BOOL RefBecomes(LONG volatile *Ref, LONG Expected)
{
    int i;
    for (i = 0; i < 300 && *Ref != Expected; ++i) Sleep(10);
    return *Ref == Expected;
}

static int AsyncState(void *Op, HRESULT *Error)
{
    void *Info;
    int Status = -1;
    if (FAILED(QUERY(Op, &G_AsyncInfo, &Info))) return -1;
    if (FAILED(CALL1P(Info, InfoStatus, &Status))) Status = -2;
    if (Error) CALL1P(Info, InfoError, Error);
    RELEASE(Info);
    return Status;
}

// Wait by means of the completion handler. Returns the final status.
static int Finish(void *Op, int PutCompletedSlot)
{
    TEST_HANDLER h;
    int Status = -10;
    InitHandler(&h);
    if (SUCCEEDED(CALL1P(Op, PutCompletedSlot, &h)) &&
        WaitForSingleObject(h.Event, 30000) == WAIT_OBJECT_0 && RefBecomes(&h.Ref, 1) &&
        h.Calls == 1 && h.Sender == Op) Status = (int) h.Last;
    CloseHandle(h.Event);
    return Status;
}

// Read and wait. Returns the number of bytes or a negative number.
static int ReadSync(void *Input, TEST_BUFFER *b, ULONG Count)
{
    void *Op = NULL, *Same = NULL;
    HRESULT hr = READ_ASYNC(Input, b, Count, &Op);
    int Status;
    if (FAILED(hr)) return -1;
    Status = Finish(Op, ProgPutCompleted);
    hr = CALL1P(Op, ProgGetResults, &Same);
    if (Same) RELEASE(Same);
    RELEASE(Op);
    if (Status != 1 || FAILED(hr) || Same != (void *) b) return -2;
    return (int) b->Length;
}

static int WriteSync(void *Output, TEST_BUFFER *b, ULONG Length)
{
    void *Op = NULL;
    ULONG Written = 0;
    HRESULT hr;
    int Status;
    b->Length = Length;
    hr = ((PFN_M2P) SLOT(Output, OutWrite))(Output, b, &Op);
    if (FAILED(hr)) return -1;
    Status = Finish(Op, ProgPutCompleted);
    hr = CALL1P(Op, ProgGetResults, &Written);
    RELEASE(Op);
    return (Status == 1 && SUCCEEDED(hr)) ? (int) Written : -2;
}

static BYTE Pattern(ULONGLONG i) { return (BYTE) (i * 31 + (i >> 8) * 7 + (i >> 16)); }
static BOOL IsPattern(const BYTE *p, ULONGLONG Offset, ULONG n)
{
    ULONG i;
    for (i = 0; i < n; ++i) if (p[i] != Pattern(Offset + i)) return FALSE;
    return TRUE;
}

static BOOL FileIsUnused(PCWSTR Path)
{
    HANDLE h = CreateFileW(Path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    CloseHandle(h);
    return TRUE;
}

// Read with ordinary Win32 functions, as an independent reference.
static BOOL ReadDirect(PCWSTR Path, ULONGLONG Offset, void *Data, ULONG n)
{
    HANDLE h = CreateFileW(Path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    LARGE_INTEGER o;
    DWORD Done = 0;
    BOOL ok;
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    o.QuadPart = Offset;
    ok = SetFilePointerEx(h, o, NULL, FILE_BEGIN) && ReadFile(h, Data, n, &Done, NULL) && Done == n;
    CloseHandle(h);
    return ok;
}

#define PATTERN_SIZE 300007
#define BIG_OFFSET (5ULL * 1024 * 1024 * 1024 + 123)

typedef struct { void *Stream; ULONG Seed; int Errors; } CLONE_THREAD;

static DWORD WINAPI CloneReader(PVOID Parameter)
{
    CLONE_THREAD *t = (CLONE_THREAD *) Parameter;
    TEST_BUFFER b;
    void *Clone = NULL, *In = NULL;
    ULONG Seed = t->Seed;
    int i;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    InitBuffer(&b, 5000);
    if (FAILED(CALL1P(t->Stream, RasClone, &Clone)) || FAILED(QUERY(Clone, &G_Input, &In))) {
        t->Errors = 1000;
        return 0;
    }
    for (i = 0; i < 100; ++i) {
        ULONG Offset;
        Seed = Seed * 1103515245 + 12345;
        Offset = (Seed >> 8) % (PATTERN_SIZE - 5000);
        if (FAILED(CALL1Q(Clone, RasSeek, Offset)) || ReadSync(In, &b, 5000) != 5000 || !IsPattern(b.Data, Offset, 5000)) ++t->Errors;
    }
    RELEASE(In);
    RELEASE(Clone);
    HeapFree(GetProcessHeap(), 0, b.Data);
    CoUninitialize();
    return 0;
}

static void TestStream(HMODULE KxCom, HMODULE KxUser)
{
    PFN_STREAM pCreate = (PFN_STREAM) GetProcAddress(KxCom, "CreateRandomAccessStreamOnFile");
    PFN_RAWSTRING pRaw = (PFN_RAWSTRING) GetProcAddress(KxCom, "WindowsGetStringRawBuffer");
    PFN_DELSTRING pDelete = (PFN_DELSTRING) GetProcAddress(KxCom, "WindowsDeleteString");
    WCHAR Dir[MAX_PATH], File[MAX_PATH], Big[MAX_PATH], Missing[MAX_PATH];
    void *s, *s2, *In, *In2, *Out, *Unk, *Unk2, *Obj, *Op, *Ops[4], *Info;
    TEST_BUFFER b, big, bufs[4];
    TEST_HANDLER done, progress, other;
    BYTE *Reference, Check[64];
    HANDLE h;
    HRESULT hr, Error;
    ULONGLONG q;
    ULONG n, Count, Value;
    BOOLEAN Flag;
    DWORD Written;
    int i, k, Status;
    BOOL ok;

    printf("\n== CreateRandomAccessStreamOnFile\n");
    CHECK(pCreate != NULL);
    if (!pCreate) return;
    CHECK(GetProcAddress(KxUser, "CreateRandomAccessStreamOnFile") == (FARPROC) pCreate);
    hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    CHECK(SUCCEEDED(hr));

    // TEMP is not usable when the test is started through WMI.
    GetModuleFileNameW(NULL, Dir, MAX_PATH);
    *(wcsrchr(Dir, L'\\') + 1) = 0;
    GetTempFileNameW(Dir, L"kxs", 0, File);
    wsprintfW(Missing, L"%s.missing", File);
    Reference = (BYTE *) HeapAlloc(GetProcessHeap(), 0, PATTERN_SIZE);
    for (n = 0; n < PATTERN_SIZE; ++n) Reference[n] = Pattern(n);
    h = CreateFileW(File, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    CHECK(WriteFile(h, Reference, PATTERN_SIZE, &Written, NULL) && Written == PATTERN_SIZE);
    CloseHandle(h);
    InitBuffer(&b, PATTERN_SIZE + 100);

    // Parameters and errors.
    Obj = (void *) 1;
    CHECK(pCreate(NULL, 0, &G_Ras, &Obj) == E_INVALIDARG && !Obj);
    CHECK(pCreate(File, 0, &G_Ras, NULL) == E_INVALIDARG);
    CHECK(pCreate(File, 0, NULL, &Obj) == E_INVALIDARG);
    CHECK(pCreate(File, 2, &G_Ras, &Obj) == E_INVALIDARG);
    Obj = (void *) 1;
    CHECK(pCreate(Missing, 0, &G_Ras, &Obj) == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) && !Obj);
    CHECK(pCreate(Missing, 1, &G_Ras, &Obj) == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));
    CHECK(GetFileAttributesW(Missing) == INVALID_FILE_ATTRIBUTES);
    // CreateFile reports a directory differently with a trailing backslash.
    CHECK(pCreate(Dir, 0, &G_Ras, &Obj) == HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND));
    lstrcpyW(Big, Dir);
    Big[lstrlenW(Big) - 1] = 0;
    CHECK(pCreate(Big, 0, &G_Ras, &Obj) == E_ACCESSDENIED);
    CHECK(FAILED(pCreate(L"NUL", 0, &G_Ras, &Obj)));
    Obj = (void *) 1;
    CHECK(pCreate(File, 0, &IID_IStream, &Obj) == E_NOINTERFACE && !Obj);
    CHECK(FileIsUnused(File));
    SetFileAttributesW(File, FILE_ATTRIBUTE_READONLY);
    CHECK(pCreate(File, 1, &G_Ras, &Obj) == E_ACCESSDENIED);
    SetFileAttributesW(File, FILE_ATTRIBUTE_NORMAL);

    // Identity and interfaces.
    s = NULL;
    hr = pCreate(File, 0, &G_Ras, &s);
    CHECK(hr == S_OK && s);
    if (!s) return;
    CHECK(!FileIsUnused(File));
    CHECK(QUERY(s, &G_Input, &In) == S_OK && QUERY(s, &G_Output, &Out) == S_OK);
    Unk = Unk2 = NULL;
    QUERY(s, &IID_IUnknown, &Unk);
    QUERY(Out, &IID_IUnknown, &Unk2);
    CHECK(Unk && Unk == Unk2);
    RELEASE(Unk2);
    QUERY(In, &G_Inspectable, &Unk2);
    CHECK(Unk == Unk2);
    RELEASE(Unk2);
    RELEASE(Unk);
    CHECK(QUERY(s, &IID_IMarshal, &Obj) == S_OK && RELEASE(Obj) > 0);
    CHECK(QUERY(s, &G_Agile, &Obj) == S_OK && RELEASE(Obj) > 0);
    CHECK(QUERY(s, &G_Buffer, &Obj) == E_NOINTERFACE && !Obj);
    {
        IID *Iids = NULL;
        BOOL Found = FALSE;
        Count = 0;
        hr = ((PFN_M2P) SLOT(s, 3))(s, &Count, &Iids);
        for (n = 0; n < Count; ++n) {
            if (IsEqualIID(&Iids[n], &G_Ras)) Found = TRUE;
            if (FAILED(QUERY(s, &Iids[n], &Obj))) hr = E_FAIL; else RELEASE(Obj);
        }
        CHECK(hr == S_OK && Count == 4 && Found);
        CoTaskMemFree(Iids);
        Obj = NULL;
        hr = CALL1P(s, 4, &Obj);
        CHECK(hr == S_OK && !lstrcmpW(pRaw(Obj, NULL), L"Windows.Storage.Streams.FileRandomAccessStream"));
        pDelete(Obj);
    }

    // Read only stream.
    q = 0;
    CHECK(CALL1P(s, RasGetSize, &q) == S_OK && q == PATTERN_SIZE);
    CHECK(CALL1P(s, RasGetPosition, &q) == S_OK && q == 0);
    Flag = 0;
    CHECK(CALL1P(s, RasCanRead, &Flag) == S_OK && Flag == 1);
    CHECK(CALL1P(s, RasCanWrite, &Flag) == S_OK && Flag == 0);
    b.Length = 4;
    CHECK(((PFN_M2P) SLOT(Out, OutWrite))(Out, &b, &Op) == E_ACCESSDENIED && !Op);
    CHECK(CALL1P(Out, OutFlush, &Op) == E_ACCESSDENIED);
    CHECK(CALL1Q(s, RasPutSize, 5) == E_ACCESSDENIED);
    CHECK(CALLQP(s, RasOutputAt, 0, &Obj) == E_ACCESSDENIED && !Obj);

    // The whole file, byte for byte.
    CHECK(ReadSync(In, &b, PATTERN_SIZE) == PATTERN_SIZE && !memcmp(b.Data, Reference, PATTERN_SIZE));
    CHECK(CALL1P(s, RasGetPosition, &q) == S_OK && q == PATTERN_SIZE);
    CHECK(ReadSync(In, &b, 10) == 0);
    CHECK(CALL1Q(s, RasSeek, PATTERN_SIZE - 10) == S_OK && ReadSync(In, &b, 100) == 10 && IsPattern(b.Data, PATTERN_SIZE - 10, 10));
    CHECK(CALL1P(s, RasGetPosition, &q) == S_OK && q == PATTERN_SIZE);
    CHECK(CALL1Q(s, RasSeek, PATTERN_SIZE + 1000) == S_OK && ReadSync(In, &b, 10) == 0);
    CHECK(CALL1P(s, RasGetPosition, &q) == S_OK && q == PATTERN_SIZE + 1000);
    CHECK(CALL1Q(s, RasSeek, 0) == S_OK && ReadSync(In, &b, 0) == 0);
    CHECK(READ_ASYNC(In, &b, b.Capacity + 1, &Op) == E_INVALIDARG && !Op);
    CHECK(READ_ASYNC(In, NULL, 1, &Op) == E_POINTER);
    b.NoBytes = TRUE;
    CHECK(READ_ASYNC(In, &b, 1, &Op) == E_NOINTERFACE);
    b.NoBytes = FALSE;
    CHECK(CALL1P(s, RasGetPosition, &q) == S_OK && q == 0);
    CHECK(RefBecomes(&b.Ref, 1));

    // Independent positions.
    s2 = In2 = NULL;
    CALL1Q(s, RasSeek, 1000);
    CHECK(CALL1P(s, RasClone, &s2) == S_OK && s2 && QUERY(s2, &G_Input, &In2) == S_OK);
    CHECK(CALL1P(s2, RasGetPosition, &q) == S_OK && q == 0);
    CALL1Q(s2, RasSeek, 70000);
    CHECK(ReadSync(In, &b, 50) == 50 && IsPattern(b.Data, 1000, 50));
    CHECK(ReadSync(In2, &b, 50) == 50 && IsPattern(b.Data, 70000, 50));
    CHECK(ReadSync(In, &b, 50) == 50 && IsPattern(b.Data, 1050, 50));
    Obj = NULL;
    CHECK(CALLQP(s, RasInputAt, 12345, &Obj) == S_OK && Obj);
    CHECK(ReadSync(Obj, &b, 77) == 77 && IsPattern(b.Data, 12345, 77));
    CHECK(ReadSync(Obj, &b, 77) == 77 && IsPattern(b.Data, 12345 + 77, 77));
    CHECK(QUERY(Obj, &G_Ras, &Unk) == E_NOINTERFACE);
    CHECK(CALL1P(s, RasGetPosition, &q) == S_OK && q == 1100);
    RELEASE(Obj);

    // Several reads which are started without waiting are contiguous.
    CALL1Q(s, RasSeek, 100);
    ok = TRUE;
    for (i = 0; i < 4; ++i) { InitBuffer(&bufs[i], 20000); if (FAILED(READ_ASYNC(In, &bufs[i], 20000, &Ops[i]))) ok = FALSE; }
    CHECK(ok);
    for (i = 3; ok && i >= 0; --i) {
        if (Finish(Ops[i], ProgPutCompleted) != 1 || bufs[i].Length != 20000 || !IsPattern(bufs[i].Data, 100 + 20000 * i, 20000)) ok = FALSE;
        RELEASE(Ops[i]);
    }
    CHECK(ok);

    // Clones used by several threads.
    {
        CLONE_THREAD t[4];
        HANDLE Threads[4];
        for (i = 0; i < 4; ++i) {
            t[i].Stream = s; t[i].Seed = 77 + i; t[i].Errors = 0;
            Threads[i] = CreateThread(NULL, 0, CloneReader, &t[i], 0, NULL);
        }
        CHECK(WaitForMultipleObjects(4, Threads, TRUE, 60000) == WAIT_OBJECT_0);
        for (i = k = 0; i < 4; ++i) { k += t[i].Errors; CloseHandle(Threads[i]); }
        CHECK(k == 0);
    }

    // An operation which is held up by the gate, then completes.
    b.Gate = CreateEventW(NULL, TRUE, FALSE, NULL);
    b.Reached = CreateEventW(NULL, TRUE, FALSE, NULL);
    InitHandler(&done);
    InitHandler(&other);
    CALL1Q(s, RasSeek, 500);
    Op = NULL;
    CHECK(READ_ASYNC(In, &b, 40, &Op) == S_OK && Op);
    CHECK(WaitForSingleObject(b.Reached, 10000) == WAIT_OBJECT_0);
    CHECK(QUERY(Op, &G_OpRead, &Obj) == S_OK && Obj == Op && RELEASE(Obj) > 0);
    CHECK(QUERY(Op, &G_OpWrite, &Obj) == E_NOINTERFACE);
    CHECK(QUERY(Op, &G_AsyncInfo, &Info) == S_OK);
    CHECK(AsyncState(Op, NULL) == 0);
    Obj = (void *) 1;
    CHECK(CALL1P(Op, ProgGetResults, &Obj) == H_METHOD_CALL && !Obj);
    CHECK(CALL0(Info, InfoClose) == H_STATE_CHANGE);
    CHECK(CALL1P(Op, ProgPutCompleted, &done) == S_OK && done.Calls == 0);
    CHECK(CALL1P(Op, ProgPutCompleted, &other) == H_DELEGATE);
    CHECK(CALL1P(Op, ProgGetCompleted, &Obj) == S_OK && Obj == (void *) &done && RELEASE(Obj) > 0);
    SetEvent(b.Gate);
    CHECK(WaitForSingleObject(done.Event, 10000) == WAIT_OBJECT_0 && done.Last == 1 && done.Sender == Op);
    CHECK(AsyncState(Op, &Error) == 1 && Error == S_OK);
    CHECK(CALL1P(Op, ProgGetResults, &Obj) == S_OK && Obj == (void *) &b && RELEASE(Obj) > 0);
    CHECK(b.Length == 40 && IsPattern(b.Data, 500, 40));
    CHECK(CALL1P(Info, InfoId, &Value) == S_OK && Value != 0);
    CHECK(CALL0(Info, InfoClose) == S_OK && CALL1P(Op, ProgGetResults, &Obj) == H_METHOD_CALL);
    Sleep(50);
    CHECK(done.Calls == 1 && other.Calls == 0);
    RELEASE(Info);
    RELEASE(Op);
    CHECK(RefBecomes(&done.Ref, 1) && RefBecomes(&b.Ref, 1) && other.Ref == 1);

    // Cancel. The handler must not be called while the buffer is in use.
    ResetEvent(b.Gate); ResetEvent(b.Reached); ResetEvent(done.Event);
    done.Calls = 0;
    CHECK(READ_ASYNC(In, &b, 40, &Op) == S_OK);
    CHECK(WaitForSingleObject(b.Reached, 10000) == WAIT_OBJECT_0);
    CALL1P(Op, ProgPutCompleted, &done);
    QUERY(Op, &G_AsyncInfo, &Info);
    CHECK(CALL0(Info, InfoCancel) == S_OK && AsyncState(Op, NULL) == 2);
    Sleep(50);
    CHECK(done.Calls == 0);
    SetEvent(b.Gate);
    CHECK(WaitForSingleObject(done.Event, 10000) == WAIT_OBJECT_0 && done.Last == 2 && done.Calls == 1);
    CHECK(FAILED(CALL1P(Op, ProgGetResults, &Obj)) && !Obj);
    RELEASE(Info);
    RELEASE(Op);
    CHECK(RefBecomes(&b.Ref, 1) && RefBecomes(&done.Ref, 1));

    // Handler assigned after completion: called at once, exactly once.
    CloseHandle(b.Gate);
    CloseHandle(b.Reached);
    b.Gate = NULL;
    done.Calls = 0;
    CHECK(READ_ASYNC(In, &b, 40, &Op) == S_OK);
    for (i = 0; i < 1000 && AsyncState(Op, NULL) == 0; ++i) Sleep(10);
    CHECK(CALL1P(Op, ProgPutCompleted, &done) == S_OK && done.Calls == 1 && done.Last == 1);
    CHECK(CALL1P(Op, ProgPutCompleted, &done) == H_DELEGATE && done.Calls == 1);
    RELEASE(Op);

    // An I/O error reaches the caller.
    h = CreateFileW(File, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(LockFile(h, 0, 0, 100, 0));
    CALL1Q(s, RasSeek, 0);
    CHECK(READ_ASYNC(In, &b, 40, &Op) == S_OK && Finish(Op, ProgPutCompleted) == 3);
    CHECK(AsyncState(Op, &Error) == 3 && Error == H_EOF_LOCKED);
    CHECK(CALL1P(Op, ProgGetResults, &Obj) == H_EOF_LOCKED && !Obj);
    RELEASE(Op);
    UnlockFile(h, 0, 0, 100, 0);
    CloseHandle(h);

    // Close affects one stream only. The file is closed with the last user.
    CHECK(QUERY(s, &G_Closable, &Obj) == S_OK && CALL0(Obj, 6) == S_OK && CALL0(Obj, 6) == S_OK);
    RELEASE(Obj);
    CHECK(CALL1P(s, RasGetSize, &q) == H_CLOSED && CALL1P(s, RasGetPosition, &q) == H_CLOSED && CALL1Q(s, RasSeek, 0) == H_CLOSED);
    CHECK(READ_ASYNC(In, &b, 1, &Op) == H_CLOSED && CALL1P(s, RasClone, &Obj) == H_CLOSED && CALL1P(s, RasCanRead, &Flag) == H_CLOSED);
    CALL1Q(s2, RasSeek, 9);
    CHECK(ReadSync(In2, &b, 9) == 9 && IsPattern(b.Data, 9, 9));
    CHECK(!FileIsUnused(File));
    RELEASE(In2);
    CHECK(RELEASE(s2) == 0);
    CHECK(FileIsUnused(File));
    RELEASE(In);
    RELEASE(Out);
    CHECK(RELEASE(s) == 0);

    // Writing.
    s = Out = In = NULL;
    CHECK(pCreate(File, 1, &G_Ras, &s) == S_OK && s);
    if (!s) return;
    QUERY(s, &G_Output, &Out);
    QUERY(s, &G_Input, &In);
    CHECK(CALL1P(s, RasCanWrite, &Flag) == S_OK && Flag == 1);
    CHECK(!DeleteFileW(File) && GetLastError() == ERROR_SHARING_VIOLATION);
    CHECK(CALL1P(s, RasGetSize, &q) == S_OK && q == PATTERN_SIZE);
    memcpy(b.Data, "0123456789", 10);
    CALL1Q(s, RasSeek, 5);
    CHECK(WriteSync(Out, &b, 10) == 10);
    CHECK(CALL1P(s, RasGetPosition, &q) == S_OK && q == 15);
    CHECK(ReadDirect(File, 0, Check, 20) && IsPattern(Check, 0, 5) && !memcmp(Check + 5, "0123456789", 10) && IsPattern(Check + 15, 15, 5));
    CHECK(ReadSync(In, &b, 5) == 5 && IsPattern(b.Data, 15, 5));
    Op = NULL;
    Flag = 0;
    CHECK(CALL1P(Out, OutFlush, &Op) == S_OK && Op && QUERY(Op, &G_OpFlush, &Obj) == S_OK && RELEASE(Obj) > 0);
    CHECK(Finish(Op, OpPutCompleted) == 1 && CALL1P(Op, OpGetResults, &Flag) == S_OK && Flag == 1);
    RELEASE(Op);

    // Writes started without waiting are contiguous and extend the file.
    CALL1Q(s, RasSeek, PATTERN_SIZE);
    ok = TRUE;
    for (i = 0; i < 4; ++i) {
        FillMemory(bufs[i].Data, 20000, 'A' + i);
        bufs[i].Length = 20000;
        if (FAILED(((PFN_M2P) SLOT(Out, OutWrite))(Out, &bufs[i], &Ops[i]))) ok = FALSE;
    }
    CHECK(ok);
    for (i = 0; ok && i < 4; ++i) {
        Value = 0;
        if (Finish(Ops[i], ProgPutCompleted) != 1 || FAILED(CALL1P(Ops[i], ProgGetResults, &Value)) || Value != 20000) ok = FALSE;
        RELEASE(Ops[i]);
    }
    CHECK(ok);
    CHECK(CALL1P(s, RasGetSize, &q) == S_OK && q == PATTERN_SIZE + 80000);
    for (i = 0; i < 4; ++i) {
        BYTE *d = bufs[i].Data;
        ZeroMemory(d, 20000);
        if (!ReadDirect(File, PATTERN_SIZE + 20000 * i, d, 20000)) ok = FALSE;
        for (n = 0; n < 20000; ++n) if (d[n] != 'A' + i) ok = FALSE;
        if (!RefBecomes(&bufs[i].Ref, 1)) ok = FALSE;
        HeapFree(GetProcessHeap(), 0, d);
    }
    CHECK(ok);

    // Resize.
    CHECK(CALL1Q(s, RasPutSize, 100) == S_OK && CALL1P(s, RasGetSize, &q) == S_OK && q == 100);
    CHECK(CALL1Q(s, RasPutSize, 200) == S_OK && ReadDirect(File, 90, Check, 60) && IsPattern(Check, 90, 10));
    for (n = 10, ok = TRUE; n < 60; ++n) if (Check[n]) ok = FALSE;
    CHECK(ok);
    CHECK(CALL1Q(s, RasPutSize, (ULONGLONG) -1) == E_INVALIDARG);
    CHECK(CALLQP(s, RasOutputAt, 50, &Obj) == S_OK && Obj);
    memcpy(b.Data, "xyz", 3);
    CHECK(WriteSync(Obj, &b, 3) == 3 && ReadDirect(File, 50, Check, 3) && !memcmp(Check, "xyz", 3));
    RELEASE(Obj);
    RELEASE(In);
    RELEASE(Out);
    CHECK(RELEASE(s) == 0);
    CHECK(DeleteFileW(File));

    // Offsets above 4 GB, in a sparse file.
    GetTempFileNameW(Dir, L"kxs", 0, Big);
    h = CreateFileW(Big, GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    ok = DeviceIoControl(h, FSCTL_SET_SPARSE, NULL, 0, NULL, 0, &Written, NULL);
    CloseHandle(h);
    if (!ok) {
        SKIP("the temporary folder does not support sparse files");
    } else {
        s = Out = In = NULL;
        CHECK(pCreate(Big, 1, &G_Ras, &s) == S_OK && s);
        QUERY(s, &G_Output, &Out);
        QUERY(s, &G_Input, &In);
        memcpy(b.Data, "above four gigabytes", 20);
        CHECK(CALL1Q(s, RasSeek, BIG_OFFSET) == S_OK && WriteSync(Out, &b, 20) == 20);
        CHECK(CALL1P(s, RasGetSize, &q) == S_OK && q == BIG_OFFSET + 20);
        CHECK(ReadDirect(Big, BIG_OFFSET, Check, 20) && !memcmp(Check, "above four gigabytes", 20));
        CHECK(ReadDirect(Big, (ULONG) BIG_OFFSET, Check, 1) && Check[0] == 0);
        ZeroMemory(b.Data, 64);
        CALL1Q(s, RasSeek, BIG_OFFSET + 6);
        CHECK(ReadSync(In, &b, 64) == 14 && !memcmp(b.Data, "four gigabytes", 14));

        // Progress. The handler can only be assigned after the start, so a
        // very fast read might be missed; that is why there are attempts.
        InitBuffer(&big, 32 * 1024 * 1024);
        for (i = 0; i < 5; ++i) {
            InitHandler(&progress);
            CALL1Q(s, RasSeek, 0);
            if (FAILED(READ_ASYNC(In, &big, big.Capacity, &Op))) break;
            CALL1P(Op, ProgPutProgress, &progress);
            Status = Finish(Op, ProgPutCompleted);
            RELEASE(Op);
            if (Status != 1 || !RefBecomes(&progress.Ref, 1) || progress.Calls) break;
        }
        CHECK(i < 5 && Status == 1 && progress.Calls > 0 && progress.Ordered && progress.Last == big.Capacity);
        CHECK(big.Length == big.Capacity && RefBecomes(&big.Ref, 1));
        HeapFree(GetProcessHeap(), 0, big.Data);
        RELEASE(In);
        RELEASE(Out);
        CHECK(RELEASE(s) == 0);
    }
    CHECK(DeleteFileW(Big));
    HeapFree(GetProcessHeap(), 0, b.Data);
    HeapFree(GetProcessHeap(), 0, Reference);
    CoUninitialize();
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
    HMODULE KxBase, KxUser, KxCom;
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
    KxCom = LoadBuilt(argv[1], L"KxCom.dll");
    if (!KxBase || !KxUser || !KxCom) {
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
    TestStream(KxCom, KxUser);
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
