///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     engine.c
//
// Abstract:
//
//     Loads PDFium, which parses and draws PDF files.
//
//     The file is called kexpdfium.dll and not pdfium.dll, because many
//     programs come with their own pdfium.dll, and two DLLs with the same name
//     would be mixed up. The name must not begin with "Kx", because VxKex
//     treats such DLLs as its own and doesn't rewrite their imports.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxpdfp.h"

PDFIUM_API Pdfium;

STATIC CRITICAL_SECTION EngineLock;
STATIC BOOLEAN EngineInitialized = FALSE;

VOID PdfInitializeLock(
	VOID)
{
	InitializeCriticalSection(&EngineLock);
}

VOID PdfLock(
	VOID)
{
	EnterCriticalSection(&EngineLock);
}

VOID PdfUnlock(
	VOID)
{
	LeaveCriticalSection(&EngineLock);
}

STATIC HRESULT LoadEngine(
	VOID)
{
	STATIC CONST PCSTR FunctionNames[] = {
#define X(ReturnType, Name, Parameters) #Name,
		PDFIUM_FUNCTIONS(X)
#undef X
	};

	WCHAR Path[MAX_PATH];
	PWSTR FileName;
	HMODULE Module;
	FARPROC *Functions;
	ULONG Length;
	ULONG LastError;
	ULONG Index;

	STATIC_ASSERT (sizeof(PDFIUM_API) == ARRAYSIZE(FunctionNames) * sizeof(FARPROC));

	// The engine is in the same directory as this DLL.
	if (!GetModuleHandleExW(
		GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		(PCWSTR) LoadEngine,
		&Module)) {

		return HRESULT_FROM_WIN32(GetLastError());
	}

	Length = GetModuleFileNameW(Module, Path, ARRAYSIZE(Path));

	if (Length == 0 || Length >= ARRAYSIZE(Path)) {
		return E_FAIL;
	}

	FileName = wcsrchr(Path, L'\\');

	if (!FileName) {
		return E_FAIL;
	}

	*(FileName + 1) = L'\0';

	if (FAILED(StringCchCatW(Path, ARRAYSIZE(Path), L"kexpdfium.dll"))) {
		return E_FAIL;
	}

	Module = LoadLibraryExW(Path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);

	if (!Module) {
		LastError = GetLastError();
		KexLogErrorEvent(L"Failed to load the PDF engine %s (error %lu)", Path, LastError);
		return LastError ? HRESULT_FROM_WIN32(LastError) : E_FAIL;
	}

	Functions = (FARPROC *) &Pdfium;

	for (Index = 0; Index < ARRAYSIZE(FunctionNames); ++Index) {
		Functions[Index] = GetProcAddress(Module, FunctionNames[Index]);

		if (!Functions[Index]) {
			KexLogErrorEvent(L"The PDF engine doesn't export %hs", FunctionNames[Index]);
			FreeLibrary(Module);
			return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
		}
	}

	Pdfium.FPDF_InitLibrary();
	return S_OK;
}

HRESULT PdfInitializeEngine(
	VOID)
{
	HRESULT Result;

	Result = S_OK;
	PdfLock();

	if (!EngineInitialized) {
		Result = LoadEngine();

		if (SUCCEEDED(Result)) {
			EngineInitialized = TRUE;
		}
	}

	PdfUnlock();
	return Result;
}
