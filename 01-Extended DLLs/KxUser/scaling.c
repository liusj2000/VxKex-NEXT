#include "buildcfg.h"
#include "kxuserp.h"

KXUSERAPI BOOL WINAPI AreDpiAwarenessContextsEqual(
	IN	DPI_AWARENESS_CONTEXT	Value1,
	IN	DPI_AWARENESS_CONTEXT	Value2)
{
	return (Value1 == Value2);
}

KXUSERAPI BOOL WINAPI IsValidDpiAwarenessContext(
	IN	DPI_AWARENESS_CONTEXT	Value)
{
	switch (Value) {
	case DPI_AWARENESS_CONTEXT_UNAWARE:
	case DPI_AWARENESS_CONTEXT_UNAWARE_GDISCALED:
	case DPI_AWARENESS_CONTEXT_SYSTEM_AWARE:
	case DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE:
	case DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2:
		return TRUE;
	default:
		return FALSE;
	}
}

KXUSERAPI DPI_AWARENESS WINAPI GetAwarenessFromDpiAwarenessContext(
	IN	DPI_AWARENESS_CONTEXT	Value)
{
	switch (Value) {
	case DPI_AWARENESS_CONTEXT_UNAWARE:
	case DPI_AWARENESS_CONTEXT_UNAWARE_GDISCALED:
		return DPI_AWARENESS_UNAWARE;
	case DPI_AWARENESS_CONTEXT_SYSTEM_AWARE:
		return DPI_AWARENESS_SYSTEM_AWARE;
	case DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE:
	case DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2:
		return DPI_AWARENESS_PER_MONITOR_AWARE;
	default:
		return DPI_AWARENESS_INVALID;
	}
}

KXUSERAPI BOOL WINAPI GetProcessDpiAwarenessInternal(
	IN	HANDLE					ProcessHandle,
	OUT	PROCESS_DPI_AWARENESS	*DpiAwareness)
{
	if (ProcessHandle == NULL ||
		ProcessHandle == NtCurrentProcess() ||
		GetProcessId(ProcessHandle) == (ULONG) NtCurrentTeb()->ClientId.UniqueProcess) {

		*DpiAwareness = IsProcessDPIAware() ? PROCESS_SYSTEM_DPI_AWARE : PROCESS_DPI_UNAWARE;
	} else {
		*DpiAwareness = PROCESS_DPI_UNAWARE;
	}

	return TRUE;
}

KXUSERAPI HRESULT WINAPI GetProcessDpiAwareness(
	IN	HANDLE					ProcessHandle,
	OUT	PROCESS_DPI_AWARENESS	*DpiAwareness)
{
	HRESULT (WINAPI *pGetProcessDpiAwareness) (HANDLE, PROCESS_DPI_AWARENESS *);
	BOOLEAN Success;

	pGetProcessDpiAwareness = (HRESULT (WINAPI *) (HANDLE, PROCESS_DPI_AWARENESS *)) GetNewerFunction(L"shcore.dll", "GetProcessDpiAwareness");
	if (pGetProcessDpiAwareness) {
		HRESULT Result = pGetProcessDpiAwareness(ProcessHandle, DpiAwareness);
		return Result;
	}

	Success = GetProcessDpiAwarenessInternal(ProcessHandle, DpiAwareness);

	if (!Success) {
		return HRESULT_FROM_WIN32(GetLastError());
	}

	return S_OK;
}

KXUSERAPI DPI_AWARENESS_CONTEXT WINAPI GetThreadDpiAwarenessContext(
	VOID)
{
	DPI_AWARENESS_CONTEXT (WINAPI *pGetThreadDpiAwarenessContext) (VOID);
	PROCESS_DPI_AWARENESS DpiAwareness = PROCESS_DPI_UNAWARE;

	pGetThreadDpiAwarenessContext = (DPI_AWARENESS_CONTEXT (WINAPI *) (VOID)) GetNewerFunction(L"user32.dll", "GetThreadDpiAwarenessContext");
	if (pGetThreadDpiAwarenessContext) {
		DPI_AWARENESS_CONTEXT DpiContext = pGetThreadDpiAwarenessContext();
		return DpiContext;
	}

	GetProcessDpiAwareness(NULL, &DpiAwareness);
	switch (DpiAwareness) {
	case PROCESS_DPI_UNAWARE:
		return DPI_AWARENESS_CONTEXT_UNAWARE;
	case PROCESS_SYSTEM_DPI_AWARE:
		return DPI_AWARENESS_CONTEXT_SYSTEM_AWARE;
	case PROCESS_PER_MONITOR_DPI_AWARE:
		return DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE;
	default:
		return 0;
	}
}

KXUSERAPI BOOL WINAPI SetProcessDpiAwarenessInternal(
	IN	PROCESS_DPI_AWARENESS	DpiAwareness)
{
	if (DpiAwareness >= PROCESS_MAX_DPI_AWARENESS) {
		SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}

	if (DpiAwareness != PROCESS_DPI_UNAWARE) {
		// On Windows 7, SetProcessDPIAware() always returns TRUE
		// no matter what, so there is no point in checking its
		// return value.
		SetProcessDPIAware();
	}

	return TRUE;
}

KXUSERAPI HRESULT WINAPI SetProcessDpiAwareness(
	IN	PROCESS_DPI_AWARENESS	Awareness)
{
	HRESULT (WINAPI *pSetProcessDpiAwareness) (PROCESS_DPI_AWARENESS);
	BOOLEAN Success;

	pSetProcessDpiAwareness = (HRESULT (WINAPI *) (PROCESS_DPI_AWARENESS)) GetNewerFunction(L"shcore.dll", "SetProcessDpiAwareness");
	if (pSetProcessDpiAwareness) {
		HRESULT Result = pSetProcessDpiAwareness(Awareness);
		return Result;
	}
	
	Success = SetProcessDpiAwarenessInternal(Awareness);

	if (!Success) {
		return HRESULT_FROM_WIN32(GetLastError());
	}

	return S_OK;
}

KXUSERAPI DPI_AWARENESS_CONTEXT WINAPI SetThreadDpiAwarenessContext(
	IN	DPI_AWARENESS_CONTEXT	DpiContext)
{
	DPI_AWARENESS_CONTEXT (WINAPI *pSetThreadDpiAwarenessContext) (DPI_AWARENESS_CONTEXT);
	PROCESS_DPI_AWARENESS OldDpiAwareness = PROCESS_DPI_UNAWARE;

	pSetThreadDpiAwarenessContext = (DPI_AWARENESS_CONTEXT (WINAPI *) (DPI_AWARENESS_CONTEXT)) GetNewerFunction(L"user32.dll", "SetThreadDpiAwarenessContext");
	if (pSetThreadDpiAwarenessContext) {
		DPI_AWARENESS_CONTEXT OldDpiContext = pSetThreadDpiAwarenessContext(DpiContext);
		return OldDpiContext;
	}

	GetProcessDpiAwareness(NULL, &OldDpiAwareness);

	switch (DpiContext) {
	case DPI_AWARENESS_CONTEXT_UNAWARE:
	case DPI_AWARENESS_CONTEXT_UNAWARE_GDISCALED:
		NOTHING;
		break;
	case DPI_AWARENESS_CONTEXT_SYSTEM_AWARE:
		SetProcessDpiAwareness(PROCESS_SYSTEM_DPI_AWARE);
		break;
	case DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE:
	case DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2:
		SetProcessDpiAwareness(PROCESS_PER_MONITOR_DPI_AWARE);
		break;
	default:
		return 0;
	}

	switch (OldDpiAwareness) {
	case PROCESS_DPI_UNAWARE:
		return DPI_AWARENESS_CONTEXT_UNAWARE;
	case PROCESS_SYSTEM_DPI_AWARE:
		return DPI_AWARENESS_CONTEXT_SYSTEM_AWARE;
	case PROCESS_PER_MONITOR_DPI_AWARE:
		return DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE;
	default:
		return 0;
	}
}

KXUSERAPI BOOL WINAPI SetProcessDpiAwarenessContext(
	IN	DPI_AWARENESS_CONTEXT	DpiContext)
{
	BOOL (WINAPI *pSetProcessDpiAwarenessContext) (DPI_AWARENESS_CONTEXT);

	pSetProcessDpiAwarenessContext = (BOOL (WINAPI *) (DPI_AWARENESS_CONTEXT)) GetNewerFunction(L"user32.dll", "SetProcessDpiAwarenessContext");
	if (pSetProcessDpiAwarenessContext) {
		BOOL Success = pSetProcessDpiAwarenessContext(DpiContext);
		return Success;
	}

	switch (DpiContext) {
	case DPI_AWARENESS_CONTEXT_UNAWARE:
	case DPI_AWARENESS_CONTEXT_UNAWARE_GDISCALED:
		NOTHING;
		break;
	case DPI_AWARENESS_CONTEXT_SYSTEM_AWARE:
		SetProcessDpiAwareness(PROCESS_SYSTEM_DPI_AWARE);
		break;
	case DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE:
	case DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2:
		SetProcessDpiAwareness(PROCESS_PER_MONITOR_DPI_AWARE);
		break;
	default:
		return FALSE;
	}

	return TRUE;
}

KXUSERAPI DPI_AWARENESS_CONTEXT WINAPI GetWindowDpiAwarenessContext(
	IN	HWND	Window)
{
	ULONG WindowThreadId;
	ULONG WindowProcessId;

	WindowThreadId = GetWindowThreadProcessId(Window, &WindowProcessId);
	if (!WindowThreadId) {
		return 0;
	}

	if (WindowProcessId == (ULONG) NtCurrentTeb()->ClientId.UniqueProcess) {
		return GetThreadDpiAwarenessContext();
	}

	return DPI_AWARENESS_CONTEXT_UNAWARE;
}

KXUSERAPI HRESULT WINAPI GetDpiForMonitor(
	IN	HMONITOR			Monitor,
	IN	MONITOR_DPI_TYPE	DpiType,
	OUT	PUINT				DpiX,
	OUT	PUINT				DpiY)
{
	HRESULT (WINAPI *pGetDpiForMonitor) (HMONITOR, MONITOR_DPI_TYPE, PUINT, PUINT);
	HDC DeviceContext;
	BOOL ISPROCESSDPIAWARE;

	pGetDpiForMonitor = (HRESULT (WINAPI *) (HMONITOR, MONITOR_DPI_TYPE, PUINT, PUINT)) GetNewerFunction(L"shcore.dll", "GetDpiForMonitor");
	if (pGetDpiForMonitor) {
		HRESULT Result = pGetDpiForMonitor(Monitor, DpiType, DpiX, DpiY);
		return Result;
	}

	if (DpiType >= MDT_MAXIMUM_DPI) {
		return E_INVALIDARG;
	}

	if (!DpiX || !DpiY) {
		return E_INVALIDARG;
	}

	if (!Monitor) {
		return E_INVALIDARG;
	}
	
	ISPROCESSDPIAWARE = IsProcessDPIAware();

	if ((DpiType == MDT_EFFECTIVE_DPI && !ISPROCESSDPIAWARE) || (DpiType == MDT_ANGULAR_DPI && ISPROCESSDPIAWARE)) {
		*DpiX = USER_DEFAULT_SCREEN_DPI;
		*DpiY = USER_DEFAULT_SCREEN_DPI;
		return S_OK;
	}

	DeviceContext = GetDC(NULL);
	if (!DeviceContext) {
		*DpiX = USER_DEFAULT_SCREEN_DPI;
		*DpiY = USER_DEFAULT_SCREEN_DPI;
		return S_OK;
	}

	if (DpiType == MDT_ANGULAR_DPI && !ISPROCESSDPIAWARE) {
		*DpiX = GetSystemMetrics(SM_CXSCREEN) * USER_DEFAULT_SCREEN_DPI / GetDeviceCaps(DeviceContext, DESKTOPHORZRES);
		*DpiY = GetSystemMetrics(SM_CYSCREEN) * USER_DEFAULT_SCREEN_DPI / GetDeviceCaps(DeviceContext, DESKTOPVERTRES);
	} else {
		*DpiX = GetDeviceCaps(DeviceContext, LOGPIXELSX);
		*DpiY = GetDeviceCaps(DeviceContext, LOGPIXELSY);
	}

	//
	// APPSPECIFICHACK: Java applications using the "awt.dll" framework do not
	// scale properly on high DPI displays. I couldn't find out how to fix this
	// properly, so just pretend the screen is 96DPI. It's usable on 120DPI
	// monitors but unfortunately anything higher and text starts getting too small.
	//

	unless (KexData->IfeoParameters.DisableAppSpecific) {
		if (AshModuleBaseNameIs(ReturnAddress(), L"awt.dll")) {
			*DpiX = USER_DEFAULT_SCREEN_DPI;
			*DpiY = USER_DEFAULT_SCREEN_DPI;
		}
	}

	ReleaseDC(NULL, DeviceContext);
	return S_OK;
}

KXUSERAPI DEVICE_SCALE_FACTOR WINAPI GetScaleFactorForDevice(
	IN	DISPLAY_DEVICE_TYPE		deviceType)
{
	DEVICE_SCALE_FACTOR (WINAPI *pGetScaleFactorForDevice) (DISPLAY_DEVICE_TYPE);
	HDC DeviceContext;
	ULONG LogPixelsX;

	pGetScaleFactorForDevice = (DEVICE_SCALE_FACTOR (WINAPI *) (DISPLAY_DEVICE_TYPE)) GetNewerFunction(L"shcore.dll", "GetScaleFactorForDevice");
	if (pGetScaleFactorForDevice) {
		DEVICE_SCALE_FACTOR DeviceScaleFactor = pGetScaleFactorForDevice(deviceType);
		return DeviceScaleFactor;
	}

	DeviceContext = GetDC(NULL);
	if (!DeviceContext) {
		return SCALE_100_PERCENT;
	}

	LogPixelsX = IsProcessDPIAware() ? GetDeviceCaps(DeviceContext, LOGPIXELSX) : GetDeviceCaps(DeviceContext, DESKTOPHORZRES) * USER_DEFAULT_SCREEN_DPI / GetSystemMetrics(SM_CXSCREEN);

	ReleaseDC(NULL, DeviceContext);
	return (DEVICE_SCALE_FACTOR) (LogPixelsX * SCALE_100_PERCENT / USER_DEFAULT_SCREEN_DPI);
}

KXUSERAPI HRESULT WINAPI GetScaleFactorForMonitor(
	IN	HMONITOR				Monitor,
	OUT	PDEVICE_SCALE_FACTOR	ScaleFactor)
{
	HRESULT (WINAPI *pGetScaleFactorForMonitor) (HMONITOR, PDEVICE_SCALE_FACTOR);
	HDC DeviceContext;
	ULONG LogPixelsX;

	pGetScaleFactorForMonitor = (HRESULT (WINAPI *) (HMONITOR, PDEVICE_SCALE_FACTOR)) GetNewerFunction(L"shcore.dll", "GetScaleFactorForMonitor");
	if (pGetScaleFactorForMonitor) {
		HRESULT Result = pGetScaleFactorForMonitor(Monitor, ScaleFactor);
		return Result;
	}

	DeviceContext = GetDC(NULL);
	if (!DeviceContext) {
		*ScaleFactor = SCALE_100_PERCENT;
		return S_OK;
	}

	LogPixelsX = IsProcessDPIAware() ? GetDeviceCaps(DeviceContext, LOGPIXELSX) : GetDeviceCaps(DeviceContext, DESKTOPHORZRES) * USER_DEFAULT_SCREEN_DPI / GetSystemMetrics(SM_CXSCREEN);

	ReleaseDC(NULL, DeviceContext);
	*ScaleFactor = (DEVICE_SCALE_FACTOR) (LogPixelsX * SCALE_100_PERCENT / USER_DEFAULT_SCREEN_DPI);
	return S_OK;
}

KXUSERAPI UINT WINAPI GetDpiForSystem(
	VOID)
{
	UINT (WINAPI *pGetDpiForSystem) (VOID);
	PROCESS_DPI_AWARENESS DpiAwareness = PROCESS_DPI_UNAWARE;
	HDC DeviceContext;
	ULONG LogPixelsX;

	pGetDpiForSystem = (UINT (WINAPI *) (VOID)) GetNewerFunction(L"user32.dll", "GetDpiForSystem");
	if (pGetDpiForSystem) {
		UINT Dpi = pGetDpiForSystem();
		return Dpi;
	}

	GetProcessDpiAwareness(NULL, &DpiAwareness);
	if (DpiAwareness == PROCESS_DPI_UNAWARE) {
		return USER_DEFAULT_SCREEN_DPI;
	}

	DeviceContext = GetDC(NULL);
	if (!DeviceContext) {
		return USER_DEFAULT_SCREEN_DPI;
	}

	LogPixelsX = GetDeviceCaps(DeviceContext, LOGPIXELSX);
	ReleaseDC(NULL, DeviceContext);

	return LogPixelsX;
}

KXUSERAPI UINT WINAPI GetDpiForWindow(
	IN	HWND	Window)
{
	UINT (WINAPI *pGetDpiForWindow) (HWND);
	HRESULT (WINAPI *pGetDpiForMonitor) (HMONITOR, MONITOR_DPI_TYPE, PUINT, PUINT);

	pGetDpiForWindow = (UINT (WINAPI *) (HWND)) GetNewerFunction(L"user32.dll", "GetDpiForWindow");
	if (pGetDpiForWindow) {
		UINT Dpi = pGetDpiForWindow(Window);
		return Dpi;
	}

	if (!IsWindow(Window)) return 0;

	pGetDpiForMonitor = (HRESULT (WINAPI *) (HMONITOR, MONITOR_DPI_TYPE, PUINT, PUINT)) GetNewerFunction(L"shcore.dll", "GetDpiForMonitor");
	if (pGetDpiForMonitor) {
		HMONITOR Monitor = MonitorFromWindow(Window, MONITOR_DEFAULTTOPRIMARY);
		HRESULT Result;
		UINT DpiX = USER_DEFAULT_SCREEN_DPI, DpiY = USER_DEFAULT_SCREEN_DPI;
		if (!Monitor) {
			return GetDpiForSystem();
		}
		Result = pGetDpiForMonitor(Monitor, MDT_EFFECTIVE_DPI, &DpiX, &DpiY);
		if (FAILED(Result)) {
			return GetDpiForSystem();
		}
		return DpiX;
	}

	return GetDpiForSystem();
}

KXUSERAPI BOOL WINAPI AdjustWindowRectExForDpi(
	IN OUT	LPRECT	Rect,
	IN		ULONG	WindowStyle,
	IN		BOOL	HasMenu,
	IN		ULONG	WindowExStyle,
	IN		ULONG	Dpi)
{
	INT SystemDpi;

	if (!Rect) {
		SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}

	SystemDpi = GetDpiForSystem();

	Rect->left *= Dpi;
	Rect->left /= SystemDpi;
	Rect->top *= Dpi;
	Rect->top /= SystemDpi;
	Rect->right *= Dpi;
	Rect->right /= SystemDpi;
	Rect->bottom *= Dpi;
	Rect->bottom /= SystemDpi;
	return AdjustWindowRectEx(
		Rect,
		WindowStyle,
		HasMenu,
		WindowExStyle);
}

KXUSERAPI UINT WINAPI GetDpiForShellUIComponent(
	IN	SHELL_UI_COMPONENT	component)
{
	UINT (WINAPI *pGetDpiForShellUIComponent) (SHELL_UI_COMPONENT);

	pGetDpiForShellUIComponent = (UINT (WINAPI *) (SHELL_UI_COMPONENT)) GetNewerFunction(L"shcore.dll", "GetDpiForShellUIComponent");
	if (pGetDpiForShellUIComponent) {
		UINT Dpi = pGetDpiForShellUIComponent(component);
		return Dpi;
	}

	return GetDpiForSystem();
}

KXUSERAPI BOOL WINAPI LogicalToPhysicalPointForPerMonitorDPI(
	IN		HWND	Window,
	IN OUT	PPOINT	Point)
{
	return LogicalToPhysicalPoint(Window, Point);
}

KXUSERAPI BOOL WINAPI PhysicalToLogicalPointForPerMonitorDPI(
	IN		HWND	Window,
	IN OUT	PPOINT	Point)
{
	return PhysicalToLogicalPoint(Window, Point);
}

KXUSERAPI BOOL WINAPI EnableNonClientDpiScaling(
	IN	HWND	Window)
{
	BOOL (WINAPI *pEnableNonClientDpiScaling) (HWND);

	pEnableNonClientDpiScaling = (BOOL (WINAPI *) (HWND)) GetNewerFunction(L"user32.dll", "EnableNonClientDpiScaling");
	if (pEnableNonClientDpiScaling) {
		BOOL Success = pEnableNonClientDpiScaling(Window);
		return Success;
	}

	return TRUE;
}

//
// Mixed DPI hosting.
//
// The hosting behavior of a window is the hosting behavior its thread had at
// the time the window was created. A thread whose behavior is "mixed" has a
// WH_CBT hook installed, which records the behavior on each new window before
// the window receives any messages. This also covers windows that user32
// creates by itself, such as dialog boxes. Threads which never ask for mixed
// hosting don't have the hook.
//
// Windows 7 never prevents windows with different DPI awareness from being
// parented to each other, so there is nothing else to permit.
//

// These are hidden by NOWH in buildcfg.h.
#define KXUSER_WH_CBT			5
#define KXUSER_HCBT_CREATEWND	3

WINUSERAPI HHOOK WINAPI SetWindowsHookExW(
	IN	INT			HookId,
	IN	HOOKPROC	HookProc,
	IN	HINSTANCE	Module,
	IN	DWORD		ThreadId);

WINUSERAPI BOOL WINAPI UnhookWindowsHookEx(
	IN	HHOOK		Hook);

WINUSERAPI LRESULT WINAPI CallNextHookEx(
	IN	HHOOK		Hook,
	IN	INT			Code,
	IN	WPARAM		WParam,
	IN	LPARAM		LParam);

// GetProp returns 0 if there is no such property, so the value is stored + 1.
#define DPI_HOSTING_PROPERTY		L"VxKex.DpiHosting"
#define DIALOG_DPI_CHANGE_PROPERTY	L"VxKex.DialogDpiChange"

STATIC ULONG DpiHostingBehaviorTls = TLS_OUT_OF_INDEXES;
STATIC ULONG DpiHostingHookTls = TLS_OUT_OF_INDEXES;

VOID InitializeDpiHosting(
	VOID)
{
	DpiHostingBehaviorTls = TlsAlloc();
	DpiHostingHookTls = TlsAlloc();

	if (DpiHostingBehaviorTls == TLS_OUT_OF_INDEXES ||
		DpiHostingHookTls == TLS_OUT_OF_INDEXES) {

		KexLogWarningEvent(L"Failed to allocate TLS indexes for DPI hosting behavior");
		CleanupDpiHosting();
	}
}

VOID CleanupDpiHosting(
	VOID)
{
	if (DpiHostingBehaviorTls != TLS_OUT_OF_INDEXES) {
		TlsFree(DpiHostingBehaviorTls);
		DpiHostingBehaviorTls = TLS_OUT_OF_INDEXES;
	}

	if (DpiHostingHookTls != TLS_OUT_OF_INDEXES) {
		TlsFree(DpiHostingHookTls);
		DpiHostingHookTls = TLS_OUT_OF_INDEXES;
	}
}

STATIC LRESULT CALLBACK DpiHostingCbtHook(
	IN	INT		Code,
	IN	WPARAM	WParam,
	IN	LPARAM	LParam)
{
	if (Code == KXUSER_HCBT_CREATEWND) {
		ULONG LastError;

		LastError = GetLastError();

		if (!SetPropW(
			(HWND) WParam,
			DPI_HOSTING_PROPERTY,
			(HANDLE) (ULONG_PTR) (DPI_HOSTING_BEHAVIOR_MIXED + 1))) {

			KexLogWarningEvent(
				L"Failed to record the DPI hosting behavior of a window (error %lu)",
				GetLastError());
		}

		SetLastError(LastError);
	}

	return CallNextHookEx(NULL, Code, WParam, LParam);
}

KXUSERAPI DPI_HOSTING_BEHAVIOR WINAPI GetThreadDpiHostingBehavior(
	VOID)
{
	DPI_HOSTING_BEHAVIOR (WINAPI *SystemFunction) (VOID);

	SystemFunction = (DPI_HOSTING_BEHAVIOR (WINAPI *) (VOID))
		GetNewerFunction(L"user32.dll", "GetThreadDpiHostingBehavior");

	if (SystemFunction) {
		return SystemFunction();
	}

	if (DpiHostingBehaviorTls == TLS_OUT_OF_INDEXES) {
		// SetThreadDpiHostingBehavior can't have succeeded either.
		return DPI_HOSTING_BEHAVIOR_DEFAULT;
	}

	return (DPI_HOSTING_BEHAVIOR) (ULONG_PTR) TlsGetValue(DpiHostingBehaviorTls);
}

KXUSERAPI DPI_HOSTING_BEHAVIOR WINAPI SetThreadDpiHostingBehavior(
	IN	DPI_HOSTING_BEHAVIOR	Behavior)
{
	DPI_HOSTING_BEHAVIOR (WINAPI *SystemFunction) (DPI_HOSTING_BEHAVIOR);
	DPI_HOSTING_BEHAVIOR OldBehavior;
	HMODULE PinnedModule;
	HHOOK Hook;
	ULONG LastError;

	SystemFunction = (DPI_HOSTING_BEHAVIOR (WINAPI *) (DPI_HOSTING_BEHAVIOR))
		GetNewerFunction(L"user32.dll", "SetThreadDpiHostingBehavior");

	if (SystemFunction) {
		return SystemFunction(Behavior);
	}

	if (Behavior != DPI_HOSTING_BEHAVIOR_DEFAULT &&
		Behavior != DPI_HOSTING_BEHAVIOR_MIXED) {

		SetLastError(ERROR_INVALID_PARAMETER);
		return DPI_HOSTING_BEHAVIOR_INVALID;
	}

	if (DpiHostingBehaviorTls == TLS_OUT_OF_INDEXES) {
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return DPI_HOSTING_BEHAVIOR_INVALID;
	}

	OldBehavior = (DPI_HOSTING_BEHAVIOR) (ULONG_PTR) TlsGetValue(DpiHostingBehaviorTls);

	if (Behavior == OldBehavior) {
		return OldBehavior;
	}

	if (Behavior == DPI_HOSTING_BEHAVIOR_MIXED) {
		//
		// The hook procedure must stay in memory for as long as any thread has
		// it installed, so make sure that KxUser never gets unloaded.
		//

		if (!GetModuleHandleExW(
			GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
			(PCWSTR) DpiHostingCbtHook,
			&PinnedModule)) {

			return DPI_HOSTING_BEHAVIOR_INVALID;
		}

		Hook = SetWindowsHookExW(
			KXUSER_WH_CBT,
			DpiHostingCbtHook,
			NULL,
			GetCurrentThreadId());

		if (!Hook) {
			LastError = GetLastError();
			KexLogWarningEvent(L"Failed to install the DPI hosting hook (error %lu)", LastError);
			SetLastError(LastError);
			return DPI_HOSTING_BEHAVIOR_INVALID;
		}

		if (!TlsSetValue(DpiHostingHookTls, Hook) ||
			!TlsSetValue(DpiHostingBehaviorTls, (PVOID) (ULONG_PTR) Behavior)) {

			LastError = GetLastError();
			UnhookWindowsHookEx(Hook);
			TlsSetValue(DpiHostingHookTls, NULL);
			SetLastError(LastError);
			return DPI_HOSTING_BEHAVIOR_INVALID;
		}
	} else {
		Hook = (HHOOK) TlsGetValue(DpiHostingHookTls);

		if (Hook && !UnhookWindowsHookEx(Hook)) {
			LastError = GetLastError();

			// If the hook is already gone, that's what we wanted.
			if (LastError != ERROR_INVALID_HOOK_HANDLE) {
				KexLogWarningEvent(L"Failed to remove the DPI hosting hook (error %lu)", LastError);
				SetLastError(LastError);
				return DPI_HOSTING_BEHAVIOR_INVALID;
			}
		}

		TlsSetValue(DpiHostingHookTls, NULL);
		TlsSetValue(DpiHostingBehaviorTls, (PVOID) (ULONG_PTR) Behavior);
	}

	return OldBehavior;
}

KXUSERAPI DPI_HOSTING_BEHAVIOR WINAPI GetWindowDpiHostingBehavior(
	IN	HWND	Window)
{
	DPI_HOSTING_BEHAVIOR (WINAPI *SystemFunction) (HWND);
	ULONG_PTR Value;

	SystemFunction = (DPI_HOSTING_BEHAVIOR (WINAPI *) (HWND))
		GetNewerFunction(L"user32.dll", "GetWindowDpiHostingBehavior");

	if (SystemFunction) {
		return SystemFunction(Window);
	}

	if (!IsWindow(Window)) {
		SetLastError(ERROR_INVALID_WINDOW_HANDLE);
		return DPI_HOSTING_BEHAVIOR_INVALID;
	}

	Value = (ULONG_PTR) GetPropW(Window, DPI_HOSTING_PROPERTY);

	if (Value == DPI_HOSTING_BEHAVIOR_MIXED + 1) {
		return DPI_HOSTING_BEHAVIOR_MIXED;
	}

	return DPI_HOSTING_BEHAVIOR_DEFAULT;
}

//
// Per-dialog DPI change behavior.
//
// These flags only affect what a dialog does when its DPI changes while it is
// Per-Monitor V2 aware. That never happens on Windows 7, and VxKex doesn't
// generate WM_DPICHANGED, so remembering the flags is all there is to do. If
// WM_DPICHANGED is ever emulated, the emulation must respect these flags.
//

STATIC BOOLEAN IsDialogWindow(
	IN	HWND	Window)
{
	WCHAR ClassName[16];

	if (!IsWindow(Window)) {
		return FALSE;
	}

	//
	// RealGetWindowClass also recognizes dialogs which use a custom window
	// class together with DefDlgProc. GetClassName does not.
	//

	if (!RealGetWindowClassW(Window, ClassName, ARRAYSIZE(ClassName))) {
		return FALSE;
	}

	return StringEqual(ClassName, L"#32770");
}

KXUSERAPI BOOL WINAPI SetDialogDpiChangeBehavior(
	IN	HWND						Dialog,
	IN	DIALOG_DPI_CHANGE_BEHAVIORS	Mask,
	IN	DIALOG_DPI_CHANGE_BEHAVIORS	Values)
{
	BOOL (WINAPI *SystemFunction) (HWND, DIALOG_DPI_CHANGE_BEHAVIORS, DIALOG_DPI_CHANGE_BEHAVIORS);
	ULONG ProcessId;
	ULONG Behavior;

	SystemFunction = (BOOL (WINAPI *) (HWND, DIALOG_DPI_CHANGE_BEHAVIORS, DIALOG_DPI_CHANGE_BEHAVIORS))
		GetNewerFunction(L"user32.dll", "SetDialogDpiChangeBehavior");

	if (SystemFunction) {
		return SystemFunction(Dialog, Mask, Values);
	}

	if (!IsDialogWindow(Dialog)) {
		SetLastError(ERROR_INVALID_HANDLE);
		return FALSE;
	}

	ProcessId = 0;
	GetWindowThreadProcessId(Dialog, &ProcessId);

	if (ProcessId != GetCurrentProcessId()) {
		SetLastError(ERROR_ACCESS_DENIED);
		return FALSE;
	}

	Behavior = (ULONG) (ULONG_PTR) GetPropW(Dialog, DIALOG_DPI_CHANGE_PROPERTY);
	Behavior = (Behavior & ~(ULONG) Mask) | ((ULONG) Values & (ULONG) Mask);

	if (Behavior == DDC_DEFAULT) {
		RemovePropW(Dialog, DIALOG_DPI_CHANGE_PROPERTY);
		return TRUE;
	}

	return SetPropW(
		Dialog,
		DIALOG_DPI_CHANGE_PROPERTY,
		(HANDLE) (ULONG_PTR) Behavior);
}

KXUSERAPI DIALOG_DPI_CHANGE_BEHAVIORS WINAPI GetDialogDpiChangeBehavior(
	IN	HWND	Dialog)
{
	DIALOG_DPI_CHANGE_BEHAVIORS (WINAPI *SystemFunction) (HWND);
	DIALOG_DPI_CHANGE_BEHAVIORS Behavior;

	SystemFunction = (DIALOG_DPI_CHANGE_BEHAVIORS (WINAPI *) (HWND))
		GetNewerFunction(L"user32.dll", "GetDialogDpiChangeBehavior");

	if (SystemFunction) {
		return SystemFunction(Dialog);
	}

	if (!IsDialogWindow(Dialog)) {
		SetLastError(ERROR_INVALID_HANDLE);
		return DDC_DEFAULT;
	}

	Behavior = (DIALOG_DPI_CHANGE_BEHAVIORS) (ULONG_PTR) GetPropW(
		Dialog,
		DIALOG_DPI_CHANGE_PROPERTY);

	// Callers use the last error to tell DDC_DEFAULT apart from a failure.
	SetLastError(ERROR_SUCCESS);
	return Behavior;
}