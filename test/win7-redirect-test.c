//
// Checks an INSTALLED VxKex: this program imports the 13 functions from the
// system DLLs which export them on Windows 10 (kernel32, user32, shcore,
// windows.data.pdf, comctl32), like a real application does. It can't even
// start on Windows 7 unless VxKex redirects these imports.
//
// Every function is called once and its effect is checked. The detailed tests
// of the implementations are in win7-missing-api-test.c, win7-pdf-test.c and
// win7-taskdlg-test.c.
//
// Build it with win7-redirect-build.cmd (through WMI), then run it from
// a program for which VxKex is enabled. Exit code 0: everything works.
//
// The same file is compiled with STUB_xxx to create the import libraries,
// because the Windows 7 SDK doesn't have them.
//

#define _WIN32_WINNT 0x0601
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <dxgi.h>
#include <commctrl.h>
#include <stdio.h>

#if defined(STUB_KERNEL32)

BOOL WINAPI IsNativeVhdBoot(PBOOL a) { return FALSE; }
HRESULT WINAPI GetDiskSpaceInformationW(PCWSTR a, PVOID b) { return 0; }
BOOL WINAPI CheckTokenCapability(HANDLE a, PSID b, PBOOL c) { return FALSE; }

#elif defined(STUB_USER32)

int WINAPI SetThreadDpiHostingBehavior(int a) { return 0; }
int WINAPI GetThreadDpiHostingBehavior(void) { return 0; }
int WINAPI GetWindowDpiHostingBehavior(HWND a) { return 0; }
BOOL WINAPI SetDialogDpiChangeBehavior(HWND a, int b, int c) { return FALSE; }
int WINAPI GetDialogDpiChangeBehavior(HWND a) { return 0; }
BOOL WINAPI InheritWindowMonitor(HWND a, HWND b) { return FALSE; }

#elif defined(STUB_SHCORE)

HRESULT WINAPI CreateRandomAccessStreamOnFile(PCWSTR a, DWORD b, REFIID c, void **d) { return 0; }

#elif defined(STUB_PDF)

HRESULT WINAPI PdfCreateRenderer(IDXGIDevice *a, void **b) { return 0; }

#else

// The names of the members are the ones of the Windows 10 SDK.
typedef struct {
    ULONGLONG ActualTotalAllocationUnits, ActualAvailableAllocationUnits, ActualPoolUnavailableAllocationUnits;
    ULONGLONG CallerTotalAllocationUnits, CallerAvailableAllocationUnits, CallerPoolUnavailableAllocationUnits;
    ULONGLONG UsedAllocationUnits, TotalReservedAllocationUnits, VolumeStorageReserveAllocationUnits;
    ULONGLONG AvailableCommittedAllocationUnits, PoolAvailableAllocationUnits;
    DWORD SectorsPerAllocationUnit, BytesPerSector;
} SPACE;

__declspec(dllimport) BOOL WINAPI IsNativeVhdBoot(PBOOL);
__declspec(dllimport) HRESULT WINAPI GetDiskSpaceInformationW(PCWSTR, SPACE *);
__declspec(dllimport) BOOL WINAPI CheckTokenCapability(HANDLE, PSID, PBOOL);
__declspec(dllimport) int WINAPI SetThreadDpiHostingBehavior(int);
__declspec(dllimport) int WINAPI GetThreadDpiHostingBehavior(void);
__declspec(dllimport) int WINAPI GetWindowDpiHostingBehavior(HWND);
__declspec(dllimport) BOOL WINAPI SetDialogDpiChangeBehavior(HWND, int, int);
__declspec(dllimport) int WINAPI GetDialogDpiChangeBehavior(HWND);
__declspec(dllimport) BOOL WINAPI InheritWindowMonitor(HWND, HWND);
__declspec(dllimport) HRESULT WINAPI CreateRandomAccessStreamOnFile(PCWSTR, DWORD, REFIID, void **);
__declspec(dllimport) HRESULT WINAPI PdfCreateRenderer(IDXGIDevice *, void **);

DEFINE_GUID(G_RandomAccessStream, 0x905A0FE1, 0xBC53, 0x11DF, 0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA);

static int g_Pass, g_Fail;
#define CHECK(x) do { if (x) { ++g_Pass; printf("[PASS] %s\n", #x); } \
    else { ++g_Fail; printf("[FAIL] line %d: %s\n", __LINE__, #x); } } while (0)

// Which file really contains the function?
static void Where(const char *Name, void *Function)
{
    HMODULE Module = NULL;
    WCHAR Path[MAX_PATH] = L"?";
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (PCWSTR) Function, &Module);
    GetModuleFileNameW(Module, Path, MAX_PATH);
    printf("\n== %s: %ls\n", Name, Path);
}
#define WHERE(f) Where(#f, (void *) f)

static HRESULT CALLBACK DialogCallback(HWND Window, UINT Message, WPARAM w, LPARAM l, LONG_PTR Data)
{
    if (Message == TDN_CREATED) PostMessageW(Window, TDM_CLICK_BUTTON, (WPARAM) Data, 0);
    return S_OK;
}

// TaskDialog has no callback, so another thread closes it.
static DWORD WINAPI Closer(void *Parameter)
{
    int i;
    for (i = 0; i < 200; ++i) {
        HWND Window = FindWindowW(L"#32770", (PCWSTR) Parameter);
        if (Window && IsWindowVisible(Window)) { PostMessageW(Window, TDM_CLICK_BUTTON, IDYES, 0); return 0; }
        Sleep(50);
    }
    printf("the dialog box did not appear\n");
    ExitProcess(3);
}

int wmain(void)
{
    BOOL Value;
    SPACE Space = {0};
    ULARGE_INTEGER Free, Total;
    BYTE Sid[SECURITY_MAX_SID_SIZE];
    DWORD Size = sizeof(Sid), Written;
    HWND Window, Other;
    WCHAR Path[MAX_PATH];
    HANDLE File, Thread;
    IUnknown *Stream = NULL, *Renderer = NULL;
    ULONGLONG Length = 0;
    ID3D11Device *Device = NULL;
    IDXGIDevice *Dxgi = NULL;
    TASKDIALOG_BUTTON Button = {1234, L"Test"};
    TASKDIALOGCONFIG Config = {sizeof(Config)};
    int Result;

    setvbuf(stdout, NULL, _IONBF, 0);
    printf("%u-bit test\n", (unsigned) sizeof(void *) * 8);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    WHERE(IsNativeVhdBoot);
    Value = 77;
    CHECK(IsNativeVhdBoot(&Value) && (Value == FALSE || Value == TRUE));

    WHERE(GetDiskSpaceInformationW);
    CHECK(GetDiskSpaceInformationW(L"C:\\", &Space) == S_OK);
    GetDiskFreeSpaceExW(L"C:\\", NULL, &Total, &Free);
    CHECK(Space.ActualTotalAllocationUnits * Space.SectorsPerAllocationUnit * Space.BytesPerSector == Total.QuadPart);

    WHERE(CheckTokenCapability);
    CreateWellKnownSid(WinWorldSid, NULL, Sid, &Size);
    Value = 77;
    CHECK(CheckTokenCapability(NULL, Sid, &Value) && (Value == FALSE || Value == TRUE));

    WHERE(SetThreadDpiHostingBehavior);
    CHECK(SetThreadDpiHostingBehavior(1) == 0);
    WHERE(GetThreadDpiHostingBehavior);
    CHECK(GetThreadDpiHostingBehavior() == 1);
    Window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
    CHECK(SetThreadDpiHostingBehavior(0) == 1);
    Other = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
    WHERE(GetWindowDpiHostingBehavior);
    CHECK(GetWindowDpiHostingBehavior(Window) == 1 && GetWindowDpiHostingBehavior(Other) == 0);
    WHERE(InheritWindowMonitor);
    CHECK(InheritWindowMonitor(Window, Other));
    CHECK(!InheritWindowMonitor(Window, (HWND) (ULONG_PTR) 0x1234));
    DestroyWindow(Window);
    DestroyWindow(Other);
    // A real dialog box, because the function may refuse other windows.
    Window = CreateWindowExW(0, (PCWSTR) (ULONG_PTR) 32770, L"", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
    WHERE(SetDialogDpiChangeBehavior);
    CHECK(SetDialogDpiChangeBehavior(Window, 7, 2));
    WHERE(GetDialogDpiChangeBehavior);
    CHECK(GetDialogDpiChangeBehavior(Window) == 2);
    DestroyWindow(Window);

    WHERE(CreateRandomAccessStreamOnFile);
    GetModuleFileNameW(NULL, Path, MAX_PATH);
    lstrcatW(Path, L".tmp");
    File = CreateFileW(Path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    WriteFile(File, "0123456789", 10, &Written, NULL);
    CloseHandle(File);
    CHECK(CreateRandomAccessStreamOnFile(Path, 0, &G_RandomAccessStream, (void **) &Stream) == S_OK && Stream);
    if (Stream) {
        // IRandomAccessStream::get_Size follows the 6 methods of IInspectable.
        typedef HRESULT (STDMETHODCALLTYPE *PFN_SIZE)(void *, ULONGLONG *);
        CHECK((*(PFN_SIZE **) Stream)[6](Stream, &Length) == S_OK && Length == 10);
        CHECK(IUnknown_Release(Stream) == 0);
    }
    CHECK(DeleteFileW(Path));

    WHERE(PdfCreateRenderer);
    SetEnvironmentVariableW(L"VXKEX_D3D11_WARP_FALLBACK", L"1");
    CHECK(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &Device, NULL, NULL) == S_OK);
    if (Device) {
        ID3D11Device_QueryInterface(Device, &IID_IDXGIDevice, (void **) &Dxgi);
        CHECK(PdfCreateRenderer(Dxgi, (void **) &Renderer) == S_OK && Renderer);
        if (Renderer) CHECK(IUnknown_Release(Renderer) == 0);
        IDXGIDevice_Release(Dxgi);
        ID3D11Device_Release(Device);
    }

    WHERE(TaskDialogIndirect);
    Config.pButtons = &Button; Config.cButtons = 1; Config.pszContent = L"Test";
    Config.pfCallback = DialogCallback; Config.lpCallbackData = 1234;
    Result = 0;
    CHECK(TaskDialogIndirect(&Config, &Result, NULL, NULL) == S_OK && Result == 1234);

    WHERE(TaskDialog);
    Thread = CreateThread(NULL, 0, Closer, L"VxKex redirect test", 0, NULL);
    Result = 0;
    CHECK(TaskDialog(NULL, NULL, L"VxKex redirect test", L"Test", L"Test", TDCBF_YES_BUTTON | TDCBF_NO_BUTTON, NULL, &Result) == S_OK && Result == IDYES);
    WaitForSingleObject(Thread, INFINITE);

    printf("\n%d passed, %d failed\n", g_Pass, g_Fail);
    return g_Fail ? 1 : 0;
}

#endif
