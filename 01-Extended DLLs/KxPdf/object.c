///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     object.c
//
// Abstract:
//
//     Common implementation of IUnknown and IInspectable for the objects of
//     this DLL. All objects are agile.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxpdfp.h"

//
// The objects and the worker threads contain pointers to our code, and PDFium
// can't be unloaded safely, so this DLL is never unloaded once it's in use.
//
HRESULT PdfPinModule(
	VOID)
{
	STATIC VOLATILE LONG Pinned = FALSE;
	HMODULE Module;

	if (Pinned) {
		return S_OK;
	}

	if (!GetModuleHandleExW(
		GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
		(PCWSTR) PdfPinModule,
		&Module)) {

		return HRESULT_FROM_WIN32(GetLastError());
	}

	InterlockedExchange(&Pinned, TRUE);
	return S_OK;
}

//
// The memory after the PDF_OBJECT is filled with zeros.
//
HRESULT PdfCreateObject(
	IN	SIZE_T						Size,
	IN	CONST PDF_OBJECT_CLASS		*Class,
	IN	PCVOID						PrimaryVtbl,
	IN	PCVOID						SecondaryVtbl OPTIONAL,
	OUT	PPVOID						Object)
{
	PPDF_OBJECT NewObject;

	ASSERT (Size >= sizeof(PDF_OBJECT));

	*Object = NULL;

	NewObject = (PPDF_OBJECT) SafeAlloc(BYTE, Size);
	if (!NewObject) {
		return E_OUTOFMEMORY;
	}

	RtlZeroMemory(NewObject, Size);
	NewObject->PrimaryVtbl		= PrimaryVtbl;
	NewObject->SecondaryVtbl	= SecondaryVtbl;
	NewObject->Class			= Class;
	NewObject->RefCount			= 1;

	*Object = NewObject;
	return S_OK;
}

ULONG PdfAddRef(
	IN	PVOID	Object)
{
	return (ULONG) InterlockedIncrement(&((PPDF_OBJECT) Object)->RefCount);
}

ULONG PdfRelease(
	IN	PVOID	Object)
{
	PPDF_OBJECT ObjectHeader;
	LONG RefCount;

	ObjectHeader = (PPDF_OBJECT) Object;
	RefCount = InterlockedDecrement(&ObjectHeader->RefCount);

	if (RefCount == 0) {
		if (ObjectHeader->Class->Destroy) {
			ObjectHeader->Class->Destroy(ObjectHeader);
		}

		if (ObjectHeader->Marshaler) {
			ObjectHeader->Marshaler->lpVtbl->Release(ObjectHeader->Marshaler);
		}

		SafeFree(ObjectHeader);
	}

	return (ULONG) RefCount;
}

STATIC HRESULT QueryObject(
	IN	PPDF_OBJECT	Object,
	IN	REFIID		RefIID,
	OUT	PPVOID		Interface)
{
	CONST PDF_OBJECT_CLASS *Class;

	if (!Interface) {
		return E_POINTER;
	}

	*Interface = NULL;
	Class = Object->Class;

	if (IsEqualIID(RefIID, &IID_IUnknown) ||
		IsEqualIID(RefIID, &IID_IAgileObject) ||
		IsEqualIID(RefIID, Class->PrimaryIid) ||
		(Class->RuntimeClassName && IsEqualIID(RefIID, &IID_IInspectable)) ||
		(Class->PrivateIid && IsEqualIID(RefIID, Class->PrivateIid))) {

		*Interface = Object;
	} else if (Class->SecondaryIid && IsEqualIID(RefIID, Class->SecondaryIid)) {
		*Interface = (PVOID) &Object->SecondaryVtbl;
	} else if (IsEqualIID(RefIID, &IID_IMarshal)) {
		return KxComQueryMarshaler((IUnknown *) Object, &Object->Marshaler, Interface);
	} else {
		return E_NOINTERFACE;
	}

	PdfAddRef(Object);
	return S_OK;
}

STATIC HRESULT GetObjectIids(
	IN	PPDF_OBJECT	Object,
	OUT	PULONG		NumberOfIids,
	OUT	IID			**IidArray)
{
	IID *Array;

	if (!NumberOfIids || !IidArray) {
		return E_POINTER;
	}

	*NumberOfIids = 0;
	*IidArray = NULL;

	Array = (IID *) CoTaskMemAlloc(2 * sizeof(IID));
	if (!Array) {
		return E_OUTOFMEMORY;
	}

	Array[(*NumberOfIids)++] = *Object->Class->PrimaryIid;

	if (Object->Class->SecondaryIid) {
		Array[(*NumberOfIids)++] = *Object->Class->SecondaryIid;
	}

	*IidArray = Array;
	return S_OK;
}

STATIC HRESULT GetObjectClassName(
	IN	PPDF_OBJECT	Object,
	OUT	HSTRING		*ClassName)
{
	if (!ClassName) {
		return E_POINTER;
	}

	return WindowsCreateString(
		Object->Class->RuntimeClassName,
		(ULONG) wcslen(Object->Class->RuntimeClassName),
		ClassName);
}

HRESULT STDMETHODCALLTYPE PdfPrimary_QueryInterface(
	IN	PVOID	This,
	IN	REFIID	RefIID,
	OUT	PPVOID	Interface)
{
	return QueryObject((PPDF_OBJECT) This, RefIID, Interface);
}

ULONG STDMETHODCALLTYPE PdfPrimary_AddRef(
	IN	PVOID	This)
{
	return PdfAddRef(This);
}

ULONG STDMETHODCALLTYPE PdfPrimary_Release(
	IN	PVOID	This)
{
	return PdfRelease(This);
}

HRESULT STDMETHODCALLTYPE PdfPrimary_GetIids(
	IN	PVOID	This,
	OUT	PULONG	NumberOfIids,
	OUT	IID		**IidArray)
{
	return GetObjectIids((PPDF_OBJECT) This, NumberOfIids, IidArray);
}

HRESULT STDMETHODCALLTYPE PdfPrimary_GetRuntimeClassName(
	IN	PVOID	This,
	OUT	HSTRING	*ClassName)
{
	return GetObjectClassName((PPDF_OBJECT) This, ClassName);
}

HRESULT STDMETHODCALLTYPE PdfObject_GetTrustLevel(
	IN	PVOID		This,
	OUT	TrustLevel	*Level)
{
	if (!Level) {
		return E_POINTER;
	}

	*Level = BaseTrust;
	return S_OK;
}

HRESULT STDMETHODCALLTYPE PdfSecondary_QueryInterface(
	IN	PVOID	This,
	IN	REFIID	RefIID,
	OUT	PPVOID	Interface)
{
	return QueryObject((PPDF_OBJECT) OBJECT_FROM_SECONDARY(This), RefIID, Interface);
}

ULONG STDMETHODCALLTYPE PdfSecondary_AddRef(
	IN	PVOID	This)
{
	return PdfAddRef(OBJECT_FROM_SECONDARY(This));
}

ULONG STDMETHODCALLTYPE PdfSecondary_Release(
	IN	PVOID	This)
{
	return PdfRelease(OBJECT_FROM_SECONDARY(This));
}

HRESULT STDMETHODCALLTYPE PdfSecondary_GetIids(
	IN	PVOID	This,
	OUT	PULONG	NumberOfIids,
	OUT	IID		**IidArray)
{
	return GetObjectIids((PPDF_OBJECT) OBJECT_FROM_SECONDARY(This), NumberOfIids, IidArray);
}

HRESULT STDMETHODCALLTYPE PdfSecondary_GetRuntimeClassName(
	IN	PVOID	This,
	OUT	HSTRING	*ClassName)
{
	return GetObjectClassName((PPDF_OBJECT) OBJECT_FROM_SECONDARY(This), ClassName);
}
