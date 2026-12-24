#include "buildcfg.h"
#include "kxuserp.h"

KXUSERAPI BOOL WINAPI IsWindowArranged(
	HWND	Window)
{
	return FALSE;
}

#define INHERIT_MONITOR_PROPERTY		L"VxKex.InheritMonitor"
#define INHERIT_MONITOR_MAXIMUM_DEPTH	16

//
// Makes Window use the monitor of WindowInherit. If WindowInherit is NULL, the
// relationship is removed.
//
// The documentation doesn't say whether the window is moved or when the
// relationship ends. We don't move the window: only the monitor reported by
// MonitorFromWindow is affected, for as long as WindowInherit exists. This has
// not been compared against Windows 10.
//
KXUSERAPI BOOL WINAPI InheritWindowMonitor(
	IN	HWND	Window,
	IN	HWND	WindowInherit OPTIONAL)
{
	ULONG ProcessId;

	if (KexShouldUseWorkaroundsForNewerWindows()) {
		HMODULE User32;
		BOOL (WINAPI *SystemFunction) (HWND, HWND);

		SystemFunction = NULL;
		User32 = LoadSystemLibrary(L"user32.dll");

		if (User32) {
			// We import from USER32, so it stays loaded after FreeLibrary.
			SystemFunction = (BOOL (WINAPI *) (HWND, HWND)) GetProcAddress(User32, "InheritWindowMonitor");
			FreeLibrary(User32);
		}

		if (SystemFunction) {
			return SystemFunction(Window, WindowInherit);
		}
	}

	if (!IsWindow(Window) || (WindowInherit && !IsWindow(WindowInherit))) {
		SetLastError(ERROR_INVALID_WINDOW_HANDLE);
		return FALSE;
	}

	ProcessId = 0;
	GetWindowThreadProcessId(Window, &ProcessId);

	if (ProcessId != GetCurrentProcessId()) {
		SetLastError(ERROR_ACCESS_DENIED);
		return FALSE;
	}

	if (!WindowInherit) {
		RemovePropW(Window, INHERIT_MONITOR_PROPERTY);
		return TRUE;
	}

	return SetPropW(Window, INHERIT_MONITOR_PROPERTY, (HANDLE) WindowInherit);
}

KXUSERAPI HMONITOR WINAPI Ext_MonitorFromWindow(
	IN	HWND	Window,
	IN	ULONG	Flags)
{
	HWND CurrentWindow;
	HWND NextWindow;
	ULONG LastError;
	ULONG Depth;

	if (!Window) {
		return MonitorFromWindow(Window, Flags);
	}

	LastError = GetLastError();
	CurrentWindow = Window;

	for (Depth = 0; Depth < INHERIT_MONITOR_MAXIMUM_DEPTH; ++Depth) {
		NextWindow = (HWND) GetPropW(CurrentWindow, INHERIT_MONITOR_PROPERTY);

		if (!NextWindow || !IsWindow(NextWindow)) {
			break;
		}

		CurrentWindow = NextWindow;
	}

	if (Depth == INHERIT_MONITOR_MAXIMUM_DEPTH) {
		// The windows inherit from each other in a circle.
		CurrentWindow = Window;
	}

	SetLastError(LastError);
	return MonitorFromWindow(CurrentWindow, Flags);
}