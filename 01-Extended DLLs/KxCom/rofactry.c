#include "buildcfg.h"
#include "kxcomp.h"

//
// Windows.Data.Pdf is implemented by KxPdf.dll, which is only loaded when a
// program asks for one of its classes.
//
// Returns S_FALSE if the class doesn't belong to Windows.Data.Pdf.
//
STATIC HRESULT GetPdfActivationFactory(
	IN	HSTRING				ActivatableClassId,
	OUT	IActivationFactory	**Factory)
{
	typedef HRESULT (WINAPI *PFN_DLL_GET_ACTIVATION_FACTORY)(HSTRING, IActivationFactory **);

	STATIC CONST WCHAR Prefix[] = L"Windows.Data.Pdf.";
	STATIC VOLATILE PFN_DLL_GET_ACTIVATION_FACTORY CachedFunction = NULL;
	PFN_DLL_GET_ACTIVATION_FACTORY DllGetActivationFactory;
	WCHAR Path[MAX_PATH];
	PWSTR FileName;
	PCWSTR ClassName;
	HMODULE Module;
	ULONG Length;

	*Factory = NULL;
	ClassName = WindowsGetStringRawBuffer(ActivatableClassId, NULL);

	if (!ClassName || wcsncmp(ClassName, Prefix, ARRAYSIZE(Prefix) - 1) != 0) {
		return S_FALSE;
	}

	DllGetActivationFactory = CachedFunction;

	if (!DllGetActivationFactory) {
		// KxPdf.dll is in the same directory as this DLL.
		if (!GetModuleHandleExW(
			GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			(PCWSTR) GetPdfActivationFactory,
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

		if (FAILED(StringCchCatW(Path, ARRAYSIZE(Path), L"KxPdf.dll"))) {
			return E_FAIL;
		}

		// Not unloaded, because it contains the code of the objects it creates.
		Module = LoadLibraryExW(Path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);

		if (!Module) {
			ULONG LastError;

			LastError = GetLastError();
			KexLogWarningEvent(L"Failed to load %s (error %lu)", Path, LastError);
			return LastError ? HRESULT_FROM_WIN32(LastError) : E_FAIL;
		}

		DllGetActivationFactory = (PFN_DLL_GET_ACTIVATION_FACTORY) GetProcAddress(
			Module,
			"DllGetActivationFactory");

		if (!DllGetActivationFactory) {
			return HRESULT_FROM_WIN32(GetLastError());
		}

		CachedFunction = DllGetActivationFactory;
	}

	return DllGetActivationFactory(ActivatableClassId, Factory);
}

KXCOMAPI HRESULT WINAPI RoGetActivationFactory(
	IN	HSTRING	ActivatableClassId,
	IN	REFIID	RefIID,
	OUT	PPVOID	Factory)
{
	LPOLESTR RefIIDAsString;
	IActivationFactory *PdfFactory;
	HRESULT Result;

	StringFromIID(RefIID, &RefIIDAsString);

	KexLogDetailEvent(
		L"RoGetActivationFactory called\r\n\r\n"
		L"ActivatableClassId: %s\r\n"
		L"IID:                %s",
		WindowsGetStringRawBuffer(ActivatableClassId, NULL),
		RefIIDAsString);

	CoTaskMemFree(RefIIDAsString);

	Result = GetPdfActivationFactory(ActivatableClassId, &PdfFactory);

	if (Result != S_FALSE) {
		*Factory = NULL;

		if (SUCCEEDED(Result)) {
			Result = PdfFactory->lpVtbl->QueryInterface(PdfFactory, RefIID, Factory);
			PdfFactory->lpVtbl->Release(PdfFactory);
		}

		return Result;
	}

	return CActivationFactory_QueryInterface(&CActivationFactory, RefIID, Factory);
}

// Added for Cavalry
KXCOMAPI HRESULT WINAPI RoRegisterActivationFactories(
	IN	HSTRING					*ActivatableClassIds,
	IN	PPVOID					ActivationFactoryCallbacks,
	IN	ULONG					Count,
	OUT	PRO_REGISTRATION_COOKIE	Cookie)
{
	KexLogWarningEvent(L"Unimplemented function RoRegisterActivationFactories called.");
	return E_NOTIMPL;
}

// Added for Cavalry
KXCOMAPI VOID WINAPI RoRevokeActivationFactories(
	IN	RO_REGISTRATION_COOKIE	Cookie)
{
	KexLogWarningEvent(L"Unimplemented function RoRevokeActivationFactories called.");
	return;
}

KXCOMAPI HRESULT WINAPI RoActivateInstance(
	IN	HSTRING			ActivatableClassId,
	OUT	IInspectable	**Instance)
{
	IActivationFactory *PdfFactory;
	HRESULT Result;

	ASSERT (Instance != NULL);

	KexLogDetailEvent(
		L"RoActivateInstance called: %s",
		WindowsGetStringRawBuffer(ActivatableClassId, NULL));

	Result = GetPdfActivationFactory(ActivatableClassId, &PdfFactory);

	if (Result != S_FALSE) {
		*Instance = NULL;

		if (SUCCEEDED(Result)) {
			Result = PdfFactory->lpVtbl->ActivateInstance(PdfFactory, Instance);
			PdfFactory->lpVtbl->Release(PdfFactory);
		}

		return Result;
	}

	*Instance = (IInspectable *) &CActivationFactory;
	return S_OK;
}