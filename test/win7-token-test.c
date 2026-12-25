// Tests for the constant token handles of newer Windows (KexDll\nttoken.c):
// GetCurrentProcessToken, GetCurrentThreadToken, GetCurrentThreadEffectiveToken.
//
// Usage: win7-token-test.exe <directory with the freshly built Kx DLLs>
// Build and run with test\win7-missing-api-build.cmd (x64 and Win32).

#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <stdio.h>

static int g_Pass, g_Fail;

#define CHECK(x) do { \
    if (x) { ++g_Pass; printf("[PASS] %s\n", #x); } \
    else { DWORD e_ = GetLastError(); ++g_Fail; printf("[FAIL] line %d: %s (last error %lu)\n", __LINE__, #x, e_); } \
    } while (0)

#define PROCESS_TOKEN   ((HANDLE)(LONG_PTR) -4)
#define THREAD_TOKEN    ((HANDLE)(LONG_PTR) -5)
#define EFFECTIVE_TOKEN ((HANDLE)(LONG_PTR) -6)

typedef BOOL (WINAPI *GET)(HANDLE, TOKEN_INFORMATION_CLASS, LPVOID, DWORD, PDWORD);
typedef LONG (NTAPI *QUERY)(HANDLE, TOKEN_INFORMATION_CLASS, PVOID, ULONG, PULONG);

#define NT_NO_TOKEN         ((LONG) 0xC000007C)
#define NT_INVALID_HANDLE   ((LONG) 0xC0000008)
#define NT_BUFFER_TOO_SMALL ((LONG) 0xC0000023)

static BOOL Fails(BOOL Result, DWORD Error) { return !Result && GetLastError() == Error; }

static TOKEN_TYPE TypeOf(GET pGet, HANDLE Token)
{
    TOKEN_TYPE Type = 0;
    DWORD Length;
    return pGet(Token, TokenType, &Type, sizeof(Type), &Length) ? Type : 0;
}

// Both handles must give the same answer, for every kind of information.
static int Differences(GET pGet, HANDLE Constant, HANDLE Real)
{
    static BYTE A[16384], B[16384];
    int Class, Different = 0, Answers = 0;

    for (Class = TokenUser; Class <= TokenLogonSid; ++Class) {
        DWORD LengthA = 0, LengthB = 0, ErrorA, ErrorB;
        BOOL a, b;

        // This makes a new handle each time.
        if (Class == TokenLinkedToken) continue;
        memset(A, 0, sizeof(A));
        memset(B, 0, sizeof(B));
        SetLastError(0); a = pGet(Constant, (TOKEN_INFORMATION_CLASS) Class, A, sizeof(A), &LengthA); ErrorA = GetLastError();
        SetLastError(0); b = pGet(Real, (TOKEN_INFORMATION_CLASS) Class, B, sizeof(B), &LengthB); ErrorB = GetLastError();
        if (a) ++Answers;
        // The buffers contain pointers into themselves, so only lengths are compared here.
        if (a != b || (a ? LengthA != LengthB : ErrorA != ErrorB)) {
            printf("       class %d: %d length %lu error %lu, real handle %d length %lu error %lu\n",
                Class, a, LengthA, ErrorA, b, LengthB, ErrorB);
            ++Different;
        }
    }
    printf("       %d kinds of information answered\n", Answers);
    return Answers < 15 ? -1 : Different;
}

static BOOL SameUser(GET pGet, HANDLE Constant, HANDLE Real)
{
    BYTE A[256], B[256];
    DWORD Length;
    return pGet(Constant, TokenUser, A, sizeof(A), &Length) && pGet(Real, TokenUser, B, sizeof(B), &Length) &&
        EqualSid(((TOKEN_USER *) A)->User.Sid, ((TOKEN_USER *) B)->User.Sid);
}

static BOOL SameToken(GET pGet, HANDLE Constant, HANDLE Real)
{
    TOKEN_STATISTICS A, B;
    DWORD Length;
    return pGet(Constant, TokenStatistics, &A, sizeof(A), &Length) && pGet(Real, TokenStatistics, &B, sizeof(B), &Length) &&
        A.TokenId.LowPart == B.TokenId.LowPart && A.TokenId.HighPart == B.TokenId.HighPart;
}

static void TestGet(GET pGet)
{
    SECURITY_IMPERSONATION_LEVEL Level = SecurityAnonymous;
    HANDLE Real, Thread, Closed;
    DWORD Id, Session, RealSession, Length, Before, After;
    int i, Bad;

    CHECK(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_QUERY_SOURCE | TOKEN_DUPLICATE, &Real));
    CHECK(ProcessIdToSessionId(GetCurrentProcessId(), &Id));

    // What PdfCraft asks for.
    Session = RealSession = 0xFFFF;
    CHECK(pGet(PROCESS_TOKEN, TokenSessionId, &Session, sizeof(Session), &Length) && Length == sizeof(Session));
    CHECK(Session == Id);
    CHECK(pGet(EFFECTIVE_TOKEN, TokenSessionId, &Session, sizeof(Session), &Length) && Session == Id);
    CHECK(pGet(Real, TokenSessionId, &RealSession, sizeof(RealSession), &Length) && RealSession == Id);

    printf("not impersonating\n");
    CHECK(Differences(pGet, PROCESS_TOKEN, Real) == 0);
    CHECK(Differences(pGet, EFFECTIVE_TOKEN, Real) == 0);
    CHECK(SameUser(pGet, PROCESS_TOKEN, Real));
    CHECK(TypeOf(pGet, PROCESS_TOKEN) == TokenPrimary && TypeOf(pGet, EFFECTIVE_TOKEN) == TokenPrimary);
    CHECK(Fails(pGet(THREAD_TOKEN, TokenSessionId, &Session, sizeof(Session), &Length), ERROR_NO_TOKEN));

    printf("impersonating\n");
    // At this level the thread itself may not open anything.
    CHECK(ImpersonateSelf(SecurityIdentification));
    CHECK(OpenThreadToken(GetCurrentThread(), TOKEN_QUERY | TOKEN_QUERY_SOURCE, TRUE, &Thread));
    CHECK(TypeOf(pGet, THREAD_TOKEN) == TokenImpersonation);
    CHECK(TypeOf(pGet, EFFECTIVE_TOKEN) == TokenImpersonation);
    CHECK(TypeOf(pGet, PROCESS_TOKEN) == TokenPrimary);
    // Reading the process token must not change whom the thread impersonates.
    CHECK(SameToken(pGet, THREAD_TOKEN, Thread));
    CHECK(pGet(THREAD_TOKEN, TokenImpersonationLevel, &Level, sizeof(Level), &Length) && Level == SecurityIdentification);
    CHECK(Differences(pGet, PROCESS_TOKEN, Real) == 0);
    CHECK(Differences(pGet, THREAD_TOKEN, Thread) == 0);
    CHECK(Differences(pGet, EFFECTIVE_TOKEN, Thread) == 0);
    CHECK(RevertToSelf());
    CloseHandle(Thread);
    CHECK(Fails(pGet(THREAD_TOKEN, TokenSessionId, &Session, sizeof(Session), &Length), ERROR_NO_TOKEN));

    printf("sizes and errors\n");
    Length = 0;
    CHECK(Fails(pGet(PROCESS_TOKEN, TokenUser, NULL, 0, &Length), ERROR_INSUFFICIENT_BUFFER) && Length > sizeof(TOKEN_USER));
    CHECK(Fails(pGet(PROCESS_TOKEN, (TOKEN_INFORMATION_CLASS) 9999, &Session, sizeof(Session), &Length), ERROR_INVALID_PARAMETER));
    for (i = 0, Bad = 0; i < 6; ++i) {
        static const LONG_PTR Other[] = { 0, -1, -2, -3, -7, -8 };
        if (!Fails(pGet((HANDLE) Other[i], TokenSessionId, &Session, sizeof(Session), &Length), ERROR_INVALID_HANDLE)) {
            printf("       handle %d: error %lu\n", (int) Other[i], GetLastError());
            ++Bad;
        }
    }
    CHECK(Bad == 0);
    CHECK(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &Closed) && CloseHandle(Closed));
    CHECK(Fails(pGet(Closed, TokenSessionId, &Session, sizeof(Session), &Length), ERROR_INVALID_HANDLE));

    printf("an anonymous thread\n");
    CHECK(ImpersonateAnonymousToken(GetCurrentThread()));
    CHECK(SameToken(pGet, PROCESS_TOKEN, Real) && SameUser(pGet, PROCESS_TOKEN, Real));
    CHECK(TypeOf(pGet, THREAD_TOKEN) == TokenImpersonation && !SameUser(pGet, THREAD_TOKEN, Real));
    CHECK(RevertToSelf());

    printf("nothing stays open\n");
    ImpersonateSelf(SecurityIdentification);
    GetProcessHandleCount(GetCurrentProcess(), &Before);
    for (i = 0; i < 1000; ++i) pGet(PROCESS_TOKEN, TokenSessionId, &Session, sizeof(Session), &Length);
    GetProcessHandleCount(GetCurrentProcess(), &After);
    CHECK(After == Before);
    RevertToSelf();
    GetProcessHandleCount(GetCurrentProcess(), &Before);
    for (i = 0; i < 1000; ++i) {
        pGet(PROCESS_TOKEN, TokenSessionId, &Session, sizeof(Session), &Length);
        pGet(EFFECTIVE_TOKEN, TokenSource, &Session, sizeof(Session), &Length);     // fails: too small
        pGet(THREAD_TOKEN, TokenSessionId, &Session, sizeof(Session), &Length);     // fails: no token
    }
    GetProcessHandleCount(GetCurrentProcess(), &After);
    CHECK(After == Before);
    CloseHandle(Real);
}

static void TestQuery(QUERY pQuery)
{
    DWORD Id, Session = 0xFFFF;
    ULONG Length = 0;
    TOKEN_SOURCE Source;

    ProcessIdToSessionId(GetCurrentProcessId(), &Id);
    CHECK(pQuery(PROCESS_TOKEN, TokenSessionId, &Session, sizeof(Session), &Length) == 0 && Session == Id);
    CHECK(pQuery(EFFECTIVE_TOKEN, TokenSessionId, &Session, sizeof(Session), &Length) == 0 && Session == Id);
    CHECK(pQuery(THREAD_TOKEN, TokenSessionId, &Session, sizeof(Session), &Length) == NT_NO_TOKEN);
    CHECK(pQuery(PROCESS_TOKEN, TokenSource, &Source, sizeof(Source), &Length) == 0);
    CHECK(pQuery(PROCESS_TOKEN, TokenUser, NULL, 0, &Length) == NT_BUFFER_TOO_SMALL && Length > sizeof(TOKEN_USER));
    CHECK(pQuery((HANDLE)(LONG_PTR) -7, TokenSessionId, &Session, sizeof(Session), &Length) == NT_INVALID_HANDLE);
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
    HMODULE Base, Advapi, Nt;
    GET pGet;
    QUERY pQuery;
    DWORD Session, Length;

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) { printf("usage: win7-token-test <Kx DLL directory>\n"); return 2; }

    // If this passes, the tests below say nothing about VxKex.
    printf("--- Windows itself ---\n");
    if (LOBYTE(LOWORD(GetVersion())) == 6 && HIBYTE(LOWORD(GetVersion())) == 1) {
        CHECK(Fails(GetTokenInformation(PROCESS_TOKEN, TokenSessionId, &Session, sizeof(Session), &Length), ERROR_INVALID_HANDLE));
    }

    Base = Load(argv[1], L"KxBase.dll");
    Advapi = Load(argv[1], L"KxAdvapi.dll");
    Nt = Load(argv[1], L"KxNt.dll");
    if (!Base || !Advapi || !Nt) return 1;

    printf("\n--- GetTokenInformation ---\n");
    pGet = (GET) GetProcAddress(Base, "GetTokenInformation");
    CHECK(pGet != NULL);
    CHECK(GetProcAddress(Advapi, "GetTokenInformation") == (FARPROC) pGet);
    if (pGet) TestGet(pGet);

    printf("\n--- NtQueryInformationToken ---\n");
    pQuery = (QUERY) GetProcAddress(Nt, "NtQueryInformationToken");
    CHECK(pQuery != NULL);
    CHECK(GetProcAddress(Nt, "ZwQueryInformationToken") == (FARPROC) pQuery);
    if (pQuery) TestQuery(pQuery);

    printf("\n%d passed, %d failed\n", g_Pass, g_Fail);
    return g_Fail != 0;
}
