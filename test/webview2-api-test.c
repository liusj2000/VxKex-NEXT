// Tests for the functions described in
// docx\ (design document of 2026-12-25 about the functions WebView2 159 needs)
//
// Usage: webview2-api-test.exe <directory with the freshly built Kx DLLs>
// Build and run with test\win7-missing-api-build.cmd (x64 and Win32).
//
// The test selects another power plan for a moment and restores the old one. It
// makes cookies for a domain which can't exist and deletes them.

#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <wininet.h>
#include <ncrypt.h>
#include <powrprof.h>
#include <stdio.h>

static int g_Pass, g_Fail, g_Skip;

#define CHECK(x) do { \
    if (x) { ++g_Pass; printf("[PASS] %s\n", #x); } \
    else { DWORD e_ = GetLastError(); ++g_Fail; printf("[FAIL] line %d: %s (last error %lu)\n", __LINE__, #x, e_); } \
    } while (0)
#define SKIP(why) do { ++g_Skip; printf("[SKIP] %s\n", why); } while (0)

#define NO_PACKAGE 15700

static void *Get(HMODULE Module, const char *Name)
{
    void *Address = (void *) GetProcAddress(Module, Name);
    printf("\n--- %s ---\n", Name);
    CHECK(Address != NULL);
    return Address;
}

///////////////////////////////////////////////////////////////////////////////
// KxBase

static void TestPackages(HMODULE Kx)
{
    LONG (WINAPI *pPath)(UINT32 *, PWSTR) = Get(Kx, "GetCurrentPackagePath");
    LONG (WINAPI *pOpen)(PCWSTR, UINT32, void **) = Get(Kx, "OpenPackageInfoByFullName");
    LONG (WINAPI *pIds)(void *, UINT32 *, BYTE *, UINT32 *) = Get(Kx, "GetPackageApplicationIds");
    LONG (WINAPI *pInfo)(void *, UINT32, UINT32 *, BYTE *, UINT32 *) = Get(Kx, "GetPackageInfo");
    LONG (WINAPI *pClose)(void *) = Get(Kx, "ClosePackageInfo");
    LONG (WINAPI *pStaged)(PCWSTR, UINT32 *, PWSTR) = Get(Kx, "GetStagedPackagePathByFullName");
    static const PCWSTR Good[] = {
        L"Microsoft.WindowsCalculator_10.1906.55.0_x64__8wekyb3d8bbwe",
        L"Abc_0.0.0.65535_neutral_split.scale-100_8wekyb3d8bbwe"
    };
    static const PCWSTR Bad[] = {
        L"", L"x", L"Microsoft.WindowsCalculator",
        L"Microsoft.WindowsCalculator_8wekyb3d8bbwe",                       // a family name
        L"Ab_1.0.0.0_x64__8wekyb3d8bbwe",                                   // name too short
        L"Abc_1.0.0_x64__8wekyb3d8bbwe",                                    // three numbers
        L"Abc_1.0.0.65536_x64__8wekyb3d8bbwe",                              // number too large
        L"Abc_1..0.0_x64__8wekyb3d8bbwe",
        L"Abc_1.0.0.0_mips__8wekyb3d8bbwe",                                 // architecture
        L"Abc_1.0.0.0_x64__8wekyb3d8bbw",                                   // publisher too short
        L"Abc_1.0.0.0_x64__8wekyb3d8bbwe_",                                 // one part too many
        L"A c_1.0.0.0_x64__8wekyb3d8bbwe"
    };
    WCHAR Path[64] = L"unchanged";
    UINT32 Length = 64, Count = 7;
    void *Reference;
    BYTE Buffer[64];
    int i;

    if (!pPath || !pOpen || !pIds || !pInfo || !pClose || !pStaged) return;

    CHECK(pPath(&Length, Path) == NO_PACKAGE);
    Length = 0;
    CHECK(pPath(&Length, NULL) == NO_PACKAGE);
    CHECK(pPath(NULL, Path) == ERROR_INVALID_PARAMETER);
    Length = 5;
    CHECK(pPath(&Length, NULL) == ERROR_INVALID_PARAMETER);

    for (i = 0; i < ARRAYSIZE(Good); ++i) {
        Reference = (void *) 1;
        printf("       %ls\n", Good[i]);
        CHECK(pOpen(Good[i], 0, &Reference) == ERROR_NOT_FOUND && Reference == NULL);
    }
    for (i = 0; i < ARRAYSIZE(Bad); ++i) {
        Reference = (void *) 1;
        printf("       \"%ls\"\n", Bad[i]);
        CHECK(pOpen(Bad[i], 0, &Reference) == ERROR_INVALID_PARAMETER && Reference == NULL);
    }
    CHECK(pOpen(NULL, 0, &Reference) == ERROR_INVALID_PARAMETER);
    CHECK(pOpen(Good[0], 1, &Reference) == ERROR_INVALID_PARAMETER);
    CHECK(pOpen(Good[0], 0, NULL) == ERROR_INVALID_PARAMETER);

    // No reference is valid. The functions must not look at the memory.
    Length = sizeof(Buffer);
    CHECK(pIds(NULL, &Length, Buffer, &Count) == ERROR_INVALID_PARAMETER);
    CHECK(pIds((void *) 0x10, &Length, Buffer, &Count) == ERROR_INVALID_PARAMETER);
    CHECK(pInfo((void *) 0x10, 0x10, &Length, Buffer, &Count) == ERROR_INVALID_PARAMETER);
    CHECK(pClose(NULL) == ERROR_INVALID_PARAMETER);
    CHECK(pClose((void *) 0x10) == ERROR_INVALID_PARAMETER);

    // This crashed before when only the size was asked for.
    Length = 0;
    CHECK(pStaged(Good[0], &Length, NULL) == ERROR_SUCCESS && Length == 0);
    Length = 64;
    CHECK(pStaged(Good[0], &Length, Path) == ERROR_SUCCESS && Length == 0 && Path[0] == 0);
}

static void NTAPI AppStateRoutine(BOOLEAN Quiesced, void *Context) { ++*(int *) Context; }

static void TestAppState(HMODULE Kx)
{
    ULONG (WINAPI *pRegister)(void *, void *, void **) = Get(Kx, "RegisterAppStateChangeNotification");
    void (WINAPI *pUnregister)(void *) = Get(Kx, "UnregisterAppStateChangeNotification");
    void *First = NULL, *Second = NULL;
    int Calls = 0;

    if (!pRegister || !pUnregister) return;

    CHECK(pRegister(AppStateRoutine, &Calls, &First) == ERROR_SUCCESS && First != NULL);
    CHECK(pRegister(AppStateRoutine, &Calls, &Second) == ERROR_SUCCESS && Second != NULL && Second != First);
    pUnregister(First);
    pUnregister(Second);
    pUnregister(NULL);
    pUnregister((void *) (ULONG_PTR) 0x81918198);
    CHECK(Calls == 0);
    CHECK(pRegister(NULL, NULL, &First) == ERROR_INVALID_PARAMETER && First == NULL);
    CHECK(pRegister(AppStateRoutine, NULL, NULL) == ERROR_INVALID_PARAMETER);
}

///////////////////////////////////////////////////////////////////////////////
// KxCryp

static void TestClaim(HMODULE Kx)
{
    SECURITY_STATUS (WINAPI *pClaim)(ULONG_PTR, ULONG_PTR, DWORD, void *, BYTE *, DWORD, DWORD *, DWORD) = Get(Kx, "NCryptCreateClaim");
    NCRYPT_PROV_HANDLE Provider = 0;
    NCRYPT_KEY_HANDLE Key = 0;
    DWORD Size = 99, Garbage[64] = {0};
    BYTE Blob[256];

    if (!pClaim) return;

    CHECK(NCryptOpenStorageProvider(&Provider, MS_KEY_STORAGE_PROVIDER, 0) == ERROR_SUCCESS);
    // A key without a name exists only in memory.
    CHECK(NCryptCreatePersistedKey(Provider, &Key, BCRYPT_ECDSA_P256_ALGORITHM, NULL, 0, 0) == ERROR_SUCCESS);
    CHECK(NCryptFinalizeKey(Key, NCRYPT_SILENT_FLAG) == ERROR_SUCCESS);

    CHECK(pClaim(Key, 0, 0, NULL, Blob, sizeof(Blob), &Size, 0) == NTE_NOT_SUPPORTED && Size == 0);
    CHECK(pClaim(Key, 0, 3, NULL, NULL, 0, &Size, 0) == NTE_NOT_SUPPORTED);
    CHECK(pClaim(Key, Key, 0, NULL, NULL, 0, &Size, 0) == NTE_NOT_SUPPORTED);
    CHECK(pClaim(0, 0, 0, NULL, NULL, 0, &Size, 0) == NTE_INVALID_HANDLE);
    CHECK(pClaim((ULONG_PTR) Garbage, 0, 0, NULL, NULL, 0, &Size, 0) == NTE_INVALID_HANDLE);
    CHECK(pClaim(0x10, 0, 0, NULL, NULL, 0, &Size, 0) == NTE_INVALID_HANDLE);
    CHECK(pClaim(Key, 0x10, 0, NULL, NULL, 0, &Size, 0) == NTE_INVALID_HANDLE);
    CHECK(pClaim(Key, 0, 0, NULL, NULL, 0, NULL, 0) == NTE_INVALID_PARAMETER);
    CHECK(pClaim(Key, 0, 0, NULL, NULL, 10, &Size, 0) == NTE_INVALID_PARAMETER);

    NCryptFreeObject(Key);
    NCryptFreeObject(Provider);
}

///////////////////////////////////////////////////////////////////////////////
// KxUser

typedef struct {
    DWORD Orientation; HANDLE Device; int Type; HMONITOR Monitor; ULONG CursorId; USHORT Contacts; WCHAR Product[520];
} POINTER_DEVICE;

static void TestPointer(HMODULE Kx)
{
    BOOL (WINAPI *pList)(UINT32 *, POINTER_DEVICE *) = Get(Kx, "GetPointerDevices");
    BOOL (WINAPI *pDevice)(HANDLE, POINTER_DEVICE *) = Get(Kx, "GetPointerDevice");
    BOOL (WINAPI *pTransform)(UINT32, UINT32, float (*)[4]) = Get(Kx, "GetPointerInputTransform");
    static POINTER_DEVICE List[32], One;
    float Matrix[4][4];
    UINT32 Count = 32, i;

    if (!pList || !pDevice || !pTransform) return;

    CHECK(pList(&Count, List));
    printf("       %u pointer device(s)\n", Count);
    for (i = 0; i < Count && i < 32; ++i) {
        memset(&One, 0, sizeof(One));
        CHECK(pDevice(List[i].Device, &One) && One.Device == List[i].Device &&
              One.Type == List[i].Type && !lstrcmpW(One.Product, List[i].Product));
    }
    if (!Count) SKIP("no touch or pen device: GetPointerDevice can only be tested with invalid handles");

    One.Type = 4711;
    SetLastError(0);
    CHECK(!pDevice((HANDLE) (ULONG_PTR) 0x7ffffff0, &One) && GetLastError() == ERROR_INVALID_PARAMETER && One.Type == 4711);
    SetLastError(0);
    CHECK(!pDevice(NULL, &One) && GetLastError() == ERROR_INVALID_PARAMETER);
    SetLastError(0);
    CHECK(!pDevice((HANDLE) (ULONG_PTR) 0x7ffffff0, NULL) && GetLastError() == ERROR_INVALID_PARAMETER);

    // Pointer 0 is the mouse.
    SetLastError(0);
    CHECK(!pTransform(0, 1, Matrix) && GetLastError() == ERROR_NO_DATA);
    SetLastError(0);
    CHECK(!pTransform(0, 0, Matrix) && GetLastError() == ERROR_INVALID_PARAMETER);
    SetLastError(0);
    CHECK(!pTransform(0, 2, Matrix) && GetLastError() == ERROR_INVALID_PARAMETER);
    SetLastError(0);
    CHECK(!pTransform(0, 1, NULL) && GetLastError() == ERROR_INVALID_PARAMETER);
    SetLastError(0);
    CHECK(!pTransform(12345, 1, Matrix) && GetLastError() == ERROR_INVALID_PARAMETER);
}

///////////////////////////////////////////////////////////////////////////////
// KxMi

typedef void (WINAPI *PFN_MODE)(int, void *);
typedef HRESULT (WINAPI *PFN_MODE_ON)(ULONG, PFN_MODE, void *, void **);
typedef HRESULT (WINAPI *PFN_MODE_OFF)(void *);

typedef struct {
    HANDLE Event; volatile LONG Calls; volatile LONG Mode; volatile LONG Running;
    DWORD Delay; PFN_MODE_OFF OffFromCallback; void *Handle; HRESULT OffResult;
} MODE_TEST;

static void WINAPI ModeCallback(int Mode, void *Context)
{
    MODE_TEST *Test = (MODE_TEST *) Context;
    InterlockedIncrement(&Test->Running);
    if (Test->Delay && Test->Calls) Sleep(Test->Delay);
    Test->Mode = Mode;
    InterlockedIncrement(&Test->Calls);
    if (Test->OffFromCallback && Test->Handle) {
        Test->OffResult = Test->OffFromCallback(Test->Handle);
        Test->Handle = NULL;
    }
    InterlockedDecrement(&Test->Running);
    SetEvent(Test->Event);
}

static const GUID Saver = {0xA1841308, 0x3541, 0x4FAB, {0xBC, 0x81, 0xF7, 0x15, 0x56, 0xF2, 0x0B, 0x4A}};
static const GUID High = {0x8C5E7FDA, 0xE8BF, 0x4A96, {0x9A, 0x85, 0xA6, 0xE2, 0x3A, 0x8C, 0x63, 0x5C}};
static const GUID Balanced = {0x381B4222, 0xF694, 0x41F0, {0x96, 0x85, 0xFF, 0x5B, 0xB2, 0x60, 0xDF, 0x2E}};

static int StandardPlanMode(const GUID *Plan)
{
    if (!memcmp(Plan, &Saver, sizeof(GUID))) return 1;
    if (!memcmp(Plan, &Balanced, sizeof(GUID))) return 2;
    if (!memcmp(Plan, &High, sizeof(GUID))) return 3;
    return -1;
}

static void TestPowerModeChanges(PFN_MODE_ON pOn, PFN_MODE_OFF pOff, const GUID *Old)
{
    const GUID *Plans[3], *Last;
    MODE_TEST Test = {0};
    void *Handle = NULL;
    LONG Calls;
    int i;

    Plans[0] = &Saver; Plans[1] = &High; Plans[2] = &Balanced;
    for (i = 0; i < 3; ++i) {
        DWORD Error = PowerSetActiveScheme(NULL, Plans[i]);
        if (Error) {
            // On the PC used for development, Windows answers ERROR_ACCESS_DENIED to
            // every program in D:\project and to none in the TEMP directory.
            printf("       PowerSetActiveScheme: error %lu\n", Error);
            SKIP("the power plan can't be changed: run a copy of the test in the TEMP directory");
            return;
        }
    }
    PowerSetActiveScheme(NULL, Old);
    Sleep(500);
    Test.Event = CreateEvent(NULL, FALSE, FALSE, NULL);
    CHECK(pOn(1, ModeCallback, &Test, &Handle) == S_OK);
    WaitForSingleObject(Test.Event, 5000);
    Last = Old;

    for (i = 0; i < 3; ++i) {
        if (!memcmp(Plans[i], Last, sizeof(GUID))) continue;
        ResetEvent(Test.Event);
        Calls = Test.Calls;
        CHECK(PowerSetActiveScheme(NULL, Plans[i]) == ERROR_SUCCESS);
        Last = Plans[i];
        CHECK(WaitForSingleObject(Test.Event, 10000) == WAIT_OBJECT_0);
        Sleep(300);
        printf("       plan %d: mode %ld, %ld call(s)\n", StandardPlanMode(Plans[i]), Test.Mode, Test.Calls - Calls);
        CHECK(Test.Mode == StandardPlanMode(Plans[i]) && Test.Calls == Calls + 1);
    }

    // Unregister while a callback is running: it must have ended afterwards.
    Test.Delay = 1000;
    Calls = Test.Calls;
    PowerSetActiveScheme(NULL, memcmp(Last, &Saver, sizeof(GUID)) ? &Saver : &High);
    for (i = 0; i < 500 && !Test.Running; ++i) Sleep(10);
    CHECK(Test.Running == 1);
    CHECK(pOff(Handle) == S_OK);
    CHECK(Test.Running == 0 && Test.Calls == Calls + 1);

    // No calls after that.
    Calls = Test.Calls;
    PowerSetActiveScheme(NULL, &Balanced);
    Sleep(1000);
    CHECK(Test.Calls == Calls);
    CHECK(pOff(Handle) == E_INVALIDARG);

    // Unregister inside the callback.
    memset(&Test, 0, sizeof(Test));
    Test.Event = CreateEvent(NULL, FALSE, FALSE, NULL);
    CHECK(pOn(2, ModeCallback, &Test, &Handle) == S_OK);
    WaitForSingleObject(Test.Event, 5000);
    Test.OffResult = E_FAIL;
    Test.OffFromCallback = pOff;
    Test.Handle = Handle;
    PowerSetActiveScheme(NULL, &Saver);
    CHECK(WaitForSingleObject(Test.Event, 10000) == WAIT_OBJECT_0);
    CHECK(Test.OffResult == S_OK);
    Calls = Test.Calls;
    PowerSetActiveScheme(NULL, &High);
    Sleep(1000);
    CHECK(Test.Calls == Calls);
    CHECK(pOff(Handle) == E_INVALIDARG);
}

static void TestPowerMode(HMODULE Kx)
{
    PFN_MODE_ON pOn = (PFN_MODE_ON) Get(Kx, "PowerRegisterForEffectivePowerModeNotifications");
    PFN_MODE_OFF pOff = (PFN_MODE_OFF) Get(Kx, "PowerUnregisterFromEffectivePowerModeNotifications");
    MODE_TEST Test = {0}, Test2 = {0};
    void *Handle = (void *) 1, *Second = NULL;
    GUID *Old = NULL, *Now = NULL;

    if (!pOn || !pOff) return;

    CHECK(PowerGetActiveScheme(NULL, &Old) == ERROR_SUCCESS);
    Test.Event = CreateEvent(NULL, FALSE, FALSE, NULL);
    Test.Mode = -1;
    CHECK(pOn(1, ModeCallback, &Test, &Handle) == S_OK && Handle != NULL);
    CHECK(WaitForSingleObject(Test.Event, 5000) == WAIT_OBJECT_0);
    Sleep(500);
    printf("       current mode %ld, %ld call(s)\n", Test.Mode, Test.Calls);
    CHECK(Test.Calls == 1);
    CHECK(StandardPlanMode(Old) == -1 ? (Test.Mode >= 1 && Test.Mode <= 3) : Test.Mode == StandardPlanMode(Old));
    Test2.Event = CreateEvent(NULL, FALSE, FALSE, NULL);
    CHECK(pOn(2, ModeCallback, &Test2, &Second) == S_OK && Second != NULL && Second != Handle);
    CHECK(WaitForSingleObject(Test2.Event, 5000) == WAIT_OBJECT_0 && Test2.Mode == Test.Mode);
    CHECK(pOff(Second) == S_OK);
    CHECK(pOff(Handle) == S_OK);
    CHECK(pOff(NULL) == E_INVALIDARG);
    CHECK(pOff((void *) 0x7ffffff0) == E_INVALIDARG);

    Handle = (void *) 1;
    CHECK(pOn(0, ModeCallback, &Test, &Handle) == E_INVALIDARG && Handle == NULL);
    CHECK(pOn(3, ModeCallback, &Test, &Handle) == E_INVALIDARG);
    CHECK(pOn(1, NULL, &Test, &Handle) == E_INVALIDARG);
    CHECK(pOn(1, ModeCallback, &Test, NULL) == E_INVALIDARG);

    __try {
        TestPowerModeChanges(pOn, pOff, Old);
    } __finally {
        PowerSetActiveScheme(NULL, Old);
    }
    CHECK(PowerGetActiveScheme(NULL, &Now) == ERROR_SUCCESS && !memcmp(Old, Now, sizeof(GUID)));
    LocalFree(Old);
    LocalFree(Now);
}

static void TestTpm(HMODULE Kx)
{
    UINT32 (WINAPI *pInfo)(UINT32, void *) = Get(Kx, "Tbsi_GetDeviceInfo");
    UINT32 (WINAPI *pLog)(UINT32, BYTE *, UINT32 *) = Get(Kx, "Tbsi_Get_TCG_Log_Ex");
    HMODULE Tbs = LoadLibraryW(L"tbs.dll");
    UINT32 (WINAPI *pCreate)(const UINT32 *, void **) = (void *) GetProcAddress(Tbs, "Tbsi_Context_Create");
    UINT32 (WINAPI *pClose)(void *) = (void *) GetProcAddress(Tbs, "Tbsip_Context_Close");
    UINT32 Info[4] = {77, 77, 77, 77}, Version = 1, Expected, Result, Size, Type;
    void *Context = NULL;
    BYTE *Log;

    if (!pInfo || !pLog || !pCreate) return;

    // What Windows itself says about the TPM.
    Expected = pCreate(&Version, &Context);
    if (!Expected) pClose(Context);
    printf("       Tbsi_Context_Create: 0x%08x\n", Expected);

    Result = pInfo(sizeof(Info), Info);
    printf("       Tbsi_GetDeviceInfo: 0x%08x (%u, %u, %u, %u)\n", Result, Info[0], Info[1], Info[2], Info[3]);
    CHECK(Result == Expected);
    CHECK(pInfo(0, Info) == 0x80284002);
    CHECK(pInfo(8, Info) == 0x80284002);
    CHECK(pInfo(sizeof(Info), NULL) == 0x80284002);

    Size = 0;
    Result = pLog(0, NULL, &Size);
    printf("       Tbsi_Get_TCG_Log_Ex: 0x%08x, %u bytes\n", Result, Size);

    if (Expected) {
        CHECK(Info[0] == 77 && Info[1] == 77);
        CHECK(Result == Expected);
        SKIP("this computer has no TPM: the version and the log can't be tested");
    } else {
        CHECK(Info[0] == 1 && (Info[1] == 1 || Info[1] == 2) && Info[2] == 1);
        CHECK((Result == 0x80284005 && Size) || Result == 0x80284011);
        if (Size) {
            Log = (BYTE *) malloc(Size);
            CHECK(pLog(0, Log, &Size) == 0);
            free(Log);
        }
    }

    for (Type = 1; Type <= 3; ++Type) {
        Size = 0;
        CHECK(pLog(Type, NULL, &Size) == 0x80284011);
    }
    CHECK(pLog(4, NULL, &Size) == 0x80284002);
    CHECK(pLog(0, NULL, NULL) == 0x80284003);
}

static void TestSensorGroup(HMODULE Kx)
{
    HRESULT (WINAPI *pCreate)(PCWSTR, void **) = Get(Kx, "MFCreateSensorGroup");
    void *Group = (void *) 1;

    if (!pCreate) return;
    CHECK(pCreate(L"\\\\?\\SWD#SGDEVAPI#test", &Group) == (HRESULT) 0xC00D36D5 && Group == NULL);
    Group = (void *) 1;
    CHECK(pCreate(NULL, &Group) == E_INVALIDARG && Group == NULL);
    CHECK(pCreate(L"x", NULL) == E_POINTER);
}

///////////////////////////////////////////////////////////////////////////////
// KxDx

static void TestSurfaceHandle(HMODULE Kx)
{
    HRESULT (WINAPI *pCreate)(DWORD, SECURITY_ATTRIBUTES *, HANDLE *) = Get(Kx, "DCompositionCreateSurfaceHandle");
    HANDLE Surface = (HANDLE) 1;

    if (!pCreate) return;
    CHECK(pCreate(3, NULL, &Surface) == (HRESULT) 0x887A0004 && Surface == NULL);
    CHECK(pCreate(3, NULL, NULL) == E_INVALIDARG);
}

///////////////////////////////////////////////////////////////////////////////
// KxInet

typedef struct {
    PWSTR Name, Value, Domain, Path; DWORD Flags; FILETIME Expires; BOOL ExpiresSet;
} COOKIE2;

typedef DWORD (WINAPI *PFN_GETCOOKIES)(PCWSTR, PCWSTR, DWORD, COOKIE2 **, DWORD *);

static COOKIE2 *Find(COOKIE2 *Cookies, DWORD Count, PCWSTR Name)
{
    DWORD i;
    for (i = 0; i < Count; ++i) if (Cookies[i].Name && !lstrcmpW(Cookies[i].Name, Name)) return &Cookies[i];
    return NULL;
}

static void Show(COOKIE2 *Cookies, DWORD Count)
{
    DWORD i;
    for (i = 0; i < Count; ++i)
        printf("       %ls = %.40ls; domain %ls path %ls flags 0x%lx expires %d %08lx%08lx\n", Cookies[i].Name, Cookies[i].Value,
            Cookies[i].Domain, Cookies[i].Path, Cookies[i].Flags, Cookies[i].ExpiresSet,
            Cookies[i].Expires.dwHighDateTime, Cookies[i].Expires.dwLowDateTime);
}

static void TestCookies(HMODULE Kx)
{
    PFN_GETCOOKIES pGet = (PFN_GETCOOKIES) Get(Kx, "InternetGetCookieEx2");
    void (WINAPI *pFree)(COOKIE2 *, DWORD) = Get(Kx, "InternetFreeCookies");
    static const PCWSTR Names[] = {L"plain", L"kept", L"hidden", L"keephidden", L"equals", L"large"};
    static WCHAR Large[4200];
    WCHAR Host[64], Url[128], Other[128], Domain[64];
    SYSTEMTIME Time = {2030, 12, 0, 31, 12, 0, 0, 0};
    FILETIME Expires;
    COOKIE2 *Cookies = (COOKIE2 *) 1, *Cookie;
    DWORD Count = 7;
    int i;

    if (!pGet || !pFree) return;

    wsprintfW(Domain, L"vxkex-test-%lu.example", GetCurrentProcessId());
    wsprintfW(Host, L"www.%s", Domain);
    wsprintfW(Url, L"http://%s/shop/index.html", Host);
    wsprintfW(Other, L"http://%s/other/", Host);
    SystemTimeToFileTime(&Time, &Expires);
    for (i = 0; i < 4000; ++i) Large[i] = (WCHAR) ('a' + i % 26);

    CHECK(pGet(Url, NULL, 0, &Cookies, &Count) == ERROR_SUCCESS && Cookies == NULL && Count == 0);

    CHECK(InternetSetCookieExW(Url, L"plain", L"one; path=/", 0, 0));
    CHECK(InternetSetCookieExW(Url, L"kept", L"two; expires=Tue, 31-Dec-2030 12:00:00 GMT; path=/shop", 0, 0));
    CHECK(InternetSetCookieExW(Url, L"hidden", L"three; path=/; httponly", INTERNET_COOKIE_HTTPONLY, 0));
    CHECK(InternetSetCookieExW(Url, L"keephidden", L"four; expires=Tue, 31-Dec-2030 12:00:00 GMT; path=/; httponly", INTERNET_COOKIE_HTTPONLY, 0));
    CHECK(InternetSetCookieExW(Url, L"equals", L"a=b=c; path=/", 0, 0));
    CHECK(InternetSetCookieExW(Url, L"large", Large, 0, 0));

    // Without NON_SCRIPT, HTTP-only cookies are left out.
    CHECK(pGet(Url, NULL, 0, &Cookies, &Count) == ERROR_SUCCESS);
    Show(Cookies, Count);
    CHECK(Count == 4);
    CHECK(Find(Cookies, Count, L"hidden") == NULL && Find(Cookies, Count, L"keephidden") == NULL);
    Cookie = Find(Cookies, Count, L"plain");
    CHECK(Cookie && !lstrcmpW(Cookie->Value, L"one") && Cookie->Flags == 2 && !Cookie->ExpiresSet && !Cookie->Domain && !Cookie->Path);
    Cookie = Find(Cookies, Count, L"equals");
    CHECK(Cookie && !lstrcmpW(Cookie->Value, L"a=b=c"));
    Cookie = Find(Cookies, Count, L"large");
    CHECK(Cookie && !lstrcmpW(Cookie->Value, Large));
    Cookie = Find(Cookies, Count, L"kept");
    CHECK(Cookie && !lstrcmpW(Cookie->Value, L"two") && !(Cookie->Flags & 2));
    CHECK(Cookie && Cookie->Domain && !lstrcmpiW(Cookie->Domain, Host));
    CHECK(Cookie && Cookie->Path && (!lstrcmpiW(Cookie->Path, L"/shop") || !lstrcmpiW(Cookie->Path, L"/shop/")));
    CHECK(Cookie && Cookie->ExpiresSet && !CompareFileTime(&Cookie->Expires, &Expires));
    pFree(Cookies, Count);

    // With it, they are returned and marked.
    CHECK(pGet(Url, NULL, 0x1000, &Cookies, &Count) == ERROR_SUCCESS);
    Show(Cookies, Count);
    CHECK(Count == 6);
    Cookie = Find(Cookies, Count, L"hidden");
    CHECK(Cookie && !lstrcmpW(Cookie->Value, L"three") && Cookie->Flags == 0x2002);
    Cookie = Find(Cookies, Count, L"keephidden");
    CHECK(Cookie && !lstrcmpW(Cookie->Value, L"four") && (Cookie->Flags & 0x2002) == 0x2000 && Cookie->ExpiresSet);
    Cookie = Find(Cookies, Count, L"plain");
    CHECK(Cookie && Cookie->Flags == 2);
    pFree(Cookies, Count);

    // By name, and for a path to which one of the cookies doesn't apply.
    CHECK(pGet(Url, L"plain", 0, &Cookies, &Count) == ERROR_SUCCESS && Count == 1 && !lstrcmpW(Cookies->Name, L"plain"));
    pFree(Cookies, Count);
    CHECK(pGet(Url, L"missing", 0, &Cookies, &Count) == ERROR_SUCCESS && Count == 0 && Cookies == NULL);
    CHECK(pGet(Other, NULL, 0, &Cookies, &Count) == ERROR_SUCCESS && Find(Cookies, Count, L"plain") && !Find(Cookies, Count, L"kept"));
    pFree(Cookies, Count);

    CHECK(pGet(NULL, NULL, 0, &Cookies, &Count) == ERROR_INVALID_PARAMETER);
    CHECK(pGet(Url, NULL, 0, NULL, &Count) == ERROR_INVALID_PARAMETER);
    CHECK(pGet(Url, NULL, 0, &Cookies, NULL) == ERROR_INVALID_PARAMETER);
    pFree(NULL, 0);

    for (i = 0; i < ARRAYSIZE(Names); ++i) {
        InternetSetCookieExW(Url, Names[i], L"x; expires=Sat, 01-Jan-2000 00:00:00 GMT; path=/", INTERNET_COOKIE_HTTPONLY, 0);
        InternetSetCookieExW(Url, Names[i], L"x; expires=Sat, 01-Jan-2000 00:00:00 GMT; path=/shop", INTERNET_COOKIE_HTTPONLY, 0);
        InternetSetCookieExW(Url, Names[i], L"x; expires=Sat, 01-Jan-2000 00:00:00 GMT", INTERNET_COOKIE_HTTPONLY, 0);
    }
    CHECK(pGet(Url, NULL, 0x1000, &Cookies, &Count) == ERROR_SUCCESS && Count == 0);
    if (Count) { Show(Cookies, Count); pFree(Cookies, Count); }
}

///////////////////////////////////////////////////////////////////////////////
// Every function of the Windows DLL must be reachable through the Kx DLL.

static void TestForwards(HMODULE Kx, PCWSTR System, BOOL Ordinals, int Replaced)
{
    HMODULE Module = LoadLibraryW(System);
    BYTE *Base = (BYTE *) Module;
    IMAGE_NT_HEADERS *Nt = (IMAGE_NT_HEADERS *) (Base + ((IMAGE_DOS_HEADER *) Base)->e_lfanew);
    IMAGE_EXPORT_DIRECTORY *Exports = (IMAGE_EXPORT_DIRECTORY *) (Base + Nt->OptionalHeader.DataDirectory[0].VirtualAddress);
    DWORD *Names = (DWORD *) (Base + Exports->AddressOfNames);
    DWORD *Functions = (DWORD *) (Base + Exports->AddressOfFunctions);
    DWORD i;
    int Missing = 0, Different = 0, WrongOrdinal = 0;

    printf("\n--- forwards to %ls ---\n", System);
    for (i = 0; i < Exports->NumberOfNames; ++i) {
        const char *Name = (const char *) (Base + Names[i]);
        FARPROC Ours = GetProcAddress(Kx, Name);
        if (!Ours) { ++Missing; printf("       missing: %s\n", Name); }
        else if (Ours != GetProcAddress(Module, Name)) { ++Different; printf("       own implementation: %s\n", Name); }
    }
    for (i = 0; Ordinals && i < Exports->NumberOfFunctions; ++i) {
        const char *Number = (const char *) (ULONG_PTR) (Exports->Base + i);
        if (Functions[i] && GetProcAddress(Kx, Number) != GetProcAddress(Module, Number)) {
            ++WrongOrdinal;
            printf("       ordinal %lu differs\n", Exports->Base + i);
        }
    }
    printf("       %lu names\n", Exports->NumberOfNames);
    CHECK(Missing == 0);
    CHECK(Different == Replaced);
    CHECK(WrongOrdinal == 0);
}

///////////////////////////////////////////////////////////////////////////////
// KexDll: lookups in the real NTDLL, which Chromium-based programs use

typedef struct { USHORT Length, MaximumLength; char *Buffer; } ANSI_NAME;
typedef LONG (NTAPI *LOOKUP)(PVOID, const ANSI_NAME *, ULONG, PVOID *);
typedef LONG (NTAPI *LOOKUPEX)(PVOID, const ANSI_NAME *, ULONG, PVOID *, ULONG);

static LONG LookUp(LOOKUP Lookup, HMODULE Module, const char *Name, PVOID *Address)
{
    ANSI_NAME String;
    String.Buffer = (char *) Name;
    String.Length = (USHORT) strlen(Name);
    String.MaximumLength = String.Length + 1;
    *Address = NULL;
    return Lookup(Module, &String, 0, Address);
}

static void TestDeviceFamily(HMODULE Kex)
{
    static const char Name[] = "RtlGetDeviceFamilyInfoEnum";
    static const char *Absent[] = {
        // KexDll has these, but a program with the real NTDLL must go on seeing Windows 7.
        "RtlWaitOnAddress", "RtlAddGrowableFunctionTable", "NtWaitForAlertByThreadId", "NtQueryWnfStateData",
        // Almost the right name
        "RtlGetDeviceFamilyInfoEnu", "RtlGetDeviceFamilyInfoEnumX", "rtlgetdevicefamilyinfoenum", ""
    };
    LOOKUP pLookup = Get(Kex, "KexLdrGetProcedureAddress");
    LOOKUPEX pLookupEx = Get(Kex, "KexLdrGetProcedureAddressEx");
    HMODULE Nt = GetModuleHandleW(L"ntdll.dll");
    VOID (NTAPI *pInfo)(ULONGLONG *, ULONG *, ULONG *);
    PVOID Address = NULL;
    ANSI_NAME String;
    ULONGLONG Info = 0;
    ULONG Family = 0, Form = 0;
    int i;

    if (!pLookup || !pLookupEx) return;
    CHECK(GetProcAddress(Nt, Name) == NULL);        // Windows 7 itself doesn't have it

    CHECK(LookUp(pLookup, Nt, Name, &Address) == 0);
    CHECK(Address != NULL && Address == (PVOID) GetProcAddress(Kex, "KexRtlGetDeviceFamilyInfoEnum"));
    String.Buffer = (char *) Name;
    String.Length = sizeof(Name) - 1;
    String.MaximumLength = sizeof(Name);
    pInfo = NULL;
    CHECK(pLookupEx(Nt, &String, 0, (PVOID *) &pInfo, 0) == 0 && (PVOID) pInfo == Address);
    if (pInfo) {
        pInfo(&Info, &Family, &Form);
        CHECK(Family == 3 && Form == 3 && Info != 0);   // desktop
        Family = 0;
        pInfo(NULL, &Family, NULL);                     // the call of WebView2 leaves out the first one
        CHECK(Family == 3);
        pInfo(NULL, NULL, NULL);
    }

    for (i = 0; i < sizeof(Absent) / sizeof(Absent[0]); ++i) {
        printf("       %s\n", Absent[i]);
        CHECK(LookUp(pLookup, Nt, Absent[i], &Address) < 0 && Address == NULL);
    }
    CHECK(LookUp(pLookup, GetModuleHandleW(L"kernel32.dll"), Name, &Address) < 0 && Address == NULL);
    CHECK(pLookup(Nt, NULL, 0xFFFF, &Address) < 0);     // by number, no name
    CHECK(LookUp(pLookup, Nt, "RtlGetVersion", &Address) == 0 && Address == (PVOID) GetProcAddress(Nt, "RtlGetVersion"));
}

static HMODULE Load(PCWSTR Directory, PCWSTR Name)
{
    WCHAR Path[MAX_PATH];
    HMODULE Module;
    wsprintfW(Path, L"%s\\%s", Directory, Name);
    Module = LoadLibraryExW(Path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!Module) { printf("cannot load %ls: error %lu\n", Path, GetLastError()); ++g_Fail; }
    return Module;
}

int wmain(int argc, WCHAR **argv)
{
    HMODULE Kex, Base, Cryp, User, Mi, Dx, Inet, Net;

    // A crash must end the test, not open a window.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) { printf("usage: webview2-api-test <Kx DLL directory>\n"); return 2; }

    Kex = Load(argv[1], L"KexDll.dll");
    Base = Load(argv[1], L"KxBase.dll");
    Cryp = Load(argv[1], L"KxCryp.dll");
    User = Load(argv[1], L"KxUser.dll");
    Mi = Load(argv[1], L"KxMi.dll");
    Dx = Load(argv[1], L"KxDx.dll");
    Inet = Load(argv[1], L"KxInet.dll");
    Net = Load(argv[1], L"KxNet.dll");
    if (!Kex || !Base || !Cryp || !User || !Mi || !Dx || !Inet || !Net) return 1;

    TestDeviceFamily(Kex);
    TestPackages(Base);
    TestAppState(Base);
    TestClaim(Cryp);
    TestPointer(User);
    TestPowerMode(Mi);
    TestTpm(Mi);
    TestSensorGroup(Mi);
    TestSurfaceHandle(Dx);
    TestCookies(Inet);
    TestForwards(Inet, L"wininet.dll", TRUE, 0);
    TestForwards(Net, L"netapi32.dll", FALSE, 0);
    printf("\n");
    CHECK(GetProcAddress(Net, "NetGetAadJoinInformation") && GetProcAddress(Net, "NetFreeAadJoinInformation"));

    printf("\n%d passed, %d failed, %d skipped\n", g_Pass, g_Fail, g_Skip);
    return g_Fail != 0;
}
