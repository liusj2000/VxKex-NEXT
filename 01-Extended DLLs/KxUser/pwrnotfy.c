#include "buildcfg.h"
#include "kxuserp.h"
#include <KxMi.h>

//
// Suspend and resume notifications (Windows 8) for a window or a callback function.
// KxMi does the work, see powrprof.c there.
//
KXUSERAPI HPOWERNOTIFY WINAPI RegisterSuspendResumeNotification(
	IN	HANDLE	Recipient,
	IN	ULONG	Flags)
{
	HPOWERNOTIFY (WINAPI *SystemFunction) (HANDLE, ULONG);
	HPOWERNOTIFY RegistrationHandle;
	ULONG ErrorCode;

	SystemFunction = (HPOWERNOTIFY (WINAPI *) (HANDLE, ULONG))
		GetNewerFunction(L"user32.dll", "RegisterSuspendResumeNotification");

	if (SystemFunction) {
		return SystemFunction(Recipient, Flags);
	}

	RegistrationHandle = NULL;

	if (Flags == DEVICE_NOTIFY_WINDOW_HANDLE) {
		ErrorCode = KxMiRegisterSuspendResumeWindow((HWND) Recipient, &RegistrationHandle);
	} else {
		// This refuses all flags other than DEVICE_NOTIFY_CALLBACK.
		ErrorCode = PowerRegisterSuspendResumeNotification(
			Flags,
			Recipient,
			&RegistrationHandle);
	}

	if (ErrorCode != ERROR_SUCCESS) {
		SetLastError(ErrorCode);
		return NULL;
	}

	return RegistrationHandle;
}

KXUSERAPI BOOL WINAPI UnregisterSuspendResumeNotification(
	IN OUT	HPOWERNOTIFY	Handle)
{
	BOOL (WINAPI *SystemFunction) (HPOWERNOTIFY);
	ULONG ErrorCode;

	SystemFunction = (BOOL (WINAPI *) (HPOWERNOTIFY))
		GetNewerFunction(L"user32.dll", "UnregisterSuspendResumeNotification");

	if (SystemFunction) {
		return SystemFunction(Handle);
	}

	ErrorCode = PowerUnregisterSuspendResumeNotification(Handle);

	if (ErrorCode != ERROR_SUCCESS) {
		SetLastError(ErrorCode);
		return FALSE;
	}

	return TRUE;
}
