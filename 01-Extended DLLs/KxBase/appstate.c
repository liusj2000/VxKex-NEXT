#include "buildcfg.h"
#include "kxbasep.h"

//
// Windows 8 and later suspend and resume packaged applications, and tell them with
// these notifications. Windows 7 never suspends an application, so a registration
// is valid but its routine is never called.
//

#define APPSTATE_REGISTRATION_MAGIC 'SppA'

typedef struct _APPSTATE_REGISTRATION {
	ULONG	Magic;
	PVOID	Routine;
	PVOID	Context;
} TYPEDEF_TYPE_NAME(APPSTATE_REGISTRATION);

KXBASEAPI ULONG WINAPI RegisterAppStateChangeNotification(
	IN	PVOID	Routine,
	IN	PVOID	Context OPTIONAL,
	OUT	PPVOID	Registration)
{
	PAPPSTATE_REGISTRATION AppStateRegistration;

	if (Registration == NULL) {
		return ERROR_INVALID_PARAMETER;
	}

	*Registration = NULL;

	if (Routine == NULL) {
		return ERROR_INVALID_PARAMETER;
	}

	AppStateRegistration = SafeAlloc(APPSTATE_REGISTRATION, 1);
	if (AppStateRegistration == NULL) {
		return ERROR_NOT_ENOUGH_MEMORY;
	}

	AppStateRegistration->Magic = APPSTATE_REGISTRATION_MAGIC;
	AppStateRegistration->Routine = Routine;
	AppStateRegistration->Context = Context;

	*Registration = AppStateRegistration;
	return ERROR_SUCCESS;
}

KXBASEAPI VOID WINAPI UnregisterAppStateChangeNotification(
	IN OUT	PVOID	Registration)
{
	PAPPSTATE_REGISTRATION AppStateRegistration;

	AppStateRegistration = (PAPPSTATE_REGISTRATION) Registration;

	if (AppStateRegistration == NULL) {
		return;
	}

	try {
		if (AppStateRegistration->Magic != APPSTATE_REGISTRATION_MAGIC) {
			return;
		}

		AppStateRegistration->Magic = 0;
	} except (EXCEPTION_EXECUTE_HANDLER) {
		return;
	}

	SafeFree(AppStateRegistration);
}
