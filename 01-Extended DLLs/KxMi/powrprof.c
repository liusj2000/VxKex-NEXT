#include "buildcfg.h"
#include "kxmip.h"

KXMIAPI POWER_PLATFORM_ROLE WINAPI PowerDeterminePlatformRoleEx(
	IN	ULONG	Version)
{
	return PowerDeterminePlatformRole();
}

//
// Note: It is technically possible to make these work on Windows 7.
// However, it seems unlikely that applications actually use these in a
// useful manner, so they are stubbed for now.
//

KXMIAPI ULONG WINAPI PowerRegisterSuspendResumeNotification(
	IN	ULONG			Flags,
	IN	HANDLE			Recipient,
	OUT	PHPOWERNOTIFY	RegistrationHandle)
{
	KexLogWarningEvent(L"Unimplemented API PowerRegisterSuspendResumeNotification called");
	KexDebugCheckpoint();

	if (Flags != DEVICE_NOTIFY_CALLBACK) {
		return RtlNtStatusToDosError(STATUS_INVALID_PARAMETER);
	}

	return RtlNtStatusToDosError(STATUS_NOT_SUPPORTED);
}

KXMIAPI ULONG WINAPI PowerUnregisterSuspendResumeNotification(
	IN OUT	HPOWERNOTIFY	RegistrationHandle)
{
	KexLogWarningEvent(L"Unimplemented API PowerUnregisterSuspendResumeNotification called");
	KexDebugCheckpoint();

	return RtlNtStatusToDosError(STATUS_NOT_SUPPORTED);
}

//
// Effective power mode (Windows 10). Windows 7 has no power slider. The type
// ("personality") of the active power plan takes its place:
//
//     power saver          better battery
//     balanced             balanced
//     high performance     high performance
//
// Battery saver, maximum performance, game mode and mixed reality don't exist in
// Windows 7 and are never reported.
//
// Windows 7 sends power notifications only to windows and services, not to
// callback functions. Each registration therefore has a thread with a hidden
// window. The thread calls the application. Windows sends the current value as
// soon as the window is registered, and after that every change.
//

typedef enum _EFFECTIVE_POWER_MODE {
	EffectivePowerModeBatterySaver,
	EffectivePowerModeBetterBattery,
	EffectivePowerModeBalanced,
	EffectivePowerModeHighPerformance,
	EffectivePowerModeMaxPerformance,
	EffectivePowerModeGameMode,
	EffectivePowerModeMixedReality
} TYPEDEF_TYPE_NAME(EFFECTIVE_POWER_MODE);

#define EFFECTIVE_POWER_MODE_V1 1
#define EFFECTIVE_POWER_MODE_V2 2
#define EFFECTIVE_POWER_MODE_NONE ((EFFECTIVE_POWER_MODE) -1)

#ifndef GWLP_USERDATA
#  define GWLP_USERDATA (-21)
#endif

typedef VOID (WINAPI *PEFFECTIVE_POWER_MODE_CALLBACK) (
	IN	EFFECTIVE_POWER_MODE	Mode,
	IN	PVOID					Context);

typedef struct _POWER_MODE_REGISTRATION {
	LIST_ENTRY						ListEntry;
	PEFFECTIVE_POWER_MODE_CALLBACK	Callback;
	PVOID							Context;
	EFFECTIVE_POWER_MODE			LastMode;
	HMODULE							KxMiModule;		// keeps the code of the thread loaded
	HWND							Window;
	ULONG							ThreadId;
	ULONG							Error;
	HANDLE							Ready;			// the window exists, or Error is set
	HANDLE							Start;			// the callback may be called
	HANDLE							Finished;		// the thread doesn't use this structure any more
	VOLATILE BOOLEAN				Stopping;
	BOOLEAN							FreeInThread;
} TYPEDEF_TYPE_NAME(POWER_MODE_REGISTRATION);

//
// Most programs which use this DLL don't need user32, so it is not imported.
//
typedef struct _POWER_MODE_USER32 {
	ATOM			(WINAPI *RegisterClassExW) (CONST WNDCLASSEXW *);
	HWND			(WINAPI *CreateWindowExW) (DWORD, PCWSTR, PCWSTR, DWORD, INT, INT, INT, INT, HWND, HMENU, HINSTANCE, PVOID);
	BOOL			(WINAPI *DestroyWindow) (HWND);
	LRESULT			(WINAPI *DefWindowProcW) (HWND, UINT, WPARAM, LPARAM);
	BOOL			(WINAPI *GetMessageW) (LPMSG, HWND, UINT, UINT);
	LRESULT			(WINAPI *DispatchMessageW) (CONST MSG *);
	BOOL			(WINAPI *PostMessageW) (HWND, UINT, WPARAM, LPARAM);
	VOID			(WINAPI *PostQuitMessage) (INT);
	LONG_PTR		(WINAPI *SetWindowLongPtrW) (HWND, INT, LONG_PTR);
	LONG_PTR		(WINAPI *GetWindowLongPtrW) (HWND, INT);
	HPOWERNOTIFY	(WINAPI *RegisterPowerSettingNotification) (HANDLE, LPCGUID, DWORD);
	BOOL			(WINAPI *UnregisterPowerSettingNotification) (HPOWERNOTIFY);
} TYPEDEF_TYPE_NAME(POWER_MODE_USER32);

STATIC CONST GUID PowerPlanPersonality =
	{0x245D8541, 0x3943, 0x4422, {0xB0, 0x25, 0x13, 0xA7, 0x84, 0xF6, 0x79, 0xB7}};
STATIC CONST GUID PowerPlanPowerSaver =
	{0xA1841308, 0x3541, 0x4FAB, {0xBC, 0x81, 0xF7, 0x15, 0x56, 0xF2, 0x0B, 0x4A}};
STATIC CONST GUID PowerPlanHighPerformance =
	{0x8C5E7FDA, 0xE8BF, 0x4A96, {0x9A, 0x85, 0xA6, 0xE2, 0x3A, 0x8C, 0x63, 0x5C}};

STATIC POWER_MODE_USER32 User32;
STATIC BOOLEAN User32Loaded = FALSE;

//
// Guards the list and User32Loaded. A handle is valid as long as the registration
// is in the list.
//
STATIC SRWLOCK PowerModeLock = SRWLOCK_INIT;
STATIC LIST_ENTRY PowerModeRegistrations = {&PowerModeRegistrations, &PowerModeRegistrations};

STATIC BOOLEAN LoadUser32(
	VOID)
{
	STATIC CONST PCSTR Names[] = {
		"RegisterClassExW",
		"CreateWindowExW",
		"DestroyWindow",
		"DefWindowProcW",
		"GetMessageW",
		"DispatchMessageW",
		"PostMessageW",
		"PostQuitMessage",
#ifdef _M_X64
		"SetWindowLongPtrW",
		"GetWindowLongPtrW",
#else
		"SetWindowLongW",
		"GetWindowLongW",
#endif
		"RegisterPowerSettingNotification",
		"UnregisterPowerSettingNotification"
	};

	BOOLEAN Success;

	C_ASSERT (sizeof(User32) == ARRAYSIZE(Names) * sizeof(FARPROC));

	AcquireSRWLockExclusive(&PowerModeLock);

	unless (User32Loaded) {
		HMODULE Module;
		ULONG Index;

		// This DLL is never unloaded again.
		Module = LoadSystemLibrary(L"user32.dll");

		if (Module != NULL) {
			User32Loaded = TRUE;

			for (Index = 0; Index < ARRAYSIZE(Names); ++Index) {
				((FARPROC *) &User32)[Index] = GetProcAddress(Module, Names[Index]);

				if (((FARPROC *) &User32)[Index] == NULL) {
					User32Loaded = FALSE;
				}
			}
		}
	}

	Success = User32Loaded;
	ReleaseSRWLockExclusive(&PowerModeLock);
	return Success;
}

STATIC VOID FreePowerModeRegistration(
	IN	PPOWER_MODE_REGISTRATION	Registration)
{
	if (Registration->Ready != NULL) {
		CloseHandle(Registration->Ready);
	}

	if (Registration->Start != NULL) {
		CloseHandle(Registration->Start);
	}

	if (Registration->Finished != NULL) {
		CloseHandle(Registration->Finished);
	}

	SafeFree(Registration);
}

STATIC VOID PowerPersonalityChanged(
	IN	PPOWER_MODE_REGISTRATION	Registration,
	IN	PPOWERBROADCAST_SETTING		Setting)
{
	EFFECTIVE_POWER_MODE Mode;
	GUID Personality;

	if (!IsEqualGUID(&Setting->PowerSetting, &PowerPlanPersonality) ||
		Setting->DataLength < sizeof(GUID)) {
		return;
	}

	CopyMemory(&Personality, Setting->Data, sizeof(Personality));

	if (IsEqualGUID(&Personality, &PowerPlanPowerSaver)) {
		Mode = EffectivePowerModeBetterBattery;
	} else if (IsEqualGUID(&Personality, &PowerPlanHighPerformance)) {
		Mode = EffectivePowerModeHighPerformance;
	} else {
		Mode = EffectivePowerModeBalanced;
	}

	if (Mode != Registration->LastMode && !Registration->Stopping) {
		Registration->LastMode = Mode;
		Registration->Callback(Mode, Registration->Context);
	}
}

STATIC LRESULT CALLBACK PowerModeWindowProc(
	IN	HWND	Window,
	IN	UINT	Message,
	IN	WPARAM	WParam,
	IN	LPARAM	LParam)
{
	PPOWER_MODE_REGISTRATION Registration;

	switch (Message) {
	case WM_POWERBROADCAST:
		Registration = (PPOWER_MODE_REGISTRATION) User32.GetWindowLongPtrW(Window, GWLP_USERDATA);

		if (WParam == PBT_POWERSETTINGCHANGE && LParam != 0 && Registration != NULL) {
			PowerPersonalityChanged(Registration, (PPOWERBROADCAST_SETTING) LParam);
		}

		return TRUE;
	case WM_CLOSE:
		User32.PostQuitMessage(0);
		return 0;
	}

	return User32.DefWindowProcW(Window, Message, WParam, LParam);
}

STATIC ULONG WINAPI PowerModeThread(
	IN	PVOID	Parameter)
{
	PPOWER_MODE_REGISTRATION Registration;
	HPOWERNOTIFY Notification;
	WNDCLASSEXW WindowClass;
	HMODULE KxMiModule;
	MSG Message;

	Registration = (PPOWER_MODE_REGISTRATION) Parameter;
	KxMiModule = Registration->KxMiModule;
	Notification = NULL;

	ZeroMemory(&WindowClass, sizeof(WindowClass));
	WindowClass.cbSize = sizeof(WindowClass);
	WindowClass.lpfnWndProc = PowerModeWindowProc;
	WindowClass.hInstance = KxMiModule;
	WindowClass.lpszClassName = L"VxKexEffectivePowerMode";

	// This fails if an earlier registration has made the class. That's fine.
	User32.RegisterClassExW(&WindowClass);

	Registration->Window = User32.CreateWindowExW(
		0,
		WindowClass.lpszClassName,
		NULL,
		0,
		0, 0, 0, 0,
		HWND_MESSAGE,
		NULL,
		KxMiModule,
		NULL);

	if (Registration->Window != NULL) {
		User32.SetWindowLongPtrW(Registration->Window, GWLP_USERDATA, (LONG_PTR) Registration);

		Notification = User32.RegisterPowerSettingNotification(
			Registration->Window,
			&PowerPlanPersonality,
			DEVICE_NOTIFY_WINDOW_HANDLE);
	}

	if (Notification == NULL) {
		Registration->Error = GetLastError();

		if (Registration->Error == ERROR_SUCCESS) {
			Registration->Error = ERROR_GEN_FAILURE;
		}
	}

	SetEvent(Registration->Ready);

	if (Notification != NULL) {
		// The application must have its handle before the first callback.
		WaitForSingleObject(Registration->Start, INFINITE);

		while (User32.GetMessageW(&Message, NULL, 0, 0) > 0) {
			User32.DispatchMessageW(&Message);
		}

		User32.UnregisterPowerSettingNotification(Notification);
	}

	if (Registration->Window != NULL) {
		User32.DestroyWindow(Registration->Window);
	}

	if (Registration->FreeInThread) {
		FreePowerModeRegistration(Registration);
	} else {
		SetEvent(Registration->Finished);
	}

	FreeLibraryAndExitThread(KxMiModule, 0);
}

KXMIAPI HRESULT WINAPI PowerRegisterForEffectivePowerModeNotifications(
	IN	ULONG							Version,
	IN	PEFFECTIVE_POWER_MODE_CALLBACK	Callback,
	IN	PVOID							Context OPTIONAL,
	OUT	PPVOID							RegistrationHandle)
{
	PPOWER_MODE_REGISTRATION Registration;
	HANDLE Thread;
	ULONG Error;

	if (RegistrationHandle == NULL) {
		return E_INVALIDARG;
	}

	*RegistrationHandle = NULL;

	if (Callback == NULL || (Version != EFFECTIVE_POWER_MODE_V1 && Version != EFFECTIVE_POWER_MODE_V2)) {
		return E_INVALIDARG;
	}

	unless (LoadUser32()) {
		return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
	}

	Registration = SafeAlloc(POWER_MODE_REGISTRATION, 1);
	if (Registration == NULL) {
		return E_OUTOFMEMORY;
	}

	ZeroMemory(Registration, sizeof(*Registration));
	Registration->Callback = Callback;
	Registration->Context = Context;
	Registration->LastMode = EFFECTIVE_POWER_MODE_NONE;
	Registration->Ready = CreateEvent(NULL, FALSE, FALSE, NULL);
	Registration->Start = CreateEvent(NULL, FALSE, FALSE, NULL);
	Registration->Finished = CreateEvent(NULL, FALSE, FALSE, NULL);

	if (Registration->Ready == NULL || Registration->Start == NULL || Registration->Finished == NULL ||
		!GetModuleHandleEx(
			GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
			(PCWSTR) PowerModeThread,
			&Registration->KxMiModule)) {

		Error = GetLastError();
		FreePowerModeRegistration(Registration);
		return HRESULT_FROM_WIN32(Error);
	}

	Thread = CreateThread(NULL, 0, PowerModeThread, Registration, 0, &Registration->ThreadId);

	if (Thread == NULL) {
		Error = GetLastError();
		FreeLibrary(Registration->KxMiModule);
		FreePowerModeRegistration(Registration);
		return HRESULT_FROM_WIN32(Error);
	}

	CloseHandle(Thread);
	WaitForSingleObject(Registration->Ready, INFINITE);

	if (Registration->Error != ERROR_SUCCESS) {
		Error = Registration->Error;
		KexLogWarningEvent(L"No effective power mode notifications: error %lu", Error);
		WaitForSingleObject(Registration->Finished, INFINITE);
		FreePowerModeRegistration(Registration);
		return HRESULT_FROM_WIN32(Error);
	}

	AcquireSRWLockExclusive(&PowerModeLock);
	InsertTailList(&PowerModeRegistrations, &Registration->ListEntry);
	ReleaseSRWLockExclusive(&PowerModeLock);

	*RegistrationHandle = Registration;
	SetEvent(Registration->Start);
	return S_OK;
}

//
// When this function returns, the callback is not running and will not be called
// again. The exception is a call from the callback itself, which goes on to run.
//
KXMIAPI HRESULT WINAPI PowerUnregisterFromEffectivePowerModeNotifications(
	IN	PVOID	RegistrationHandle)
{
	PPOWER_MODE_REGISTRATION Registration;
	PLIST_ENTRY Entry;
	BOOLEAN FromCallback;

	Registration = NULL;
	AcquireSRWLockExclusive(&PowerModeLock);

	for (Entry = PowerModeRegistrations.Flink; Entry != &PowerModeRegistrations; Entry = Entry->Flink) {
		if (CONTAINING_RECORD(Entry, POWER_MODE_REGISTRATION, ListEntry) == RegistrationHandle) {
			Registration = (PPOWER_MODE_REGISTRATION) RegistrationHandle;
			RemoveEntryList(Entry);
			break;
		}
	}

	ReleaseSRWLockExclusive(&PowerModeLock);

	if (Registration == NULL) {
		return E_INVALIDARG;
	}

	// From here on, nobody else can unregister it. The thread ends when it gets
	// the message, that is, after a running callback.
	FromCallback = (GetCurrentThreadId() == Registration->ThreadId);
	Registration->FreeInThread = FromCallback;
	Registration->Stopping = TRUE;
	User32.PostMessageW(Registration->Window, WM_CLOSE, 0, 0);

	unless (FromCallback) {
		WaitForSingleObject(Registration->Finished, INFINITE);
		FreePowerModeRegistration(Registration);
	}

	return S_OK;
}
