///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     async.c
//
// Abstract:
//
//     Implements the Windows Runtime IAsyncAction, IAsyncOperation<T> and
//     IAsyncOperationWithProgress<T, UINT32> interfaces for work which is
//     carried out on the thread pool.
//
//     The rules follow the behavior of the WRL AsyncBase class:
//
//       - The completion delegate can be assigned once. It is invoked exactly
//         once, no matter whether it is assigned before or after the work is
//         done.
//       - GetResults can't be used until the operation is completed.
//       - Cancel changes the status immediately, but the completion delegate
//         is only invoked after the worker has stopped using its resources.
//       - Close is not permitted while the operation is running.
//
//     Delegates are called directly on the worker thread. They must be agile,
//     which is the case for C++/WinRT, WRL, .NET and Rust.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxcomp.h"

struct _KXCOM_ASYNC_OPERATION {
	union {
		IRtAsyncAction					Action;
		IRtAsyncOperation				Plain;
		IRtAsyncOperationWithProgress	WithProgress;
	};

	IRtAsyncInfo				Info;
	VOLATILE LONG				RefCount;
	PCKXCOM_ASYNC_DESCRIPTION_	Description;
	PVOID						Context;
	ULONG						Id;
	IUnknown * VOLATILE			Marshaler;

	// The fields below are protected by the lock.
	SRWLOCK						Lock;
	RtAsyncStatus				Status;
	HRESULT						ErrorCode;
	KXCOM_ASYNC_RESULT			Result;
	BOOLEAN						WorkerFinished;
	BOOLEAN						CompletedAssigned;
	BOOLEAN						Closed;
	IRtAsyncHandler				*CompletedHandler;
	IRtAsyncHandler				*ProgressHandler;
};

STATIC VOLATILE LONG NextAsyncId = 0;

//
// Objects implemented by this DLL and threads which execute its code can
// outlive the module reference of whoever loaded the DLL.
//
KXCOMAPI HRESULT WINAPI KxComPinModule(
	VOID)
{
	STATIC VOLATILE LONG Pinned = FALSE;
	HMODULE Module;

	if (Pinned) {
		return S_OK;
	}

	if (!GetModuleHandleExW(
		GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
		(PCWSTR) KxComPinModule,
		&Module)) {

		return HRESULT_FROM_WIN32(GetLastError());
	}

	InterlockedExchange(&Pinned, TRUE);
	return S_OK;
}

//
// Get the IMarshal interface of an agile object. The free threaded marshaler
// is aggregated by the object, which must release *CachedMarshaler when it is
// destroyed.
//
KXCOMAPI HRESULT WINAPI KxComQueryMarshaler(
	IN		IUnknown				*Object,
	IN OUT	IUnknown * VOLATILE		*CachedMarshaler,
	OUT		PPVOID					Marshaler)
{
	HRESULT Result;
	IUnknown *NewMarshaler;

	*Marshaler = NULL;

	if (!*CachedMarshaler) {
		Result = CoCreateFreeThreadedMarshaler(Object, &NewMarshaler);

		if (FAILED(Result)) {
			return Result;
		}

		if (InterlockedCompareExchangePointer(
			(PVOID VOLATILE *) CachedMarshaler,
			NewMarshaler,
			NULL) != NULL) {

			NewMarshaler->lpVtbl->Release(NewMarshaler);
		}
	}

	return (*CachedMarshaler)->lpVtbl->QueryInterface(
		*CachedMarshaler,
		&IID_IMarshal,
		Marshaler);
}

STATIC VOID ReleaseHandler(
	IN	IRtAsyncHandler	*Handler OPTIONAL)
{
	if (Handler) {
		Handler->lpVtbl->Release(Handler);
	}
}

//
// IUnknown and IInspectable
//

STATIC ULONG AsyncAddRef(
	IN	PKXCOM_ASYNC_OPERATION	Operation)
{
	return (ULONG) InterlockedIncrement(&Operation->RefCount);
}

STATIC ULONG AsyncRelease(
	IN	PKXCOM_ASYNC_OPERATION	Operation)
{
	LONG RefCount;

	RefCount = InterlockedDecrement(&Operation->RefCount);

	if (RefCount == 0) {
		if (Operation->Description->ResultType == KxComAsyncResultInterface &&
			Operation->Result.Interface) {

			Operation->Result.Interface->lpVtbl->Release(Operation->Result.Interface);
		}

		if (Operation->Marshaler) {
			Operation->Marshaler->lpVtbl->Release(Operation->Marshaler);
		}

		ReleaseHandler(Operation->CompletedHandler);
		ReleaseHandler(Operation->ProgressHandler);
		SafeFree(Operation);
	}

	return (ULONG) RefCount;
}

STATIC HRESULT AsyncQueryInterface(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	IN	REFIID					RefIID,
	OUT	PPVOID					Object)
{
	if (!Object) {
		return E_POINTER;
	}

	*Object = NULL;

	if (IsEqualIID(RefIID, &IID_IUnknown) ||
		IsEqualIID(RefIID, &IID_IInspectable) ||
		IsEqualIID(RefIID, &IID_IAgileObject) ||
		IsEqualIID(RefIID, Operation->Description->OperationIid)) {

		*Object = &Operation->Plain;
	} else if (IsEqualIID(RefIID, &IID_IRtAsyncInfo)) {
		*Object = &Operation->Info;
	} else if (IsEqualIID(RefIID, &IID_IMarshal)) {
		return KxComQueryMarshaler(
			(IUnknown *) &Operation->Plain,
			&Operation->Marshaler,
			Object);
	} else {
		return E_NOINTERFACE;
	}

	AsyncAddRef(Operation);
	return S_OK;
}

STATIC HRESULT AsyncGetIids(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	OUT	PULONG					NumberOfIids,
	OUT	IID						**IidArray)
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

	Array[0] = *Operation->Description->OperationIid;
	Array[1] = IID_IRtAsyncInfo;

	*NumberOfIids = 2;
	*IidArray = Array;
	return S_OK;
}

STATIC HRESULT AsyncGetRuntimeClassName(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	OUT	HSTRING					*ClassName)
{
	if (!ClassName) {
		return E_POINTER;
	}

	return WindowsCreateString(
		Operation->Description->RuntimeClassName,
		(ULONG) wcslen(Operation->Description->RuntimeClassName),
		ClassName);
}

STATIC HRESULT AsyncGetTrustLevel(
	OUT	TrustLevel				*Level)
{
	if (!Level) {
		return E_POINTER;
	}

	*Level = BaseTrust;
	return S_OK;
}

//
// IAsyncOperation and IAsyncOperationWithProgress
//

STATIC HRESULT AsyncPutCompleted(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	IN	IRtAsyncHandler			*Handler)
{
	RtAsyncStatus Status;

	AcquireSRWLockExclusive(&Operation->Lock);

	if (Operation->Closed) {
		ReleaseSRWLockExclusive(&Operation->Lock);
		return E_ILLEGAL_METHOD_CALL;
	}

	if (Operation->CompletedAssigned) {
		ReleaseSRWLockExclusive(&Operation->Lock);
		return E_ILLEGAL_DELEGATE_ASSIGNMENT;
	}

	Operation->CompletedAssigned = TRUE;

	if (!Handler) {
		ReleaseSRWLockExclusive(&Operation->Lock);
		return S_OK;
	}

	if (!Operation->WorkerFinished) {
		// The worker will invoke the delegate.
		Handler->lpVtbl->AddRef(Handler);
		Operation->CompletedHandler = Handler;
		ReleaseSRWLockExclusive(&Operation->Lock);
		return S_OK;
	}

	Status = Operation->Status;
	ReleaseSRWLockExclusive(&Operation->Lock);

	Handler->lpVtbl->Invoke(Handler, &Operation->Plain, Status);
	return S_OK;
}

STATIC HRESULT AsyncGetHandler(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	IN	IRtAsyncHandler			**Source,
	OUT	IRtAsyncHandler			**Handler)
{
	HRESULT Result;

	if (!Handler) {
		return E_POINTER;
	}

	*Handler = NULL;
	Result = S_OK;
	AcquireSRWLockShared(&Operation->Lock);

	if (Operation->Closed) {
		Result = E_ILLEGAL_METHOD_CALL;
	} else if (*Source) {
		*Handler = *Source;
		(*Handler)->lpVtbl->AddRef(*Handler);
	}

	ReleaseSRWLockShared(&Operation->Lock);
	return Result;
}

STATIC HRESULT AsyncPutProgress(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	IN	IRtAsyncHandler			*Handler)
{
	IRtAsyncHandler *OldHandler;

	if (Handler) {
		Handler->lpVtbl->AddRef(Handler);
	}

	AcquireSRWLockExclusive(&Operation->Lock);

	if (Operation->Closed) {
		ReleaseSRWLockExclusive(&Operation->Lock);
		ReleaseHandler(Handler);
		return E_ILLEGAL_METHOD_CALL;
	}

	OldHandler = Operation->ProgressHandler;
	Operation->ProgressHandler = Handler;
	ReleaseSRWLockExclusive(&Operation->Lock);

	ReleaseHandler(OldHandler);
	return S_OK;
}

STATIC HRESULT AsyncGetResults(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	OUT	PVOID					Results)
{
	HRESULT Result;

	if (!Results && Operation->Description->ResultType != KxComAsyncResultNone) {
		return E_POINTER;
	}

	Result = S_OK;
	AcquireSRWLockShared(&Operation->Lock);

	if (Operation->Closed || !Operation->WorkerFinished) {
		Result = E_ILLEGAL_METHOD_CALL;
	} else if (Operation->Status == RtAsyncStatusError) {
		Result = Operation->ErrorCode;
	} else if (Operation->Status != RtAsyncStatusCompleted) {
		Result = E_ILLEGAL_METHOD_CALL;
	}

	switch (Operation->Description->ResultType) {
	case KxComAsyncResultNone:
		break;
	case KxComAsyncResultInterface:
		*(IUnknown **) Results = NULL;

		if (SUCCEEDED(Result) && Operation->Result.Interface) {
			*(IUnknown **) Results = Operation->Result.Interface;
			Operation->Result.Interface->lpVtbl->AddRef(Operation->Result.Interface);
		}

		break;
	case KxComAsyncResultUInt32:
		*(PULONG) Results = SUCCEEDED(Result) ? Operation->Result.UInt32 : 0;
		break;
	case KxComAsyncResultBoolean:
		*(PBOOLEAN) Results = SUCCEEDED(Result) ? Operation->Result.Boolean : FALSE;
		break;
	default:
		NOT_REACHED;
	}

	ReleaseSRWLockShared(&Operation->Lock);
	return Result;
}

//
// Vtables. Each interface gets a set of functions which convert the interface
// pointer to the object and call the common implementation.
//

#define DEFINE_ASYNC_INSPECTABLE(Interface, Field) \
STATIC HRESULT STDMETHODCALLTYPE Interface##_QueryInterface(Interface *This, REFIID RefIID, PPVOID Object) \
{ return AsyncQueryInterface(CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, Field), RefIID, Object); } \
STATIC ULONG STDMETHODCALLTYPE Interface##_AddRef(Interface *This) \
{ return AsyncAddRef(CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, Field)); } \
STATIC ULONG STDMETHODCALLTYPE Interface##_Release(Interface *This) \
{ return AsyncRelease(CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, Field)); } \
STATIC HRESULT STDMETHODCALLTYPE Interface##_GetIids(Interface *This, PULONG Count, IID **Iids) \
{ return AsyncGetIids(CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, Field), Count, Iids); } \
STATIC HRESULT STDMETHODCALLTYPE Interface##_GetRuntimeClassName(Interface *This, HSTRING *Name) \
{ return AsyncGetRuntimeClassName(CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, Field), Name); } \
STATIC HRESULT STDMETHODCALLTYPE Interface##_GetTrustLevel(Interface *This, TrustLevel *Level) \
{ return AsyncGetTrustLevel(Level); }

#define DEFINE_ASYNC_COMPLETION(Interface, Field) \
STATIC HRESULT STDMETHODCALLTYPE Interface##_put_Completed(Interface *This, IRtAsyncHandler *Handler) \
{ return AsyncPutCompleted(CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, Field), Handler); } \
STATIC HRESULT STDMETHODCALLTYPE Interface##_get_Completed(Interface *This, IRtAsyncHandler **Handler) \
{ \
	PKXCOM_ASYNC_OPERATION Operation = CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, Field); \
	return AsyncGetHandler(Operation, &Operation->CompletedHandler, Handler); \
}

#define DEFINE_ASYNC_GETRESULTS(Interface, Field) \
STATIC HRESULT STDMETHODCALLTYPE Interface##_GetResults(Interface *This, PVOID Results) \
{ return AsyncGetResults(CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, Field), Results); }

#define ASYNC_INSPECTABLE_ENTRIES(Interface) \
	Interface##_QueryInterface, \
	Interface##_AddRef, \
	Interface##_Release, \
	Interface##_GetIids, \
	Interface##_GetRuntimeClassName, \
	Interface##_GetTrustLevel

DEFINE_ASYNC_INSPECTABLE(IRtAsyncOperation, Plain)
DEFINE_ASYNC_INSPECTABLE(IRtAsyncOperationWithProgress, WithProgress)
DEFINE_ASYNC_INSPECTABLE(IRtAsyncInfo, Info)
DEFINE_ASYNC_INSPECTABLE(IRtAsyncAction, Action)
DEFINE_ASYNC_COMPLETION(IRtAsyncAction, Action)
DEFINE_ASYNC_COMPLETION(IRtAsyncOperation, Plain)
DEFINE_ASYNC_COMPLETION(IRtAsyncOperationWithProgress, WithProgress)
DEFINE_ASYNC_GETRESULTS(IRtAsyncOperation, Plain)
DEFINE_ASYNC_GETRESULTS(IRtAsyncOperationWithProgress, WithProgress)

STATIC HRESULT STDMETHODCALLTYPE IRtAsyncAction_GetResults(
	IN	IRtAsyncAction	*This)
{
	return AsyncGetResults(CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, Action), NULL);
}

STATIC HRESULT STDMETHODCALLTYPE IRtAsyncOperationWithProgress_put_Progress(
	IN	IRtAsyncOperationWithProgress	*This,
	IN	IRtAsyncHandler					*Handler)
{
	return AsyncPutProgress(
		CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, WithProgress),
		Handler);
}

STATIC HRESULT STDMETHODCALLTYPE IRtAsyncOperationWithProgress_get_Progress(
	IN	IRtAsyncOperationWithProgress	*This,
	OUT	IRtAsyncHandler					**Handler)
{
	PKXCOM_ASYNC_OPERATION Operation;

	Operation = CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, WithProgress);
	return AsyncGetHandler(Operation, &Operation->ProgressHandler, Handler);
}

//
// IAsyncInfo
//

STATIC HRESULT STDMETHODCALLTYPE IRtAsyncInfo_get_Id(
	IN	IRtAsyncInfo	*This,
	OUT	PULONG			Id)
{
	PKXCOM_ASYNC_OPERATION Operation;
	BOOLEAN Closed;

	if (!Id) {
		return E_POINTER;
	}

	Operation = CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, Info);

	AcquireSRWLockShared(&Operation->Lock);
	Closed = Operation->Closed;
	ReleaseSRWLockShared(&Operation->Lock);

	*Id = Closed ? 0 : Operation->Id;
	return Closed ? E_ILLEGAL_METHOD_CALL : S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE IRtAsyncInfo_get_Status(
	IN	IRtAsyncInfo	*This,
	OUT	RtAsyncStatus	*Status)
{
	PKXCOM_ASYNC_OPERATION Operation;
	BOOLEAN Closed;

	if (!Status) {
		return E_POINTER;
	}

	Operation = CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, Info);

	AcquireSRWLockShared(&Operation->Lock);
	Closed = Operation->Closed;
	*Status = Operation->Status;
	ReleaseSRWLockShared(&Operation->Lock);

	return Closed ? E_ILLEGAL_METHOD_CALL : S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE IRtAsyncInfo_get_ErrorCode(
	IN	IRtAsyncInfo	*This,
	OUT	HRESULT			*ErrorCode)
{
	PKXCOM_ASYNC_OPERATION Operation;
	BOOLEAN Closed;

	if (!ErrorCode) {
		return E_POINTER;
	}

	Operation = CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, Info);

	AcquireSRWLockShared(&Operation->Lock);
	Closed = Operation->Closed;
	*ErrorCode = Operation->ErrorCode;
	ReleaseSRWLockShared(&Operation->Lock);

	return Closed ? E_ILLEGAL_METHOD_CALL : S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE IRtAsyncInfo_Cancel(
	IN	IRtAsyncInfo	*This)
{
	PKXCOM_ASYNC_OPERATION Operation;
	HRESULT Result;

	Operation = CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, Info);
	Result = S_OK;

	AcquireSRWLockExclusive(&Operation->Lock);

	if (Operation->Closed) {
		Result = E_ILLEGAL_METHOD_CALL;
	} else if (Operation->Status == RtAsyncStatusStarted) {
		Operation->Status = RtAsyncStatusCanceled;
		Operation->ErrorCode = HRESULT_FROM_WIN32(ERROR_CANCELLED);
	}

	ReleaseSRWLockExclusive(&Operation->Lock);
	return Result;
}

STATIC HRESULT STDMETHODCALLTYPE IRtAsyncInfo_Close(
	IN	IRtAsyncInfo	*This)
{
	PKXCOM_ASYNC_OPERATION Operation;
	HRESULT Result;

	Operation = CONTAINING_RECORD(This, KXCOM_ASYNC_OPERATION, Info);
	Result = S_OK;

	AcquireSRWLockExclusive(&Operation->Lock);

	if (Operation->WorkerFinished) {
		Operation->Closed = TRUE;
	} else {
		Result = E_ILLEGAL_STATE_CHANGE;
	}

	ReleaseSRWLockExclusive(&Operation->Lock);
	return Result;
}

STATIC CONST IRtAsyncActionVtbl AsyncActionVtbl = {
	ASYNC_INSPECTABLE_ENTRIES(IRtAsyncAction),
	IRtAsyncAction_put_Completed,
	IRtAsyncAction_get_Completed,
	IRtAsyncAction_GetResults
};

STATIC CONST IRtAsyncOperationVtbl AsyncOperationVtbl = {
	ASYNC_INSPECTABLE_ENTRIES(IRtAsyncOperation),
	IRtAsyncOperation_put_Completed,
	IRtAsyncOperation_get_Completed,
	IRtAsyncOperation_GetResults
};

STATIC CONST IRtAsyncOperationWithProgressVtbl AsyncOperationWithProgressVtbl = {
	ASYNC_INSPECTABLE_ENTRIES(IRtAsyncOperationWithProgress),
	IRtAsyncOperationWithProgress_put_Progress,
	IRtAsyncOperationWithProgress_get_Progress,
	IRtAsyncOperationWithProgress_put_Completed,
	IRtAsyncOperationWithProgress_get_Completed,
	IRtAsyncOperationWithProgress_GetResults
};

STATIC CONST IRtAsyncInfoVtbl AsyncInfoVtbl = {
	ASYNC_INSPECTABLE_ENTRIES(IRtAsyncInfo),
	IRtAsyncInfo_get_Id,
	IRtAsyncInfo_get_Status,
	IRtAsyncInfo_get_ErrorCode,
	IRtAsyncInfo_Cancel,
	IRtAsyncInfo_Close
};

//
// Called by workers. Returns FALSE if the operation has been canceled, in
// which case the worker should stop as soon as possible.
//
KXCOMAPI BOOLEAN WINAPI KxComReportAsyncProgress(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	IN	ULONG					Progress)
{
	IRtAsyncHandler *Handler;
	BOOLEAN Continue;

	AcquireSRWLockShared(&Operation->Lock);
	Continue = (Operation->Status == RtAsyncStatusStarted);
	Handler = Continue ? Operation->ProgressHandler : NULL;

	if (Handler) {
		Handler->lpVtbl->AddRef(Handler);
	}

	ReleaseSRWLockShared(&Operation->Lock);

	if (Handler) {
		Handler->lpVtbl->Invoke(Handler, &Operation->Plain, Progress);
		Handler->lpVtbl->Release(Handler);
	}

	return Continue;
}

STATIC ULONG WINAPI AsyncWorkerThread(
	IN	PVOID	Parameter)
{
	PKXCOM_ASYNC_OPERATION Operation;
	KXCOM_ASYNC_RESULT WorkerResult;
	IRtAsyncHandler *CompletedHandler;
	IRtAsyncHandler *ProgressHandler;
	RtAsyncStatus Status;
	HRESULT CoInitResult;
	HRESULT Result;
	BOOLEAN Canceled;

	Operation = (PKXCOM_ASYNC_OPERATION) Parameter;
	RtlZeroMemory(&WorkerResult, sizeof(WorkerResult));

	CoInitResult = CoInitializeEx(NULL, COINIT_MULTITHREADED);

	AcquireSRWLockShared(&Operation->Lock);
	Canceled = (Operation->Status != RtAsyncStatusStarted);
	ReleaseSRWLockShared(&Operation->Lock);

	if (Canceled) {
		Result = HRESULT_FROM_WIN32(ERROR_CANCELLED);
	} else {
		Result = Operation->Description->Worker(
			Operation,
			Operation->Context,
			&WorkerResult);
	}

	// Release the resources before anyone is told that we are finished.
	Operation->Description->Cleanup(Operation->Context);
	Operation->Context = NULL;

	AcquireSRWLockExclusive(&Operation->Lock);

	if (Operation->Status == RtAsyncStatusStarted) {
		if (SUCCEEDED(Result)) {
			Operation->Status = RtAsyncStatusCompleted;
			Operation->Result = WorkerResult;
			RtlZeroMemory(&WorkerResult, sizeof(WorkerResult));
		} else {
			Operation->Status = RtAsyncStatusError;
			Operation->ErrorCode = Result;
		}
	}

	Operation->WorkerFinished = TRUE;
	Status = Operation->Status;
	CompletedHandler = Operation->CompletedHandler;
	ProgressHandler = Operation->ProgressHandler;
	Operation->CompletedHandler = NULL;
	Operation->ProgressHandler = NULL;

	ReleaseSRWLockExclusive(&Operation->Lock);

	if (Operation->Description->ResultType == KxComAsyncResultInterface &&
		WorkerResult.Interface) {

		// Canceled at the last moment, so nobody will ask for the result.
		WorkerResult.Interface->lpVtbl->Release(WorkerResult.Interface);
	}

	ReleaseHandler(ProgressHandler);

	if (CompletedHandler) {
		CompletedHandler->lpVtbl->Invoke(CompletedHandler, &Operation->Plain, Status);
		CompletedHandler->lpVtbl->Release(CompletedHandler);
	}

	AsyncRelease(Operation);

	if (SUCCEEDED(CoInitResult)) {
		CoUninitialize();
	}

	return 0;
}

//
// Create an asynchronous operation and start it. Context is always consumed:
// Description->Cleanup is called even if this function fails.
//
// Description must remain valid indefinitely.
//
KXCOMAPI HRESULT WINAPI KxComStartAsyncOperation(
	IN	PCKXCOM_ASYNC_DESCRIPTION_	Description,
	IN	PVOID						Context,
	OUT	PPVOID						OperationInterface)
{
	PKXCOM_ASYNC_OPERATION Operation;
	HRESULT Result;

	ASSERT (Description != NULL);
	ASSERT (OperationInterface != NULL);

	*OperationInterface = NULL;

	Result = KxComPinModule();
	if (FAILED(Result)) {
		Description->Cleanup(Context);
		return Result;
	}

	Operation = SafeAlloc(KXCOM_ASYNC_OPERATION, 1);
	if (!Operation) {
		Description->Cleanup(Context);
		return E_OUTOFMEMORY;
	}

	RtlZeroMemory(Operation, sizeof(*Operation));

	if (Description->ResultType == KxComAsyncResultNone) {
		ASSERT (!Description->HasProgress);
		Operation->Action.lpVtbl = &AsyncActionVtbl;
	} else if (Description->HasProgress) {
		Operation->WithProgress.lpVtbl = &AsyncOperationWithProgressVtbl;
	} else {
		Operation->Plain.lpVtbl = &AsyncOperationVtbl;
	}

	Operation->Info.lpVtbl = &AsyncInfoVtbl;
	Operation->RefCount = 2;	// one for the caller and one for the worker
	Operation->Description = Description;
	Operation->Context = Context;
	Operation->Id = (ULONG) InterlockedIncrement(&NextAsyncId);
	InitializeSRWLock(&Operation->Lock);

	// Must be written before the worker can call a delegate of the caller.
	*OperationInterface = &Operation->Plain;

	if (!QueueUserWorkItem(AsyncWorkerThread, Operation, WT_EXECUTELONGFUNCTION)) {
		Result = HRESULT_FROM_WIN32(GetLastError());
		*OperationInterface = NULL;
		Description->Cleanup(Context);
		Operation->RefCount = 1;
		AsyncRelease(Operation);
		return Result;
	}

	return S_OK;
}
