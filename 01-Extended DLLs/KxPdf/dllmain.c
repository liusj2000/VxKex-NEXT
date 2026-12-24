#include "buildcfg.h"
#include <InitGuid.h>
#include "kxpdfp.h"

PKEX_PROCESS_DATA KexData = NULL;

BOOL WINAPI DllMain(
	IN	HMODULE		DllHandle,
	IN	ULONG		Reason,
	IN	PCONTEXT	Context)
{
	if (Reason == DLL_PROCESS_ATTACH) {
		LdrDisableThreadCalloutsForDll(DllHandle);
		KexDataInitialize(&KexData);
		PdfInitializeLock();
	}

	return TRUE;
}

KXPDFAPI HRESULT WINAPI DllGetActivationFactory(
	IN	HSTRING				ActivatableClassId,
	OUT	IActivationFactory	**Factory)
{
	PCWSTR ClassName;
	PPDF_OBJECT FactoryObject;
	HRESULT Result;

	if (!Factory) {
		return E_POINTER;
	}

	*Factory = NULL;
	ClassName = WindowsGetStringRawBuffer(ActivatableClassId, NULL);

	if (StringEqual(ClassName, L"Windows.Data.Pdf.PdfDocument")) {
		FactoryObject = &PdfDocumentFactory;
	} else if (StringEqual(ClassName, L"Windows.Data.Pdf.PdfPageRenderOptions")) {
		FactoryObject = &PdfPageRenderOptionsFactory;
	} else {
		return CLASS_E_CLASSNOTAVAILABLE;
	}

	Result = PdfPinModule();
	if (FAILED(Result)) {
		return Result;
	}

	PdfAddRef(FactoryObject);
	*Factory = (IActivationFactory *) FactoryObject;
	return S_OK;
}

KXPDFAPI HRESULT WINAPI DllCanUnloadNow(
	VOID)
{
	return S_FALSE;
}
