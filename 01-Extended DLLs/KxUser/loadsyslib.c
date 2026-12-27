#include "buildcfg.h"
#include "kxuserp.h"

STATIC HMODULE OriginalLoadLibrary(
	LPCWSTR	FileName)
{
	PTEB Teb = NtCurrentTeb();
	BOOLEAN ReEntrant = Teb->KexLdrShouldRewriteDll;
	HMODULE Module;
	Teb->KexLdrShouldRewriteDll = FALSE;
	Module = LoadLibrary(FileName);
	Teb->KexLdrShouldRewriteDll = ReEntrant;
	return Module;
}

HMODULE LoadSystemLibrary(
	LPCWSTR	FileName)
{
	PWSTR SafePath;
	UINT SysDirLength = GetSystemDirectory(NULL, 0);
	SIZE_T SafePathLength;
	UINT GSDResult;
	HMODULE Module;
	if (SysDirLength == 0) return OriginalLoadLibrary(FileName);
	SafePathLength = SysDirLength + wcslen(FileName) + 1;
	SafePath = SafeAlloc(WCHAR, SafePathLength);
	if (!SafePath) return OriginalLoadLibrary(FileName);
	GSDResult = GetSystemDirectory(SafePath, SysDirLength);
	if (GSDResult == 0 || GSDResult >= SysDirLength) {
		SafeFree(SafePath);
		return OriginalLoadLibrary(FileName);
	}
	StringCchCat(SafePath, SafePathLength, L"\\");
	StringCchCat(SafePath, SafePathLength, FileName);
	Module = OriginalLoadLibrary(SafePath);
	SafeFree(SafePath);
	return Module;
}

//
// Windows 8 and later implement some of our functions themselves. Returns NULL if
// the system doesn't have the function. This is always the case on Windows 7, so
// there it doesn't load or search anything.
//
// GetProcAddress must not be called with a NULL module: it would search the main
// program, which may export an unrelated function with the same name.
//
FARPROC GetNewerFunction(
	IN	PCWSTR	DllName,
	IN	PCSTR	FunctionName)
{
	STATIC HMODULE User32 = NULL;
	STATIC HMODULE Shcore = NULL;
	HMODULE *Module;

	if (!KexShouldUseWorkaroundsForNewerWindows()) {
		return NULL;
	}

	Module = StringEqualI(DllName, L"user32.dll") ? &User32 : &Shcore;

	// These DLLs are never unloaded again, so the returned pointer remains valid.
	// If two threads get here at the same time, they store the same value.
	if (*Module == NULL) {
		*Module = LoadSystemLibrary(DllName);
	}

	if (*Module == NULL) {
		return NULL;
	}

	return GetProcAddress(*Module, FunctionName);
}
