#include "buildcfg.h"
#include "kxmip.h"

//
// Minimal COM interface definitions so we do not pull in <mmdeviceapi.h> or
// <ole2.h> (which conflict with NOGDI in buildcfg.h).
//

#define KEX_E_ILLEGAL_METHOD_CALL	((HRESULT) 0x8000000EL)
#define KEX_COINIT_MULTITHREADED	0x0
#define KEX_CLSCTX_INPROC_SERVER	0x1
#define KEX_CLSCTX_ALL				0x17
#define KEX_ERENDER					0
#define KEX_ECAPTURE				1
#define KEX_ECONSOLE				0

#define KEX_MMDEVAPI_SWD_PREFIX		L"\\\\?\\SWD#MMDEVAPI#"
#define KEX_MMDEVAPI_SWD_PREFIX_CCH	17

STATIC CONST GUID KexIID_IUnknown = {
	0x00000000, 0x0000, 0x0000, { 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 }
};

STATIC CONST GUID KexIID_IAgileObject = {
	0x94EA2B94, 0xE9CC, 0x49E0, { 0xC0, 0xFF, 0xEE, 0x64, 0xCA, 0x8F, 0x5B, 0x90 }
};

STATIC CONST GUID KexIID_IActivateAudioInterfaceAsyncOperation = {
	0x72A22D78, 0xCDE4, 0x431D, { 0xB8, 0xCC, 0x84, 0x3A, 0x71, 0x19, 0x9B, 0x6D }
};

STATIC CONST GUID KexCLSID_MMDeviceEnumerator = {
	0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E }
};

STATIC CONST GUID KexIID_IMMDeviceEnumerator = {
	0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 }
};

typedef struct KXMI_IUNKNOWN KXMI_IUNKNOWN;

typedef struct KXMI_IUNKNOWN_VTBL {
	HRESULT (STDMETHODCALLTYPE *QueryInterface)(
		IN	KXMI_IUNKNOWN	*This,
		IN	const GUID		*RefIID,
		OUT	PVOID			*Object);
	ULONG (STDMETHODCALLTYPE *AddRef)(
		IN	KXMI_IUNKNOWN	*This);
	ULONG (STDMETHODCALLTYPE *Release)(
		IN	KXMI_IUNKNOWN	*This);
} KXMI_IUNKNOWN_VTBL;

struct KXMI_IUNKNOWN {
	CONST KXMI_IUNKNOWN_VTBL *lpVtbl;
};

typedef struct IActivateAudioInterfaceAsyncOperation IActivateAudioInterfaceAsyncOperation;

typedef struct IActivateAudioInterfaceAsyncOperationVtbl {
	HRESULT (STDMETHODCALLTYPE *QueryInterface)(
		IN	IActivateAudioInterfaceAsyncOperation	*This,
		IN	const GUID								*RefIID,
		OUT	PVOID									*Object);
	ULONG (STDMETHODCALLTYPE *AddRef)(
		IN	IActivateAudioInterfaceAsyncOperation	*This);
	ULONG (STDMETHODCALLTYPE *Release)(
		IN	IActivateAudioInterfaceAsyncOperation	*This);
	HRESULT (STDMETHODCALLTYPE *GetActivateResult)(
		IN	IActivateAudioInterfaceAsyncOperation	*This,
		OUT	HRESULT									*ActivateResult,
		OUT	KXMI_IUNKNOWN							**ActivatedInterface);
} IActivateAudioInterfaceAsyncOperationVtbl;

struct IActivateAudioInterfaceAsyncOperation {
	CONST IActivateAudioInterfaceAsyncOperationVtbl *lpVtbl;
};

typedef struct IActivateAudioInterfaceCompletionHandler IActivateAudioInterfaceCompletionHandler;

typedef struct IActivateAudioInterfaceCompletionHandlerVtbl {
	HRESULT (STDMETHODCALLTYPE *QueryInterface)(
		IN	IActivateAudioInterfaceCompletionHandler	*This,
		IN	const GUID									*RefIID,
		OUT	PVOID										*Object);
	ULONG (STDMETHODCALLTYPE *AddRef)(
		IN	IActivateAudioInterfaceCompletionHandler	*This);
	ULONG (STDMETHODCALLTYPE *Release)(
		IN	IActivateAudioInterfaceCompletionHandler	*This);
	HRESULT (STDMETHODCALLTYPE *ActivateCompleted)(
		IN	IActivateAudioInterfaceCompletionHandler	*This,
		IN	IActivateAudioInterfaceAsyncOperation		*ActivateOperation);
} IActivateAudioInterfaceCompletionHandlerVtbl;

struct IActivateAudioInterfaceCompletionHandler {
	CONST IActivateAudioInterfaceCompletionHandlerVtbl *lpVtbl;
};

typedef struct KXMI_IMMDEVICE KXMI_IMMDEVICE;

typedef struct KXMI_IMMDEVICE_VTBL {
	HRESULT (STDMETHODCALLTYPE *QueryInterface)(
		IN	KXMI_IMMDEVICE	*This,
		IN	const GUID		*RefIID,
		OUT	PVOID			*Object);
	ULONG (STDMETHODCALLTYPE *AddRef)(
		IN	KXMI_IMMDEVICE	*This);
	ULONG (STDMETHODCALLTYPE *Release)(
		IN	KXMI_IMMDEVICE	*This);
	HRESULT (STDMETHODCALLTYPE *Activate)(
		IN	KXMI_IMMDEVICE	*This,
		IN	const GUID		*RefIID,
		IN	DWORD			ClsCtx,
		IN	PVOID			ActivationParams OPTIONAL,
		OUT	PVOID			*Interface);
} KXMI_IMMDEVICE_VTBL;

struct KXMI_IMMDEVICE {
	CONST KXMI_IMMDEVICE_VTBL *lpVtbl;
};

typedef struct KXMI_IMMDEVICEENUMERATOR KXMI_IMMDEVICEENUMERATOR;

typedef struct KXMI_IMMDEVICEENUMERATOR_VTBL {
	HRESULT (STDMETHODCALLTYPE *QueryInterface)(
		IN	KXMI_IMMDEVICEENUMERATOR	*This,
		IN	const GUID					*RefIID,
		OUT	PVOID						*Object);
	ULONG (STDMETHODCALLTYPE *AddRef)(
		IN	KXMI_IMMDEVICEENUMERATOR	*This);
	ULONG (STDMETHODCALLTYPE *Release)(
		IN	KXMI_IMMDEVICEENUMERATOR	*This);
	HRESULT (STDMETHODCALLTYPE *EnumAudioEndpoints)(
		IN	KXMI_IMMDEVICEENUMERATOR	*This,
		IN	ULONG						DataFlow,
		IN	DWORD						StateMask,
		OUT	PVOID						*Devices);
	HRESULT (STDMETHODCALLTYPE *GetDefaultAudioEndpoint)(
		IN	KXMI_IMMDEVICEENUMERATOR	*This,
		IN	ULONG						DataFlow,
		IN	ULONG						Role,
		OUT	KXMI_IMMDEVICE				**Endpoint);
	HRESULT (STDMETHODCALLTYPE *GetDevice)(
		IN	KXMI_IMMDEVICEENUMERATOR	*This,
		IN	PCWSTR						DeviceId,
		OUT	KXMI_IMMDEVICE				**Device);
} KXMI_IMMDEVICEENUMERATOR_VTBL;

struct KXMI_IMMDEVICEENUMERATOR {
	CONST KXMI_IMMDEVICEENUMERATOR_VTBL *lpVtbl;
};

typedef struct _KXMI_PROPVARIANT_STORAGE {
	USHORT	vt;
	USHORT	wReserved1;
	USHORT	wReserved2;
	USHORT	wReserved3;
	union {
		ULONGLONG	Align64;
		ULONG_PTR	Data[2];
	} Payload;
} KXMI_PROPVARIANT_STORAGE;

C_ASSERT(sizeof(KXMI_PROPVARIANT_STORAGE) == (sizeof(PVOID) == 8 ? 24 : 16));

typedef HRESULT (WINAPI *PFN_COINITIALIZEEX)(
	IN	PVOID	Reserved,
	IN	DWORD	CoInit);

typedef VOID (WINAPI *PFN_COUNINITIALIZE)(
	VOID);

typedef HRESULT (WINAPI *PFN_COCREATEINSTANCE)(
	IN	const GUID	*Clsid,
	IN	PVOID		OuterUnknown,
	IN	DWORD		ClsContext,
	IN	const GUID	*RefIID,
	OUT	PVOID		*Interface);

typedef HRESULT (WINAPI *PFN_PROPVARIANTCOPY)(
	OUT	KXMI_PROPVARIANT_STORAGE		*Dest,
	IN	CONST KXMI_PROPVARIANT_STORAGE	*Src);

typedef HRESULT (WINAPI *PFN_PROPVARIANTCLEAR)(
	IN OUT	KXMI_PROPVARIANT_STORAGE	*PropVar);

typedef struct _KXMI_OLE32_API {
	HMODULE					Ole32Module;
	PFN_COINITIALIZEEX		CoInitializeEx;
	PFN_COUNINITIALIZE		CoUninitialize;
	PFN_COCREATEINSTANCE	CoCreateInstance;
	PFN_PROPVARIANTCOPY		PropVariantCopy;
	PFN_PROPVARIANTCLEAR	PropVariantClear;
} KXMI_OLE32_API;

STATIC KXMI_OLE32_API * VOLATILE g_Ole32Api = NULL;

typedef struct _KXMI_ACTIVATE_AUDIO_OPERATION {
	CONST IActivateAudioInterfaceAsyncOperationVtbl	*lpVtbl;
	VOLATILE LONG									RefCount;
	VOLATILE LONG									Completed;
	HRESULT											ActivateResult;
	KXMI_IUNKNOWN									*ActivatedInterface;
	PWSTR											DeviceInterfacePath;
	GUID											Riid;
	BOOLEAN											HasActivationParams;
	KXMI_PROPVARIANT_STORAGE						ActivationParams;
	IActivateAudioInterfaceCompletionHandler		*CompletionHandler;
	KXMI_OLE32_API									*Ole32;
} KXMI_ACTIVATE_AUDIO_OPERATION;

STATIC HMODULE LoadSystemOle32(
	VOID)
{
	PTEB Teb;
	BOOLEAN ReEntrant;
	HMODULE Module;
	UINT SysDirLength;
	SIZE_T SafePathLength;
	PWSTR SafePath;
	UINT Result;

	Teb = NtCurrentTeb();
	ReEntrant = Teb->KexLdrShouldRewriteDll;
	Teb->KexLdrShouldRewriteDll = FALSE;

	Module = NULL;
	SysDirLength = GetSystemDirectoryW(NULL, 0);

	if (SysDirLength != 0) {
		SafePathLength = (SIZE_T) SysDirLength + 1 + 9 + 1; // "\" + "ole32.dll" + NUL
		SafePath = SafeAlloc(WCHAR, SafePathLength);

		if (SafePath) {
			Result = GetSystemDirectoryW(SafePath, SysDirLength);
			if (Result > 0 && Result < SysDirLength) {
				if (SUCCEEDED(StringCchCatW(SafePath, SafePathLength, L"\\ole32.dll"))) {
					Module = LoadLibraryW(SafePath);
				}
			}
			SafeFree(SafePath);
		}
	}

	if (!Module) {
		Module = LoadLibraryW(L"ole32.dll");
	}

	Teb->KexLdrShouldRewriteDll = ReEntrant;
	return Module;
}

STATIC HRESULT EnsureOle32ApiLoaded(
	OUT	KXMI_OLE32_API	**ApiOut)
{
	KXMI_OLE32_API *Api;
	KXMI_OLE32_API *Existing;
	HMODULE Ole32;

	Api = g_Ole32Api;
	if (Api) {
		*ApiOut = Api;
		return S_OK;
	}

	Ole32 = LoadSystemOle32();
	if (!Ole32) {
		DWORD LastError = GetLastError();
		return LastError ? HRESULT_FROM_WIN32(LastError) : E_FAIL;
	}

	Api = SafeAlloc(KXMI_OLE32_API, 1);
	if (!Api) {
		FreeLibrary(Ole32);
		return E_OUTOFMEMORY;
	}

	Api->Ole32Module = Ole32;
	Api->CoInitializeEx = (PFN_COINITIALIZEEX) GetProcAddress(Ole32, "CoInitializeEx");
	Api->CoUninitialize = (PFN_COUNINITIALIZE) GetProcAddress(Ole32, "CoUninitialize");
	Api->CoCreateInstance = (PFN_COCREATEINSTANCE) GetProcAddress(Ole32, "CoCreateInstance");
	Api->PropVariantCopy = (PFN_PROPVARIANTCOPY) GetProcAddress(Ole32, "PropVariantCopy");
	Api->PropVariantClear = (PFN_PROPVARIANTCLEAR) GetProcAddress(Ole32, "PropVariantClear");

	if (!Api->CoInitializeEx ||
		!Api->CoUninitialize ||
		!Api->CoCreateInstance ||
		!Api->PropVariantCopy ||
		!Api->PropVariantClear) {

		FreeLibrary(Ole32);
		SafeFree(Api);
		return E_FAIL;
	}

	Existing = (KXMI_OLE32_API *) InterlockedCompareExchangePointer(
		(PVOID VOLATILE *) &g_Ole32Api,
		Api,
		NULL);

	if (Existing != NULL) {
		FreeLibrary(Ole32);
		SafeFree(Api);
		Api = Existing;
	}

	*ApiOut = Api;
	return S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE ActivateOp_QueryInterface(
	IN	IActivateAudioInterfaceAsyncOperation	*This,
	IN	const GUID								*RefIID,
	OUT	PVOID									*Object)
{
	if (!Object) {
		return E_POINTER;
	}

	*Object = NULL;

	if (!RefIID) {
		return E_INVALIDARG;
	}

	if (memcmp(RefIID, &KexIID_IUnknown, sizeof(GUID)) == 0 ||
		memcmp(RefIID, &KexIID_IActivateAudioInterfaceAsyncOperation, sizeof(GUID)) == 0 ||
		memcmp(RefIID, &KexIID_IAgileObject, sizeof(GUID)) == 0) {

		*Object = This;
		This->lpVtbl->AddRef(This);
		return S_OK;
	}

	return E_NOINTERFACE;
}

STATIC ULONG STDMETHODCALLTYPE ActivateOp_AddRef(
	IN	IActivateAudioInterfaceAsyncOperation	*This)
{
	KXMI_ACTIVATE_AUDIO_OPERATION *Op = (KXMI_ACTIVATE_AUDIO_OPERATION *) This;
	return (ULONG) InterlockedIncrement(&Op->RefCount);
}

STATIC ULONG STDMETHODCALLTYPE ActivateOp_Release(
	IN	IActivateAudioInterfaceAsyncOperation	*This)
{
	KXMI_ACTIVATE_AUDIO_OPERATION *Op = (KXMI_ACTIVATE_AUDIO_OPERATION *) This;
	LONG NewRefCount;

	NewRefCount = InterlockedDecrement(&Op->RefCount);
	if (NewRefCount == 0) {
		if (Op->ActivatedInterface) {
			Op->ActivatedInterface->lpVtbl->Release(Op->ActivatedInterface);
			Op->ActivatedInterface = NULL;
		}

		if (Op->CompletionHandler) {
			Op->CompletionHandler->lpVtbl->Release(Op->CompletionHandler);
			Op->CompletionHandler = NULL;
		}

		if (Op->HasActivationParams && Op->Ole32 && Op->Ole32->PropVariantClear) {
			Op->Ole32->PropVariantClear(&Op->ActivationParams);
			Op->HasActivationParams = FALSE;
		}

		SafeFree(Op->DeviceInterfacePath);
		SafeFree(Op);
	}

	return (ULONG) NewRefCount;
}

STATIC HRESULT STDMETHODCALLTYPE ActivateOp_GetActivateResult(
	IN	IActivateAudioInterfaceAsyncOperation	*This,
	OUT	HRESULT									*ActivateResult,
	OUT	KXMI_IUNKNOWN							**ActivatedInterface)
{
	KXMI_ACTIVATE_AUDIO_OPERATION *Op = (KXMI_ACTIVATE_AUDIO_OPERATION *) This;

	if (!ActivateResult || !ActivatedInterface) {
		return E_POINTER;
	}

	if (!InterlockedCompareExchange(&Op->Completed, 0, 0)) {
		*ActivateResult = E_PENDING;
		*ActivatedInterface = NULL;
		return KEX_E_ILLEGAL_METHOD_CALL;
	}

	*ActivateResult = Op->ActivateResult;

	if (SUCCEEDED(Op->ActivateResult) && Op->ActivatedInterface != NULL) {
		Op->ActivatedInterface->lpVtbl->AddRef(Op->ActivatedInterface);
		*ActivatedInterface = Op->ActivatedInterface;
	} else {
		*ActivatedInterface = NULL;
	}

	return S_OK;
}

STATIC CONST IActivateAudioInterfaceAsyncOperationVtbl g_ActivateOpVtbl = {
	ActivateOp_QueryInterface,
	ActivateOp_AddRef,
	ActivateOp_Release,
	ActivateOp_GetActivateResult
};

STATIC BOOLEAN KexWcsEqualI(
	IN	PCWSTR	Left,
	IN	PCWSTR	Right)
{
	while (*Left && *Right) {
		WCHAR A = *Left++;
		WCHAR B = *Right++;

		if (A >= L'A' && A <= L'Z') A += (L'a' - L'A');
		if (B >= L'A' && B <= L'Z') B += (L'a' - L'A');
		if (A != B) return FALSE;
	}

	return (*Left == L'\0' && *Right == L'\0');
}

STATIC ULONG WINAPI ActivateAudioInterfaceWorkerProc(
	IN	PVOID	Context)
{
	KXMI_ACTIVATE_AUDIO_OPERATION *Op;
	KXMI_OLE32_API *Ole32;
	HRESULT CoInitHr;
	BOOLEAN ShouldUninit;
	HRESULT Hr;
	KXMI_IMMDEVICEENUMERATOR *Enumerator;
	KXMI_IMMDEVICE *Device;
	KXMI_IUNKNOWN *ActivatedInterface;
	IActivateAudioInterfaceCompletionHandler *Handler;
	PWSTR EndpointId;

	Op = (KXMI_ACTIVATE_AUDIO_OPERATION *) Context;
	Ole32 = Op->Ole32;
	Enumerator = NULL;
	Device = NULL;
	ActivatedInterface = NULL;
	EndpointId = NULL;

	CoInitHr = Ole32->CoInitializeEx(NULL, KEX_COINIT_MULTITHREADED);
	ShouldUninit = SUCCEEDED(CoInitHr);

	if (FAILED(CoInitHr) && CoInitHr != RPC_E_CHANGED_MODE) {
		Hr = CoInitHr;
		goto Complete;
	}

	Hr = Ole32->CoCreateInstance(
		&KexCLSID_MMDeviceEnumerator,
		NULL,
		KEX_CLSCTX_INPROC_SERVER,
		&KexIID_IMMDeviceEnumerator,
		(PVOID *) &Enumerator);

	if (FAILED(Hr) || !Enumerator) {
		if (SUCCEEDED(Hr)) {
			Hr = E_FAIL;
		}
		goto Complete;
	}

	if (KexWcsEqualI(Op->DeviceInterfacePath, L"{E6327CAD-DCEC-4949-AE8A-991E976A79D2}")) {
		Hr = Enumerator->lpVtbl->GetDefaultAudioEndpoint(
			Enumerator,
			KEX_ERENDER,
			KEX_ECONSOLE,
			&Device);
	} else if (KexWcsEqualI(Op->DeviceInterfacePath, L"{2EEF81BE-33FA-4800-9670-1CD474972C3F}")) {
		Hr = Enumerator->lpVtbl->GetDefaultAudioEndpoint(
			Enumerator,
			KEX_ECAPTURE,
			KEX_ECONSOLE,
			&Device);
	} else if (_wcsnicmp(Op->DeviceInterfacePath, KEX_MMDEVAPI_SWD_PREFIX, KEX_MMDEVAPI_SWD_PREFIX_CCH) == 0) {
		PCWSTR IdStart = Op->DeviceInterfacePath + KEX_MMDEVAPI_SWD_PREFIX_CCH;
		PCWSTR IdEnd = wcschr(IdStart, L'#');

		if (IdEnd && IdEnd > IdStart) {
			SIZE_T IdCch = (SIZE_T) (IdEnd - IdStart);
			EndpointId = SafeAlloc(WCHAR, IdCch + 1);
			if (!EndpointId) {
				Hr = E_OUTOFMEMORY;
				goto Complete;
			}
			RtlCopyMemory(EndpointId, IdStart, IdCch * sizeof(WCHAR));
			EndpointId[IdCch] = L'\0';

			Hr = Enumerator->lpVtbl->GetDevice(Enumerator, EndpointId, &Device);
		} else {
			Hr = Enumerator->lpVtbl->GetDevice(Enumerator, Op->DeviceInterfacePath, &Device);
		}
	} else {
		Hr = Enumerator->lpVtbl->GetDevice(Enumerator, Op->DeviceInterfacePath, &Device);
	}

	if (SUCCEEDED(Hr) && Device) {
		Hr = Device->lpVtbl->Activate(
			Device,
			&Op->Riid,
			KEX_CLSCTX_ALL,
			Op->HasActivationParams ? &Op->ActivationParams : NULL,
			(PVOID *) &ActivatedInterface);
	}

Complete:
	SafeFree(EndpointId);

	if (SUCCEEDED(Hr) && ActivatedInterface) {
		Op->ActivateResult = Hr;
		Op->ActivatedInterface = ActivatedInterface;
	} else {
		if (ActivatedInterface) {
			ActivatedInterface->lpVtbl->Release(ActivatedInterface);
		}
		Op->ActivateResult = SUCCEEDED(Hr) ? E_FAIL : Hr;
		Op->ActivatedInterface = NULL;
	}

	InterlockedExchange(&Op->Completed, 1);

	Handler = Op->CompletionHandler;
	Op->CompletionHandler = NULL;
	if (Handler) {
		Handler->lpVtbl->ActivateCompleted(Handler, (IActivateAudioInterfaceAsyncOperation *) Op);
		Handler->lpVtbl->Release(Handler);
	}

	if (Device) {
		Device->lpVtbl->Release(Device);
	}

	if (Enumerator) {
		Enumerator->lpVtbl->Release(Enumerator);
	}

	if (ShouldUninit) {
		Ole32->CoUninitialize();
	}

	Op->lpVtbl->Release((IActivateAudioInterfaceAsyncOperation *) Op);
	return 0;
}

KXMIAPI HRESULT WINAPI ActivateAudioInterfaceAsync(
	IN	PCWSTR										DeviceInterfacePath,
	IN	const GUID									*RefIID,
	IN	PVOID										ActivationParams OPTIONAL,
	IN	IActivateAudioInterfaceCompletionHandler	*CompletionHandler,
	OUT	IActivateAudioInterfaceAsyncOperation		**ActivationOperation)
{
	KXMI_OLE32_API *Ole32;
	KXMI_ACTIVATE_AUDIO_OPERATION *Op;
	SIZE_T PathCch;
	HRESULT Hr;

	if (!ActivationOperation) {
		return E_POINTER;
	}

	*ActivationOperation = NULL;

	if (!DeviceInterfacePath || !RefIID || !CompletionHandler) {
		return E_INVALIDARG;
	}

	if (KexWcsEqualI(DeviceInterfacePath, L"VAD\\Process_Loopback")) {
		KexLogWarningEvent(
			L"ActivateAudioInterfaceAsync: VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK is not supported on Windows 7");
		return E_NOTIMPL;
	}

	Hr = EnsureOle32ApiLoaded(&Ole32);
	if (FAILED(Hr)) {
		return Hr;
	}

	Op = SafeAlloc(KXMI_ACTIVATE_AUDIO_OPERATION, 1);
	if (!Op) {
		return E_OUTOFMEMORY;
	}

	RtlZeroMemory(Op, sizeof(*Op));
	Op->lpVtbl = &g_ActivateOpVtbl;
	Op->RefCount = 2; // One ref for caller, one ref for worker thread
	Op->Ole32 = Ole32;
	Op->Riid = *RefIID;

	PathCch = wcslen(DeviceInterfacePath) + 1;
	Op->DeviceInterfacePath = SafeAlloc(WCHAR, PathCch);
	if (!Op->DeviceInterfacePath) {
		SafeFree(Op);
		return E_OUTOFMEMORY;
	}
	RtlCopyMemory(Op->DeviceInterfacePath, DeviceInterfacePath, PathCch * sizeof(WCHAR));

	if (ActivationParams) {
		Hr = Ole32->PropVariantCopy(
			&Op->ActivationParams,
			(CONST KXMI_PROPVARIANT_STORAGE *) ActivationParams);

		if (FAILED(Hr)) {
			SafeFree(Op->DeviceInterfacePath);
			SafeFree(Op);
			return Hr;
		}
		Op->HasActivationParams = TRUE;
	}

	CompletionHandler->lpVtbl->AddRef(CompletionHandler);
	Op->CompletionHandler = CompletionHandler;

	// Publish the out-parameter before queuing the worker to avoid racing
	// with ActivateCompleted reading the caller's pointer.
	*ActivationOperation = (IActivateAudioInterfaceAsyncOperation *) Op;

	if (!QueueUserWorkItem(ActivateAudioInterfaceWorkerProc, Op, WT_EXECUTEDEFAULT)) {
		DWORD LastError = GetLastError();
		*ActivationOperation = NULL;
		Op->lpVtbl->Release((IActivateAudioInterfaceAsyncOperation *) Op);
		Op->lpVtbl->Release((IActivateAudioInterfaceAsyncOperation *) Op);
		return LastError ? HRESULT_FROM_WIN32(LastError) : E_FAIL;
	}

	return S_OK;
}
