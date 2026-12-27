#include "buildcfg.h"
#include "kxmip.h"
#include <KxMi.h>

KXMIAPI POWER_PLATFORM_ROLE WINAPI PowerDeterminePlatformRoleEx(
	IN	ULONG	Version)
{
	return PowerDeterminePlatformRole();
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
// Suspend and resume (Windows 8) work in the same way. Windows 7 broadcasts these
// events to all top-level windows, so the hidden window has to be one of them.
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

#ifndef GA_PARENT
#  define GA_PARENT 1
#endif

// These are hidden by NOWINSTYLES in buildcfg.h.
#define KXMI_WS_POPUP			0x80000000
#define KXMI_WS_EX_TOOLWINDOW	0x00000080
#define KXMI_WS_EX_NOACTIVATE	0x08000000

// Ends the thread of a registration. WM_CLOSE isn't used for this because other
// programs, for example taskkill, send it to top-level windows.
#define WM_KXMI_STOP (WM_APP + 1)

// How long a window may take to handle a suspend or resume event.
#define SUSPEND_MESSAGE_TIMEOUT 1500

typedef VOID (WINAPI *PEFFECTIVE_POWER_MODE_CALLBACK) (
	IN	EFFECTIVE_POWER_MODE	Mode,
	IN	PVOID					Context);

typedef enum _POWER_REGISTRATION_TYPE {
	PowerRegistrationEffectiveMode,		// calls Callback
	PowerRegistrationSuspendCallback,	// calls SuspendCallback
	PowerRegistrationSuspendWindow		// sends WM_POWERBROADCAST to TargetWindow
} TYPEDEF_TYPE_NAME(POWER_REGISTRATION_TYPE);

typedef struct _POWER_MODE_REGISTRATION {
	LIST_ENTRY						ListEntry;
	POWER_REGISTRATION_TYPE			Type;
	PEFFECTIVE_POWER_MODE_CALLBACK	Callback;
	PDEVICE_NOTIFY_CALLBACK_ROUTINE	SuspendCallback;
	HWND							TargetWindow;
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
	LRESULT			(WINAPI *SendMessageTimeoutW) (HWND, UINT, WPARAM, LPARAM, UINT, UINT, PDWORD_PTR);
	HWND			(WINAPI *GetAncestor) (HWND, UINT);
	HWND			(WINAPI *GetDesktopWindow) (VOID);
	BOOL			(WINAPI *IsWindow) (HWND);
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
		"UnregisterPowerSettingNotification",
		"SendMessageTimeoutW",
		"GetAncestor",
		"GetDesktopWindow",
		"IsWindow"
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

STATIC VOID SuspendResumeEvent(
	IN	PPOWER_MODE_REGISTRATION	Registration,
	IN	ULONG						Event)
{
	HWND Window;
	HWND Parent;
	DWORD_PTR Result;

	if (Registration->Stopping) {
		return;
	}

	if (Registration->Type == PowerRegistrationSuspendCallback) {
		Registration->SuspendCallback(Registration->Context, Event, NULL);
		return;
	}

	Window = Registration->TargetWindow;
	Parent = User32.GetAncestor(Window, GA_PARENT);

	// A top-level window has received the broadcast itself. If there is no parent,
	// the window doesn't exist any more.
	if (Parent == NULL || Parent == User32.GetDesktopWindow()) {
		return;
	}

	// Windows doesn't wait long before it suspends the computer, so the window has
	// to handle the message now. A posted message could be too late.
	User32.SendMessageTimeoutW(
		Window,
		WM_POWERBROADCAST,
		Event,
		0,
		SMTO_ABORTIFHUNG,
		SUSPEND_MESSAGE_TIMEOUT,
		&Result);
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

		if (Registration == NULL) {
			return TRUE;
		}

		if (Registration->Type == PowerRegistrationEffectiveMode) {
			if (WParam == PBT_POWERSETTINGCHANGE && LParam != 0) {
				PowerPersonalityChanged(Registration, (PPOWERBROADCAST_SETTING) LParam);
			}
		} else if (WParam == PBT_APMSUSPEND ||
				   WParam == PBT_APMRESUMESUSPEND ||
				   WParam == PBT_APMRESUMEAUTOMATIC) {

			SuspendResumeEvent(Registration, (ULONG) WParam);
		}

		return TRUE;
	case WM_KXMI_STOP:
		User32.PostQuitMessage(0);
		return 0;
	case WM_CLOSE:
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
	BOOLEAN IsEffectiveMode;
	BOOLEAN Success;
	MSG Message;

	Registration = (PPOWER_MODE_REGISTRATION) Parameter;
	KxMiModule = Registration->KxMiModule;
	IsEffectiveMode = (Registration->Type == PowerRegistrationEffectiveMode);
	Notification = NULL;
	Success = FALSE;

	ZeroMemory(&WindowClass, sizeof(WindowClass));
	WindowClass.cbSize = sizeof(WindowClass);
	WindowClass.lpfnWndProc = PowerModeWindowProc;
	WindowClass.hInstance = KxMiModule;
	WindowClass.lpszClassName = L"VxKexEffectivePowerMode";

	// This fails if an earlier registration has made the class. That's fine.
	User32.RegisterClassExW(&WindowClass);

	// Message-only windows don't receive broadcasts.
	Registration->Window = User32.CreateWindowExW(
		IsEffectiveMode ? 0 : (KXMI_WS_EX_TOOLWINDOW | KXMI_WS_EX_NOACTIVATE),
		WindowClass.lpszClassName,
		NULL,
		IsEffectiveMode ? 0 : KXMI_WS_POPUP,
		0, 0, 0, 0,
		IsEffectiveMode ? HWND_MESSAGE : NULL,
		NULL,
		KxMiModule,
		NULL);

	if (Registration->Window != NULL) {
		User32.SetWindowLongPtrW(Registration->Window, GWLP_USERDATA, (LONG_PTR) Registration);

		if (IsEffectiveMode) {
			Notification = User32.RegisterPowerSettingNotification(
				Registration->Window,
				&PowerPlanPersonality,
				DEVICE_NOTIFY_WINDOW_HANDLE);

			Success = (Notification != NULL);
		} else {
			Success = TRUE;
		}
	}

	unless (Success) {
		Registration->Error = GetLastError();

		if (Registration->Error == ERROR_SUCCESS) {
			Registration->Error = ERROR_GEN_FAILURE;
		}
	}

	SetEvent(Registration->Ready);

	if (Success) {
		// The application must have its handle before the first callback.
		WaitForSingleObject(Registration->Start, INFINITE);

		while (User32.GetMessageW(&Message, NULL, 0, 0) > 0) {
			User32.DispatchMessageW(&Message);
		}

		if (Notification != NULL) {
			User32.UnregisterPowerSettingNotification(Notification);
		}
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

//
// Makes the thread and the window for a registration. Takes ownership of the
// registration. Returns a Win32 error code.
//
STATIC ULONG StartPowerRegistration(
	IN	PPOWER_MODE_REGISTRATION	Registration,
	OUT	PPVOID						RegistrationHandle)
{
	HANDLE Thread;
	ULONG Error;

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
		return Error;
	}

	Thread = CreateThread(NULL, 0, PowerModeThread, Registration, 0, &Registration->ThreadId);

	if (Thread == NULL) {
		Error = GetLastError();
		FreeLibrary(Registration->KxMiModule);
		FreePowerModeRegistration(Registration);
		return Error;
	}

	CloseHandle(Thread);
	WaitForSingleObject(Registration->Ready, INFINITE);

	if (Registration->Error != ERROR_SUCCESS) {
		Error = Registration->Error;
		KexLogWarningEvent(L"No power notifications: error %lu", Error);
		WaitForSingleObject(Registration->Finished, INFINITE);
		FreePowerModeRegistration(Registration);
		return Error;
	}

	AcquireSRWLockExclusive(&PowerModeLock);
	InsertTailList(&PowerModeRegistrations, &Registration->ListEntry);
	ReleaseSRWLockExclusive(&PowerModeLock);

	*RegistrationHandle = Registration;
	SetEvent(Registration->Start);
	return ERROR_SUCCESS;
}

//
// When this function returns, the callback is not running and will not be called
// again. The exception is a call from the callback itself, which goes on to run.
//
STATIC BOOLEAN StopPowerRegistration(
	IN	PVOID		RegistrationHandle,
	IN	BOOLEAN		IsEffectiveMode)
{
	PPOWER_MODE_REGISTRATION Registration;
	PPOWER_MODE_REGISTRATION Candidate;
	PLIST_ENTRY Entry;
	BOOLEAN FreeInThread;

	Registration = NULL;
	AcquireSRWLockExclusive(&PowerModeLock);

	for (Entry = PowerModeRegistrations.Flink; Entry != &PowerModeRegistrations; Entry = Entry->Flink) {
		Candidate = CONTAINING_RECORD(Entry, POWER_MODE_REGISTRATION, ListEntry);

		if (Candidate == RegistrationHandle &&
			(Candidate->Type == PowerRegistrationEffectiveMode) == IsEffectiveMode) {

			Registration = Candidate;
			RemoveEntryList(Entry);
			break;
		}
	}

	ReleaseSRWLockExclusive(&PowerModeLock);

	if (Registration == NULL) {
		return FALSE;
	}

	// From here on, nobody else can unregister it. The thread ends when it gets
	// the message, that is, after a running callback.
	//
	// Don't wait for a registration which sends messages to a window: the caller
	// probably is the thread of that window, and our thread may be waiting for it.
	FreeInThread = (GetCurrentThreadId() == Registration->ThreadId ||
					Registration->Type == PowerRegistrationSuspendWindow);
	Registration->FreeInThread = FreeInThread;
	Registration->Stopping = TRUE;
	User32.PostMessageW(Registration->Window, WM_KXMI_STOP, 0, 0);

	unless (FreeInThread) {
		WaitForSingleObject(Registration->Finished, INFINITE);
		FreePowerModeRegistration(Registration);
	}

	return TRUE;
}

KXMIAPI HRESULT WINAPI PowerRegisterForEffectivePowerModeNotifications(
	IN	ULONG							Version,
	IN	PEFFECTIVE_POWER_MODE_CALLBACK	Callback,
	IN	PVOID							Context OPTIONAL,
	OUT	PPVOID							RegistrationHandle)
{
	PPOWER_MODE_REGISTRATION Registration;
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
	Registration->Type = PowerRegistrationEffectiveMode;
	Registration->Callback = Callback;
	Registration->Context = Context;
	Registration->LastMode = EFFECTIVE_POWER_MODE_NONE;
	Error = StartPowerRegistration(Registration, RegistrationHandle);
	return HRESULT_FROM_WIN32(Error);
}

KXMIAPI HRESULT WINAPI PowerUnregisterFromEffectivePowerModeNotifications(
	IN	PVOID	RegistrationHandle)
{
	return StopPowerRegistration(RegistrationHandle, TRUE) ? S_OK : E_INVALIDARG;
}

//
// Windows 8 and later have their own functions. Returns NULL on Windows 7.
//
STATIC FARPROC GetNewerPowrprofFunction(
	IN	PCSTR	FunctionName)
{
	HMODULE Powrprof;
	FARPROC Function;

	if (!KexShouldUseWorkaroundsForNewerWindows()) {
		return NULL;
	}

	Powrprof = LoadSystemLibrary(L"powrprof.dll");

	if (Powrprof == NULL) {
		return NULL;
	}

	// We import from this DLL, so it stays loaded after FreeLibrary.
	Function = GetProcAddress(Powrprof, FunctionName);
	FreeLibrary(Powrprof);
	return Function;
}

STATIC ULONG RegisterSuspendResume(
	IN	POWER_REGISTRATION_TYPE			Type,
	IN	PDEVICE_NOTIFY_CALLBACK_ROUTINE	Callback OPTIONAL,
	IN	PVOID							Context OPTIONAL,
	IN	HWND							Window OPTIONAL,
	OUT	PHPOWERNOTIFY					RegistrationHandle)
{
	PPOWER_MODE_REGISTRATION Registration;

	// Don't load user32 into a console program. Windows would treat it as a window
	// program from then on, and its console handler wouldn't be told any more when
	// the user logs off.
	//
	// Our thread can't start while the caller holds the loader lock, that is, in a
	// DllMain function.
	if (GetModuleHandle(L"user32.dll") == NULL ||
		NtCurrentPeb()->LoaderLock->OwningThread == (HANDLE) NtCurrentTeb()->ClientId.UniqueThread) {

		KexLogDebugEvent(L"No suspend and resume notifications for this caller");
		return ERROR_NOT_SUPPORTED;
	}

	unless (LoadUser32()) {
		return ERROR_PROC_NOT_FOUND;
	}

	if (Type == PowerRegistrationSuspendWindow && !User32.IsWindow(Window)) {
		return ERROR_INVALID_WINDOW_HANDLE;
	}

	Registration = SafeAlloc(POWER_MODE_REGISTRATION, 1);
	if (Registration == NULL) {
		return ERROR_NOT_ENOUGH_MEMORY;
	}

	ZeroMemory(Registration, sizeof(*Registration));
	Registration->Type = Type;
	Registration->SuspendCallback = Callback;
	Registration->Context = Context;
	Registration->TargetWindow = Window;
	return StartPowerRegistration(Registration, (PPVOID) RegistrationHandle);
}

KXMIAPI ULONG WINAPI PowerRegisterSuspendResumeNotification(
	IN	ULONG			Flags,
	IN	HANDLE			Recipient,
	OUT	PHPOWERNOTIFY	RegistrationHandle)
{
	PDEVICE_NOTIFY_SUBSCRIBE_PARAMETERS Parameters;
	ULONG (WINAPI *SystemFunction) (ULONG, HANDLE, PHPOWERNOTIFY);

	SystemFunction = (ULONG (WINAPI *) (ULONG, HANDLE, PHPOWERNOTIFY))
		GetNewerPowrprofFunction("PowerRegisterSuspendResumeNotification");

	if (SystemFunction) {
		return SystemFunction(Flags, Recipient, RegistrationHandle);
	}

	if (RegistrationHandle == NULL) {
		return ERROR_INVALID_PARAMETER;
	}

	*RegistrationHandle = NULL;
	Parameters = (PDEVICE_NOTIFY_SUBSCRIBE_PARAMETERS) Recipient;

	if (Flags != DEVICE_NOTIFY_CALLBACK || Parameters == NULL || Parameters->Callback == NULL) {
		return ERROR_INVALID_PARAMETER;
	}

	return RegisterSuspendResume(
		PowerRegistrationSuspendCallback,
		Parameters->Callback,
		Parameters->Context,
		NULL,
		RegistrationHandle);
}

//
// For KxUser: sends the events to a window which doesn't receive broadcasts. Use
// PowerUnregisterSuspendResumeNotification to end it. Windows 7 only.
//
KXMIAPI ULONG WINAPI KxMiRegisterSuspendResumeWindow(
	IN	HWND			Window,
	OUT	PHPOWERNOTIFY	RegistrationHandle)
{
	*RegistrationHandle = NULL;

	return RegisterSuspendResume(
		PowerRegistrationSuspendWindow,
		NULL,
		NULL,
		Window,
		RegistrationHandle);
}

KXMIAPI ULONG WINAPI PowerUnregisterSuspendResumeNotification(
	IN OUT	HPOWERNOTIFY	RegistrationHandle)
{
	ULONG (WINAPI *SystemFunction) (HPOWERNOTIFY);

	SystemFunction = (ULONG (WINAPI *) (HPOWERNOTIFY))
		GetNewerPowrprofFunction("PowerUnregisterSuspendResumeNotification");

	if (SystemFunction) {
		return SystemFunction(RegistrationHandle);
	}

	return StopPowerRegistration(RegistrationHandle, FALSE) ? ERROR_SUCCESS : ERROR_INVALID_HANDLE;
}
