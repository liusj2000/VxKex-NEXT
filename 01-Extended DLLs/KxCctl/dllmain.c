#include "buildcfg.h"
#include "kxcctlp.h"

PKEX_PROCESS_DATA KexData = NULL;
HMODULE CctlDllHandle = NULL;

BOOL WINAPI DllMain(
	IN	HMODULE		DllHandle,
	IN	ULONG		Reason,
	IN	PCONTEXT	Context)
{
	if (Reason == DLL_PROCESS_ATTACH) {
		LdrDisableThreadCalloutsForDll(DllHandle);
		KexDataInitialize(&KexData);
		CctlDllHandle = DllHandle;
	}

	return TRUE;
}
