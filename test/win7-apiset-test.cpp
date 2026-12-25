// Tests for the DLL redirect table (KexDll\redirects.h), above all for the
// API sets which PowerShell 7 needs for Get-Acl, Set-Acl, Restart-Computer etc.
//
// Usage: win7-apiset-test.exe <directory with the freshly built Kx DLLs>
//        win7-apiset-test.exe /installed
//
// The first form looks the names up in the table itself, like KexDll does. The
// second one loads the DLLs by their API set names, so it needs an installed
// VxKex which is enabled for the program that starts the test.
// Build and run with test\win7-missing-api-build.cmd (x64 and Win32).

#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <ntsecapi.h>
#include <aclapi.h>
#include <winsafer.h>
#include <stdio.h>

#define STATIC static
#define _L(s) L##s
#define RTL_CONSTANT_STRING(s) { sizeof(s) - sizeof((s)[0]), sizeof(s), s }
#include "..\KexDll\redirects.h"

static int g_Pass, g_Fail;
static BOOL g_Installed;
static const WCHAR *g_Directory;

#define CHECK(x) do { \
    if (x) { ++g_Pass; printf("[PASS] %s\n", #x); } \
    else { DWORD e_ = GetLastError(); ++g_Fail; printf("[FAIL] line %d: %s (last error %lu)\n", __LINE__, #x, e_); } \
    } while (0)

// The same rules as in KexpLookupDllRewriteEntry, for a name without ".dll".
static const WCHAR *Lookup(const WCHAR *Name)
{
    int Length = lstrlenW(Name), i;

    if (!_wcsnicmp(Name, L"api-", 4) || !_wcsnicmp(Name, L"ext-", 4)) Length -= 7;
    for (i = 0; i < ARRAYSIZE(DllRedirects); ++i) {
        const UNICODE_STRING *Key = &DllRedirects[i][0];
        if (Key->Length == Length * sizeof(WCHAR) && !_wcsnicmp(Key->Buffer, Name, Length)) return DllRedirects[i][1].Buffer;
    }
    return NULL;
}

static HMODULE LoadTarget(const WCHAR *Target)
{
    WCHAR Path[MAX_PATH];
    HMODULE Module;
    wsprintfW(Path, L"%s\\%s.dll", g_Directory, Target);
    Module = LoadLibraryExW(Path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!Module) printf("cannot load %ls: error %lu\n", Path, GetLastError());
    return Module;
}

// Loads the DLL which an application gets for this API set name.
static HMODULE LoadApiSet(const WCHAR *Name, const WCHAR *Expected)
{
    const WCHAR *Target = Lookup(Name);
    HMODULE Module;

    printf("\n--- %ls -> %ls ---\n", Name, Target ? Target : L"(nothing)");
    CHECK(Target && !lstrcmpiW(Target, Expected));
    if (!Target) return NULL;
    if (g_Installed) {
        WCHAR File[MAX_PATH], Path[MAX_PATH] = L"", *Base;
        wsprintfW(File, L"%s.dll", Name);
        Module = LoadLibraryW(File);
        GetModuleFileNameW(Module, Path, MAX_PATH);
        Base = wcsrchr(Path, L'\\');
        wsprintfW(File, L"%s.dll", Expected);
        CHECK(Module && Base && !lstrcmpiW(Base + 1, File));
    } else {
        Module = LoadTarget(Target);
        CHECK(Module != NULL);
    }
    return Module;
}

// Declares a pointer with the type of the function, and gets its address.
#define GET(m, f) decltype(&f) p##f = (decltype(&f)) GetProcAddress(m, #f); CHECK(p##f != NULL); if (!p##f) return

static void TestTable(void)
{
    int i, j, Duplicates = 0, TooLong = 0;

    printf("--- the table: %d entries ---\n", (int) ARRAYSIZE(DllRedirects));
    for (i = 0; i < ARRAYSIZE(DllRedirects); ++i) {
        const UNICODE_STRING *Key = &DllRedirects[i][0], *Value = &DllRedirects[i][1];
        BOOL ApiSet = !_wcsnicmp(Key->Buffer, L"api-", 4) || !_wcsnicmp(Key->Buffer, L"ext-", 4);

        for (j = 0; j < i; ++j) {
            if (!lstrcmpiW(Key->Buffer, DllRedirects[j][0].Buffer)) { ++Duplicates; printf("       twice: %ls\n", Key->Buffer); }
        }
        // The new name is written over the old one, "<key>[-lX-Y-Z].dll".
        if (Value->Length / sizeof(WCHAR) > Key->Length / sizeof(WCHAR) + (ApiSet ? 7 : 0) + 4) {
            ++TooLong;
            printf("       too long: %ls -> %ls\n", Key->Buffer, Value->Buffer);
        }
    }
    CHECK(Duplicates == 0);
    CHECK(TooLong == 0);
    CHECK(Lookup(L"api-ms-win-core-no-such-set-l1-1-0") == NULL);
}

// The whole of advapi32 is redirected for api-ms-win-downlevel-advapi32, so
// kxadvapi must not have fewer functions than advapi32.
static void TestAllOfAdvapi(HMODULE Kx)
{
    BYTE *Base = (BYTE *) LoadLibraryW(L"C:\\Windows\\System32\\advapi32.dll");
    IMAGE_NT_HEADERS *Nt = (IMAGE_NT_HEADERS *) (Base + ((IMAGE_DOS_HEADER *) Base)->e_lfanew);
    IMAGE_EXPORT_DIRECTORY *Exports = (IMAGE_EXPORT_DIRECTORY *) (Base + Nt->OptionalHeader.DataDirectory[0].VirtualAddress);
    DWORD *Names = (DWORD *) (Base + Exports->AddressOfNames), i, Missing = 0;

    for (i = 0; i < Exports->NumberOfNames; ++i) {
        const char *Name = (const char *) (Base + Names[i]);
        if (!GetProcAddress(Kx, Name)) { ++Missing; printf("       missing: %s\n", Name); }
    }
    printf("       %lu functions of advapi32 looked up\n", Exports->NumberOfNames);
    CHECK(Exports->NumberOfNames > 700 && Missing == 0);
}

static HANDLE g_Token;

static void TestProcessSecurity(void)
{
    HMODULE m = LoadApiSet(L"api-ms-win-core-processsecurity-l1-1-0", L"kxbase");
    HANDLE Thread = NULL;
    if (!m) return;
    {
        GET(m, OpenProcessToken);
        GET(m, OpenThreadToken);
        GET(m, SetThreadToken);
        CHECK(pOpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_ADJUST_PRIVILEGES, &g_Token) && g_Token);
        // This thread doesn't impersonate anybody.
        CHECK(!pOpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &Thread) && GetLastError() == ERROR_NO_TOKEN);
        CHECK(pSetThreadToken(NULL, NULL));
    }
}

// What Restart-Computer and Stop-Computer do before they call the system.
static void TestDownlevelAdvapi(void)
{
    HMODULE m = LoadApiSet(L"api-ms-win-downlevel-advapi32-l1-1-1", L"kxadvapi");
    HMODULE m4 = LoadApiSet(L"api-ms-win-downlevel-advapi32-l4-1-0", L"kxadvapi");
    PRIVILEGE_SET Set = {1, PRIVILEGE_SET_ALL_NECESSARY};
    TOKEN_PRIVILEGES New = {1}, Old;
    HANDLE Token = NULL;
    DWORD Length;
    BOOL Has = FALSE;
    if (!m || !m4) return;
    {
        GET(m, OpenProcessToken);
        GET(m, PrivilegeCheck);
        GET(m, AdjustTokenPrivileges);
        GET(m4, LookupPrivilegeValueW);
        CHECK(pOpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_ADJUST_PRIVILEGES, &Token));
        CHECK(pLookupPrivilegeValueW(NULL, SE_SHUTDOWN_NAME, &New.Privileges[0].Luid) && New.Privileges[0].Luid.LowPart == 19);
        New.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        CHECK(pAdjustTokenPrivileges(Token, FALSE, &New, sizeof(Old), &Old, &Length) && GetLastError() == ERROR_SUCCESS);
        Set.Privilege[0].Luid = New.Privileges[0].Luid;
        CHECK(pPrivilegeCheck(Token, &Set, &Has) && Has);
        if (Old.PrivilegeCount) CHECK(pAdjustTokenPrivileges(Token, FALSE, &Old, 0, NULL, NULL));
        CloseHandle(Token);
    }
    TestAllOfAdvapi(m);
}

static void TestLogon(void)
{
    HMODULE m = LoadApiSet(L"api-ms-win-security-cpwl-l1-1-0", L"kxadvapi");
    STARTUPINFOW Startup = {sizeof(Startup)};
    PROCESS_INFORMATION Process = {0};
    WCHAR Command[] = L"cmd.exe /c exit";
    if (!m) return;
    {
        GET(m, CreateProcessWithLogonW);
        // There is no such user, so the call must reach the system and be refused there.
        CHECK(!pCreateProcessWithLogonW(L"vxkex-no-such-user", L".", L"x", 0, NULL, Command, CREATE_NO_WINDOW, NULL, NULL, &Startup, &Process) &&
            GetLastError() == ERROR_LOGON_FAILURE);
    }
}

static void TestLsa(void)
{
    HMODULE m = LoadApiSet(L"api-ms-win-security-lsapolicy-l1-1-0", L"kxadvapi");
    LSA_OBJECT_ATTRIBUTES Attributes = {sizeof(Attributes)};
    POLICY_ACCOUNT_DOMAIN_INFO *Info = NULL;
    LSA_HANDLE Policy = NULL;
    if (!m) return;
    {
        GET(m, LsaOpenPolicy);
        GET(m, LsaQueryInformationPolicy);
        GET(m, LsaFreeMemory);
        GET(m, LsaClose);
        CHECK(pLsaOpenPolicy(NULL, &Attributes, POLICY_VIEW_LOCAL_INFORMATION, &Policy) == 0);
        CHECK(pLsaQueryInformationPolicy(Policy, PolicyAccountDomainInformation, (PVOID *) &Info) == 0 && Info && IsValidSid(Info->DomainSid));
        CHECK(pLsaFreeMemory(Info) == 0);
        CHECK(pLsaClose(Policy) == 0);
    }
}

// What Get-Acl and Set-Acl do.
static void TestFileSecurity(void)
{
    HMODULE m = LoadApiSet(L"api-ms-win-security-provider-l1-1-0", L"kxadvapi");
    WCHAR Directory[MAX_PATH], Path[MAX_PATH];
    BYTE Everyone[SECURITY_MAX_SID_SIZE];
    DWORD Size = sizeof(Everyone), i, Found = 0;
    PSECURITY_DESCRIPTOR Descriptor = NULL, Again = NULL;
    EXPLICIT_ACCESSW Access = {FILE_GENERIC_READ, GRANT_ACCESS, NO_INHERITANCE};
    PACL Acl = NULL, NewAcl = NULL;
    PSID Owner = NULL;
    if (!m) return;
    {
        GET(m, GetNamedSecurityInfoW);
        GET(m, SetNamedSecurityInfoW);
        GetTempPathW(MAX_PATH, Directory);
        // This fails if the program runs from a directory with a low integrity label.
        CHECK(GetTempFileNameW(Directory, L"acl", 0, Path) != 0);
        CHECK(pGetNamedSecurityInfoW(Path, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, &Owner, NULL, &Acl, NULL, &Descriptor) == 0);
        CHECK(Owner && IsValidSid(Owner) && Acl && IsValidAcl(Acl));
        CreateWellKnownSid(WinWorldSid, NULL, Everyone, &Size);
        Access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
        Access.Trustee.ptstrName = (PWSTR) Everyone;
        CHECK(SetEntriesInAclW(1, &Access, Acl, &NewAcl) == 0);
        CHECK(pSetNamedSecurityInfoW(Path, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, NULL, NULL, NewAcl, NULL) == 0);
        CHECK(pGetNamedSecurityInfoW(Path, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, NULL, NULL, &Acl, NULL, &Again) == 0);
        for (i = 0; Acl && i < Acl->AceCount; ++i) {
            ACCESS_ALLOWED_ACE *Ace;
            if (GetAce(Acl, i, (void **) &Ace) && Ace->Header.AceType == ACCESS_ALLOWED_ACE_TYPE &&
                EqualSid(&Ace->SidStart, Everyone) && Ace->Mask == FILE_GENERIC_READ) ++Found;
        }
        CHECK(Found == 1);
        LocalFree(NewAcl); LocalFree(Descriptor); LocalFree(Again);
        CHECK(DeleteFileW(Path));
    }
}

static void TestSafer(void)
{
    HMODULE m = LoadApiSet(L"ext-ms-win-advapi32-safer-l1-1-0", L"kxadvapi");
    SAFER_LEVEL_HANDLE Level = NULL;
    if (!m) return;
    {
        GET(m, SaferCreateLevel);
        GET(m, SaferCloseLevel);
        CHECK(pSaferCreateLevel(SAFER_SCOPEID_USER, SAFER_LEVELID_NORMALUSER, SAFER_LEVEL_OPEN, &Level, NULL) && Level);
        CHECK(pSaferCloseLevel(Level));
    }
}

static void TestComm(void)
{
    HMODULE m = LoadApiSet(L"api-ms-win-core-comm-l1-1-1", L"kxbase");
    DCB State = {sizeof(State)};
    if (!m) return;
    {
        GET(m, GetCommState);
        GET(m, SetCommTimeouts);
        // No serial port is needed: the system must refuse the handle.
        CHECK(!pGetCommState(INVALID_HANDLE_VALUE, &State) && GetLastError() == ERROR_INVALID_HANDLE);
    }
}

static void TestUser(void)
{
    HMODULE m;
    HWND Window = CreateWindowExW(0, L"STATIC", L"12345", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
    DWORD_PTR Result = 0;
    INPUT Input = {0};
    HDC Dc;

    m = LoadApiSet(L"ext-ms-win-ntuser-dc-access-ext-l1-1-0", L"kxuser");
    if (m) {
        GET(m, GetDC);
        GET(m, ReleaseDC);
        Dc = pGetDC(Window);
        CHECK(Dc != NULL);
        CHECK(pReleaseDC(Window, Dc) == 1);
    }
    m = LoadApiSet(L"ext-ms-win-ntuser-keyboard-l1-2-1", L"kxuser");
    if (m) {
        GET(m, SendInput);
        // A wrong size, so that no key is really pressed.
        CHECK(pSendInput(1, &Input, 1) == 0 && GetLastError() == ERROR_INVALID_PARAMETER);
    }
    m = LoadApiSet(L"ext-ms-win-rtcore-ntuser-window-ext-l1-1-0", L"kxuser");
    if (m) {
        GET(m, SendMessageTimeoutW);
        CHECK(pSendMessageTimeoutW(Window, WM_GETTEXTLENGTH, 0, 0, SMTO_NORMAL, 1000, &Result) && Result == 5);
    }
    DestroyWindow(Window);
}

int wmain(int argc, WCHAR **argv)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) { printf("usage: win7-apiset-test <Kx DLL directory> | /installed\n"); return 2; }
    g_Installed = !lstrcmpiW(argv[1], L"/installed");
    g_Directory = argv[1];

    TestTable();
    TestProcessSecurity();
    TestDownlevelAdvapi();
    TestLogon();
    TestLsa();
    TestFileSecurity();
    TestSafer();
    TestComm();
    TestUser();

    printf("\n%d passed, %d failed\n", g_Pass, g_Fail);
    return g_Fail != 0;
}