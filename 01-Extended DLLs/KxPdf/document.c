///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     document.c
//
// Abstract:
//
//     Implements the Windows.Data.Pdf.PdfDocument class.
//
//     Not compared against Windows 10: IsPasswordProtected is only TRUE if the
//     document can't be opened without a password. Documents which merely have
//     an owner password (they restrict printing, for example) count as
//     unprotected.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxpdfp.h"

typedef struct _PDF_DOCUMENT {
	PDF_OBJECT	Object;
	PPDF_CORE	Core;		// NULL if the document was closed
} TYPEDEF_TYPE_NAME(PDF_DOCUMENT);

typedef struct _LOAD_CONTEXT {
	IRandomAccessStream	*Stream;
	PSTR				Password;	// UTF-8, may be NULL
} TYPEDEF_TYPE_NAME(LOAD_CONTEXT);

VOID PdfReleaseCore(
	IN	PPDF_CORE	Core)
{
	if (InterlockedDecrement(&Core->RefCount) != 0) {
		return;
	}

	PdfLock();

	if (Core->Form) {
		Pdfium.FPDFDOC_ExitFormFillEnvironment(Core->Form);
	}

	if (Core->Document) {
		Pdfium.FPDF_CloseDocument(Core->Document);
	}

	PdfUnlock();
	PdfReaderCleanup(&Core->Reader);
	SafeFree(Core);
}

STATIC HRESULT OpenCore(
	IN	IRandomAccessStream	*Stream,
	IN	PCSTR				Password OPTIONAL,
	OUT	PPDF_CORE			*CoreOut)
{
	PPDF_CORE Core;
	HRESULT Result;
	ULONG EngineError;

	*CoreOut = NULL;

	Result = PdfInitializeEngine();
	if (FAILED(Result)) {
		return Result;
	}

	Core = SafeAlloc(PDF_CORE, 1);
	if (!Core) {
		return E_OUTOFMEMORY;
	}

	RtlZeroMemory(Core, sizeof(*Core));
	Core->RefCount = 1;

	Result = PdfReaderInitialize(&Core->Reader, Stream);
	if (FAILED(Result)) {
		PdfReleaseCore(Core);
		return Result;
	}

	Core->FileAccess.FileLength = Core->Reader.FileSize;
	Core->FileAccess.GetBlock = PdfReaderGetBlock;
	Core->FileAccess.Parameter = &Core->Reader;

	PdfLock();

	EngineError = 0;
	Core->Document = Pdfium.FPDF_LoadCustomDocument(&Core->FileAccess, NULL);

	if (!Core->Document) {
		EngineError = Pdfium.FPDF_GetLastError();

		if (EngineError == FPDF_ERR_PASSWORD) {
			Core->PasswordProtected = TRUE;

			if (Password) {
				Core->Document = Pdfium.FPDF_LoadCustomDocument(&Core->FileAccess, Password);

				if (!Core->Document) {
					EngineError = Pdfium.FPDF_GetLastError();
				}
			}
		}
	}

	if (Core->Document) {
		Core->PageCount = (ULONG) max(0, Pdfium.FPDF_GetPageCount(Core->Document));

		if (Pdfium.FPDF_GetFormType(Core->Document) != 0) {
			// Form fields are not drawn without this.
			Core->FormInfo.Version = 1;
			Core->Form = Pdfium.FPDFDOC_InitFormFillEnvironment(Core->Document, &Core->FormInfo);

			if (Core->Form) {
				Pdfium.FPDF_SetFormFieldHighlightAlpha(Core->Form, 0);
			}
		}
	}

	PdfUnlock();

	if (!Core->Document) {
		if (FAILED(Core->Reader.LastError)) {
			Result = Core->Reader.LastError;
		} else if (EngineError == FPDF_ERR_PASSWORD) {
			Result = HRESULT_FROM_WIN32(ERROR_WRONG_PASSWORD);
		} else {
			Result = E_FAIL;
		}

		KexLogWarningEvent(
			L"Failed to open a PDF document (engine error %lu, 0x%08lx)",
			EngineError,
			Result);

		PdfReleaseCore(Core);
		return Result;
	}

	*CoreOut = Core;
	return S_OK;
}

///////////////////////////////////////////////////////////////////////////////
//
// IPdfDocument and IClosable
//

//
// Returns a reference to the open file, or NULL if the document was closed.
//
STATIC PPDF_CORE AcquireDocumentCore(
	IN	PPDF_DOCUMENT	Document)
{
	PPDF_CORE Core;

	PdfLock();
	Core = Document->Core;

	if (Core) {
		InterlockedIncrement(&Core->RefCount);
	}

	PdfUnlock();
	return Core;
}

STATIC VOID CloseDocument(
	IN	PVOID	Object)
{
	PPDF_DOCUMENT Document;
	PPDF_CORE Core;

	Document = (PPDF_DOCUMENT) Object;

	PdfLock();
	Core = Document->Core;
	Document->Core = NULL;
	PdfUnlock();

	if (Core) {
		PdfReleaseCore(Core);
	}
}

STATIC HRESULT STDMETHODCALLTYPE PdfDocument_GetPage(
	IN	PPDF_DOCUMENT	This,
	IN	ULONG			Index,
	OUT	IPdfPage		**Page)
{
	PPDF_CORE Core;
	HRESULT Result;

	if (!Page) {
		return E_POINTER;
	}

	*Page = NULL;
	Core = AcquireDocumentCore(This);

	if (!Core) {
		return RO_E_CLOSED;
	}

	if (Index < Core->PageCount) {
		Result = PdfCreatePage(Core, Index, Page);
	} else {
		Result = E_BOUNDS;
	}

	PdfReleaseCore(Core);
	return Result;
}

STATIC HRESULT STDMETHODCALLTYPE PdfDocument_get_PageCount(
	IN	PPDF_DOCUMENT	This,
	OUT	PULONG			PageCount)
{
	PPDF_CORE Core;

	if (!PageCount) {
		return E_POINTER;
	}

	*PageCount = 0;
	Core = AcquireDocumentCore(This);

	if (!Core) {
		return RO_E_CLOSED;
	}

	*PageCount = Core->PageCount;
	PdfReleaseCore(Core);
	return S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE PdfDocument_get_IsPasswordProtected(
	IN	PPDF_DOCUMENT	This,
	OUT	PBOOLEAN		IsPasswordProtected)
{
	PPDF_CORE Core;

	if (!IsPasswordProtected) {
		return E_POINTER;
	}

	*IsPasswordProtected = FALSE;
	Core = AcquireDocumentCore(This);

	if (!Core) {
		return RO_E_CLOSED;
	}

	*IsPasswordProtected = Core->PasswordProtected;
	PdfReleaseCore(Core);
	return S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE PdfDocument_Close(
	IN	PVOID	This)
{
	CloseDocument(OBJECT_FROM_SECONDARY(This));
	return S_OK;
}

STATIC CONST PDF_OBJECT_CLASS PdfDocumentClass = {
	&IID_IPdfDocument,
	&IID_IClosable,
	NULL,
	L"Windows.Data.Pdf.PdfDocument",
	CloseDocument
};

STATIC CONST PVOID PdfDocumentVtbl[] = {
	PRIMARY_INSPECTABLE,
	(PVOID) PdfDocument_GetPage,
	(PVOID) PdfDocument_get_PageCount,
	(PVOID) PdfDocument_get_IsPasswordProtected
};

STATIC CONST PVOID PdfDocumentClosableVtbl[] = {
	SECONDARY_INSPECTABLE,
	(PVOID) PdfDocument_Close
};

///////////////////////////////////////////////////////////////////////////////
//
// IPdfDocumentStatics
//

STATIC VOID CALLBACK LoadCleanup(
	IN	PVOID	Parameter)
{
	PLOAD_CONTEXT Context;

	Context = (PLOAD_CONTEXT) Parameter;

	if (Context->Stream) {
		Context->Stream->lpVtbl->Release(Context->Stream);
	}

	if (Context->Password) {
		SecureZeroMemory(Context->Password, strlen(Context->Password));
		SafeFree(Context->Password);
	}

	SafeFree(Context);
}

STATIC HRESULT CALLBACK LoadWorker(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	IN	PVOID					Parameter,
	OUT	PKXCOM_ASYNC_RESULT		OperationResult)
{
	PLOAD_CONTEXT Context;
	PPDF_DOCUMENT Document;
	PPDF_CORE Core;
	HRESULT Result;

	Context = (PLOAD_CONTEXT) Parameter;

	Result = OpenCore(Context->Stream, Context->Password, &Core);
	if (FAILED(Result)) {
		return Result;
	}

	Result = PdfCreateObject(
		sizeof(PDF_DOCUMENT),
		&PdfDocumentClass,
		PdfDocumentVtbl,
		PdfDocumentClosableVtbl,
		(PPVOID) &Document);

	if (FAILED(Result)) {
		PdfReleaseCore(Core);
		return Result;
	}

	Document->Core = Core;
	OperationResult->Interface = (IUnknown *) Document;
	return S_OK;
}

STATIC CONST KXCOM_ASYNC_DESCRIPTION LoadDescription = {
	&IID_IAsyncOperation_PdfDocument,
	L"Windows.Foundation.IAsyncOperation`1<Windows.Data.Pdf.PdfDocument>",
	KxComAsyncResultInterface,
	FALSE,
	LoadWorker,
	LoadCleanup
};

STATIC HRESULT StartLoading(
	IN	IRandomAccessStream	*Stream,
	IN	HSTRING				Password OPTIONAL,
	OUT	IRtAsyncOperation	**Operation)
{
	PLOAD_CONTEXT Context;
	PCWSTR PasswordBuffer;
	ULONG PasswordLength;
	INT Size;

	Context = SafeAlloc(LOAD_CONTEXT, 1);
	if (!Context) {
		return E_OUTOFMEMORY;
	}

	RtlZeroMemory(Context, sizeof(*Context));
	Stream->lpVtbl->AddRef(Stream);
	Context->Stream = Stream;

	PasswordBuffer = WindowsGetStringRawBuffer(Password, &PasswordLength);

	if (PasswordLength != 0) {
		Size = WideCharToMultiByte(CP_UTF8, 0, PasswordBuffer, -1, NULL, 0, NULL, NULL);

		if (Size <= 0) {
			LoadCleanup(Context);
			return E_INVALIDARG;
		}

		Context->Password = SafeAlloc(CHAR, Size);

		if (!Context->Password) {
			LoadCleanup(Context);
			return E_OUTOFMEMORY;
		}

		Context->Password[0] = '\0';
		WideCharToMultiByte(CP_UTF8, 0, PasswordBuffer, -1, Context->Password, Size, NULL, NULL);
	}

	return KxComStartAsyncOperation(&LoadDescription, Context, (PPVOID) Operation);
}

STATIC HRESULT STDMETHODCALLTYPE PdfDocumentStatics_LoadFromStreamWithPasswordAsync(
	IN	PVOID				This,
	IN	IUnknown			*InputStream,
	IN	HSTRING				Password,
	OUT	IRtAsyncOperation	**Operation)
{
	IRandomAccessStream *Stream;
	HRESULT Result;

	if (!Operation) {
		return E_POINTER;
	}

	*Operation = NULL;

	if (!InputStream) {
		return E_INVALIDARG;
	}

	Result = InputStream->lpVtbl->QueryInterface(
		InputStream,
		&IID_IRandomAccessStream,
		(PPVOID) &Stream);

	if (FAILED(Result)) {
		return Result;
	}

	Result = StartLoading(Stream, Password, Operation);
	Stream->lpVtbl->Release(Stream);
	return Result;
}

STATIC HRESULT STDMETHODCALLTYPE PdfDocumentStatics_LoadFromStreamAsync(
	IN	PVOID				This,
	IN	IUnknown			*InputStream,
	OUT	IRtAsyncOperation	**Operation)
{
	return PdfDocumentStatics_LoadFromStreamWithPasswordAsync(This, InputStream, NULL, Operation);
}

//
// VxKex has no StorageFile class, but a program may supply its own object. All
// we need to know is where the file is.
//
STATIC HRESULT STDMETHODCALLTYPE PdfDocumentStatics_LoadFromFileWithPasswordAsync(
	IN	PVOID				This,
	IN	IUnknown			*File,
	IN	HSTRING				Password,
	OUT	IRtAsyncOperation	**Operation)
{
	IStorageItem *StorageItem;
	IRandomAccessStream *Stream;
	HSTRING Path;
	HRESULT Result;

	if (!Operation) {
		return E_POINTER;
	}

	*Operation = NULL;

	if (!File) {
		return E_INVALIDARG;
	}

	Result = File->lpVtbl->QueryInterface(File, &IID_IStorageItem, (PPVOID) &StorageItem);
	if (FAILED(Result)) {
		return Result;
	}

	Path = NULL;
	Result = StorageItem->lpVtbl->get_Path(StorageItem, &Path);
	StorageItem->lpVtbl->Release(StorageItem);

	if (FAILED(Result)) {
		return Result;
	}

	if (WindowsGetStringLen(Path) == 0) {
		// The file isn't part of the file system.
		return E_NOTIMPL;
	}

	Result = CreateRandomAccessStreamOnFile(
		WindowsGetStringRawBuffer(Path, NULL),
		0,
		&IID_IRandomAccessStream,
		(PPVOID) &Stream);

	WindowsDeleteString(Path);

	if (FAILED(Result)) {
		return Result;
	}

	Result = StartLoading(Stream, Password, Operation);
	Stream->lpVtbl->Release(Stream);
	return Result;
}

STATIC HRESULT STDMETHODCALLTYPE PdfDocumentStatics_LoadFromFileAsync(
	IN	PVOID				This,
	IN	IUnknown			*File,
	OUT	IRtAsyncOperation	**Operation)
{
	return PdfDocumentStatics_LoadFromFileWithPasswordAsync(This, File, NULL, Operation);
}

// PdfDocument objects can only be created by the static methods.
STATIC HRESULT STDMETHODCALLTYPE PdfDocumentFactory_ActivateInstance(
	IN	PVOID			This,
	OUT	IInspectable	**Instance)
{
	if (!Instance) {
		return E_POINTER;
	}

	*Instance = NULL;
	return E_NOTIMPL;
}

STATIC CONST PDF_OBJECT_CLASS PdfDocumentFactoryClass = {
	&IID_IActivationFactory,
	&IID_IPdfDocumentStatics,
	NULL,
	L"Windows.Data.Pdf.PdfDocument",
	NULL
};

STATIC CONST PVOID PdfDocumentFactoryVtbl[] = {
	PRIMARY_INSPECTABLE,
	(PVOID) PdfDocumentFactory_ActivateInstance
};

STATIC CONST PVOID PdfDocumentStaticsVtbl[] = {
	SECONDARY_INSPECTABLE,
	(PVOID) PdfDocumentStatics_LoadFromFileAsync,
	(PVOID) PdfDocumentStatics_LoadFromFileWithPasswordAsync,
	(PVOID) PdfDocumentStatics_LoadFromStreamAsync,
	(PVOID) PdfDocumentStatics_LoadFromStreamWithPasswordAsync
};

// The initial reference is never released.
PDF_OBJECT PdfDocumentFactory = {
	PdfDocumentFactoryVtbl,
	PdfDocumentStaticsVtbl,
	&PdfDocumentFactoryClass,
	1,
	NULL
};
