///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     rastream.c
//
// Abstract:
//
//     Implements CreateRandomAccessStreamOnFile, which is exported by
//     SHCORE.DLL in Windows 8 and above, and the stream objects it returns.
//
//     A file is opened once and shared by a stream, its clones, the streams
//     returned by GetInputStreamAt and GetOutputStreamAt, and all operations
//     in progress. Each stream has its own position. The file is closed when
//     the last of them goes away.
//
//     Not compared against Windows 10: sharing modes, whether relative paths
//     are accepted, and the initial position of clones.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxcomp.h"

// Reads and writes are split up to report progress and to check for
// cancellation.
#define STREAM_IO_CHUNK_SIZE	(1024 * 1024)

#define STREAM_INPUT			1
#define STREAM_OUTPUT			2
#define STREAM_RANDOM_ACCESS	4

typedef struct _STREAM_FILE {
	VOLATILE LONG	RefCount;
	HANDLE			Handle;
	BOOLEAN			Writable;
	SRWLOCK			SizeLock;		// held exclusively to change the file size
} TYPEDEF_TYPE_NAME(STREAM_FILE);

typedef struct _FILE_STREAM {
	IRandomAccessStream	RandomAccess;	// also used as IUnknown and IInspectable
	IInputStream		Input;
	IOutputStream		Output;
	IClosable			Closable;
	VOLATILE LONG		RefCount;
	ULONG				Capabilities;	// STREAM_*
	IUnknown * VOLATILE	Marshaler;

	SRWLOCK				Lock;			// protects the fields below
	PSTREAM_FILE		File;			// NULL if the stream was closed
	ULONGLONG			Position;
} TYPEDEF_TYPE_NAME(FILE_STREAM);

typedef struct _STREAM_IO_CONTEXT {
	PSTREAM_FILE		File;
	IBuffer				*Buffer;
	PBYTE				Data;
	ULONGLONG			Offset;
	ULONG				Count;
} TYPEDEF_TYPE_NAME(STREAM_IO_CONTEXT);

STATIC HRESULT CreateFileStream(
	IN	PSTREAM_FILE	File,
	IN	ULONG			Capabilities,
	IN	ULONGLONG		Position,
	OUT	PFILE_STREAM	*Stream);

STATIC HRESULT LastErrorAsResult(
	VOID)
{
	ULONG LastError;

	LastError = GetLastError();
	return LastError ? HRESULT_FROM_WIN32(LastError) : E_FAIL;
}

STATIC VOID ReferenceStreamFile(
	IN	PSTREAM_FILE	File)
{
	InterlockedIncrement(&File->RefCount);
}

STATIC VOID ReleaseStreamFile(
	IN	PSTREAM_FILE	File)
{
	if (InterlockedDecrement(&File->RefCount) == 0) {
		CloseHandle(File->Handle);
		SafeFree(File);
	}
}

//
// Get a reference to the file of a stream, or NULL if the stream is closed.
//
STATIC PSTREAM_FILE AcquireStreamFile(
	IN	PFILE_STREAM	Stream)
{
	PSTREAM_FILE File;

	AcquireSRWLockShared(&Stream->Lock);
	File = Stream->File;

	if (File) {
		ReferenceStreamFile(File);
	}

	ReleaseSRWLockShared(&Stream->Lock);
	return File;
}

///////////////////////////////////////////////////////////////////////////////
//
// Workers
//

STATIC VOID CALLBACK StreamIoCleanup(
	IN	PVOID	Parameter)
{
	PSTREAM_IO_CONTEXT Context;

	Context = (PSTREAM_IO_CONTEXT) Parameter;

	if (Context->Buffer) {
		Context->Buffer->lpVtbl->Release(Context->Buffer);
	}

	ReleaseStreamFile(Context->File);
	SafeFree(Context);
}

//
// Transfer data between the buffer and the file. The position is passed to
// each request, so the file pointer of the shared handle doesn't matter.
//
STATIC HRESULT StreamTransfer(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	IN	PSTREAM_IO_CONTEXT		Context,
	IN	BOOLEAN					Write,
	OUT	PULONG					Transferred)
{
	ULONG Done;

	Done = 0;
	*Transferred = 0;

	while (Done < Context->Count) {
		OVERLAPPED Overlapped;
		ULARGE_INTEGER Offset;
		ULONG ChunkSize;
		ULONG ChunkDone;
		ULONG LastError;
		BOOL Success;

		Offset.QuadPart = Context->Offset + Done;
		RtlZeroMemory(&Overlapped, sizeof(Overlapped));
		Overlapped.Offset = Offset.LowPart;
		Overlapped.OffsetHigh = Offset.HighPart;

		ChunkSize = min(Context->Count - Done, STREAM_IO_CHUNK_SIZE);
		ChunkDone = 0;

		AcquireSRWLockShared(&Context->File->SizeLock);

		if (Write) {
			Success = WriteFile(Context->File->Handle, Context->Data + Done, ChunkSize, &ChunkDone, &Overlapped);
		} else {
			Success = ReadFile(Context->File->Handle, Context->Data + Done, ChunkSize, &ChunkDone, &Overlapped);
		}

		LastError = GetLastError();
		ReleaseSRWLockShared(&Context->File->SizeLock);

		if (!Success) {
			if (!Write && LastError == ERROR_HANDLE_EOF) {
				break;
			}

			return LastError ? HRESULT_FROM_WIN32(LastError) : E_FAIL;
		}

		if (ChunkDone == 0) {
			if (Write) {
				return HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
			}

			// end of file
			break;
		}

		Done += ChunkDone;

		if (!KxComReportAsyncProgress(Operation, Done)) {
			return HRESULT_FROM_WIN32(ERROR_CANCELLED);
		}
	}

	*Transferred = Done;
	return S_OK;
}

STATIC HRESULT CALLBACK StreamReadWorker(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	IN	PVOID					Parameter,
	OUT	PKXCOM_ASYNC_RESULT		OperationResult)
{
	PSTREAM_IO_CONTEXT Context;
	HRESULT Result;
	ULONG Transferred;

	Context = (PSTREAM_IO_CONTEXT) Parameter;

	Result = StreamTransfer(Operation, Context, FALSE, &Transferred);
	if (FAILED(Result)) {
		return Result;
	}

	Result = Context->Buffer->lpVtbl->put_Length(Context->Buffer, Transferred);
	if (FAILED(Result)) {
		return Result;
	}

	// The result is the buffer which was supplied by the caller.
	Context->Buffer->lpVtbl->AddRef(Context->Buffer);
	OperationResult->Interface = (IUnknown *) Context->Buffer;
	return S_OK;
}

STATIC HRESULT CALLBACK StreamWriteWorker(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	IN	PVOID					Parameter,
	OUT	PKXCOM_ASYNC_RESULT		OperationResult)
{
	return StreamTransfer(
		Operation,
		(PSTREAM_IO_CONTEXT) Parameter,
		TRUE,
		&OperationResult->UInt32);
}

STATIC HRESULT CALLBACK StreamFlushWorker(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	IN	PVOID					Parameter,
	OUT	PKXCOM_ASYNC_RESULT		OperationResult)
{
	PSTREAM_IO_CONTEXT Context;

	Context = (PSTREAM_IO_CONTEXT) Parameter;

	if (!FlushFileBuffers(Context->File->Handle)) {
		return LastErrorAsResult();
	}

	OperationResult->Boolean = TRUE;
	return S_OK;
}

STATIC CONST KXCOM_ASYNC_DESCRIPTION StreamReadDescription = {
	&IID_IAsyncOperationWithProgress_IBuffer_UINT32,
	L"Windows.Foundation.IAsyncOperationWithProgress`2<Windows.Storage.Streams.IBuffer, UInt32>",
	KxComAsyncResultInterface,
	TRUE,
	StreamReadWorker,
	StreamIoCleanup
};

STATIC CONST KXCOM_ASYNC_DESCRIPTION StreamWriteDescription = {
	&IID_IAsyncOperationWithProgress_UINT32_UINT32,
	L"Windows.Foundation.IAsyncOperationWithProgress`2<UInt32, UInt32>",
	KxComAsyncResultUInt32,
	TRUE,
	StreamWriteWorker,
	StreamIoCleanup
};

STATIC CONST KXCOM_ASYNC_DESCRIPTION StreamFlushDescription = {
	&IID_IAsyncOperation_boolean,
	L"Windows.Foundation.IAsyncOperation`1<Boolean>",
	KxComAsyncResultBoolean,
	FALSE,
	StreamFlushWorker,
	StreamIoCleanup
};

///////////////////////////////////////////////////////////////////////////////
//
// IUnknown and IInspectable
//

STATIC ULONG StreamAddRef(
	IN	PFILE_STREAM	Stream)
{
	return (ULONG) InterlockedIncrement(&Stream->RefCount);
}

STATIC ULONG StreamRelease(
	IN	PFILE_STREAM	Stream)
{
	LONG RefCount;

	RefCount = InterlockedDecrement(&Stream->RefCount);

	if (RefCount == 0) {
		if (Stream->File) {
			ReleaseStreamFile(Stream->File);
		}

		if (Stream->Marshaler) {
			Stream->Marshaler->lpVtbl->Release(Stream->Marshaler);
		}

		SafeFree(Stream);
	}

	return (ULONG) RefCount;
}

STATIC HRESULT StreamQueryInterface(
	IN	PFILE_STREAM	Stream,
	IN	REFIID			RefIID,
	OUT	PPVOID			Object)
{
	if (!Object) {
		return E_POINTER;
	}

	*Object = NULL;

	if (IsEqualIID(RefIID, &IID_IUnknown) ||
		IsEqualIID(RefIID, &IID_IInspectable) ||
		IsEqualIID(RefIID, &IID_IAgileObject)) {

		*Object = &Stream->RandomAccess;
	} else if ((Stream->Capabilities & STREAM_RANDOM_ACCESS) &&
		IsEqualIID(RefIID, &IID_IRandomAccessStream)) {

		*Object = &Stream->RandomAccess;
	} else if ((Stream->Capabilities & STREAM_INPUT) &&
		IsEqualIID(RefIID, &IID_IInputStream)) {

		*Object = &Stream->Input;
	} else if ((Stream->Capabilities & STREAM_OUTPUT) &&
		IsEqualIID(RefIID, &IID_IOutputStream)) {

		*Object = &Stream->Output;
	} else if (IsEqualIID(RefIID, &IID_IClosable)) {
		*Object = &Stream->Closable;
	} else if (IsEqualIID(RefIID, &IID_IMarshal)) {
		return KxComQueryMarshaler(
			(IUnknown *) &Stream->RandomAccess,
			&Stream->Marshaler,
			Object);
	} else {
		return E_NOINTERFACE;
	}

	StreamAddRef(Stream);
	return S_OK;
}

STATIC HRESULT StreamGetIids(
	IN	PFILE_STREAM	Stream,
	OUT	PULONG			NumberOfIids,
	OUT	IID				**IidArray)
{
	IID *Array;
	ULONG Count;

	if (!NumberOfIids || !IidArray) {
		return E_POINTER;
	}

	*NumberOfIids = 0;
	*IidArray = NULL;

	Array = (IID *) CoTaskMemAlloc(4 * sizeof(IID));
	if (!Array) {
		return E_OUTOFMEMORY;
	}

	Count = 0;

	if (Stream->Capabilities & STREAM_RANDOM_ACCESS) {
		Array[Count++] = IID_IRandomAccessStream;
	}

	if (Stream->Capabilities & STREAM_INPUT) {
		Array[Count++] = IID_IInputStream;
	}

	if (Stream->Capabilities & STREAM_OUTPUT) {
		Array[Count++] = IID_IOutputStream;
	}

	Array[Count++] = IID_IClosable;

	*NumberOfIids = Count;
	*IidArray = Array;
	return S_OK;
}

STATIC HRESULT StreamGetRuntimeClassName(
	IN	PFILE_STREAM	Stream,
	OUT	HSTRING			*ClassName)
{
	PCWSTR Name;

	if (!ClassName) {
		return E_POINTER;
	}

	if (Stream->Capabilities & STREAM_RANDOM_ACCESS) {
		Name = L"Windows.Storage.Streams.FileRandomAccessStream";
	} else if (Stream->Capabilities & STREAM_INPUT) {
		Name = L"Windows.Storage.Streams.FileInputStream";
	} else {
		Name = L"Windows.Storage.Streams.FileOutputStream";
	}

	return WindowsCreateString(Name, (ULONG) wcslen(Name), ClassName);
}

STATIC HRESULT StreamGetTrustLevel(
	OUT	TrustLevel		*Level)
{
	if (!Level) {
		return E_POINTER;
	}

	*Level = BaseTrust;
	return S_OK;
}

#define DEFINE_STREAM_INSPECTABLE(Interface, Field) \
STATIC HRESULT STDMETHODCALLTYPE Interface##_QueryInterface(Interface *This, REFIID RefIID, PPVOID Object) \
{ return StreamQueryInterface(CONTAINING_RECORD(This, FILE_STREAM, Field), RefIID, Object); } \
STATIC ULONG STDMETHODCALLTYPE Interface##_AddRef(Interface *This) \
{ return StreamAddRef(CONTAINING_RECORD(This, FILE_STREAM, Field)); } \
STATIC ULONG STDMETHODCALLTYPE Interface##_Release(Interface *This) \
{ return StreamRelease(CONTAINING_RECORD(This, FILE_STREAM, Field)); } \
STATIC HRESULT STDMETHODCALLTYPE Interface##_GetIids(Interface *This, PULONG Count, IID **Iids) \
{ return StreamGetIids(CONTAINING_RECORD(This, FILE_STREAM, Field), Count, Iids); } \
STATIC HRESULT STDMETHODCALLTYPE Interface##_GetRuntimeClassName(Interface *This, HSTRING *Name) \
{ return StreamGetRuntimeClassName(CONTAINING_RECORD(This, FILE_STREAM, Field), Name); } \
STATIC HRESULT STDMETHODCALLTYPE Interface##_GetTrustLevel(Interface *This, TrustLevel *Level) \
{ return StreamGetTrustLevel(Level); }

#define STREAM_INSPECTABLE_ENTRIES(Interface) \
	Interface##_QueryInterface, \
	Interface##_AddRef, \
	Interface##_Release, \
	Interface##_GetIids, \
	Interface##_GetRuntimeClassName, \
	Interface##_GetTrustLevel

DEFINE_STREAM_INSPECTABLE(IRandomAccessStream, RandomAccess)
DEFINE_STREAM_INSPECTABLE(IInputStream, Input)
DEFINE_STREAM_INSPECTABLE(IOutputStream, Output)
DEFINE_STREAM_INSPECTABLE(IClosable, Closable)

///////////////////////////////////////////////////////////////////////////////
//
// IInputStream and IOutputStream
//

STATIC HRESULT CreateStreamIoContext(
	IN	PSTREAM_FILE		File,
	IN	IBuffer				*Buffer OPTIONAL,
	OUT	PSTREAM_IO_CONTEXT	*ContextOut)
{
	PSTREAM_IO_CONTEXT Context;
	IBufferByteAccess *ByteAccess;
	HRESULT Result;
	PBYTE Data;

	*ContextOut = NULL;
	Data = NULL;

	if (Buffer) {
		Result = Buffer->lpVtbl->QueryInterface(
			Buffer,
			&IID_IBufferByteAccess,
			(PPVOID) &ByteAccess);

		if (FAILED(Result)) {
			return Result;
		}

		// The memory belongs to the buffer and stays valid while we hold a
		// reference to it.
		Result = ByteAccess->lpVtbl->Buffer(ByteAccess, &Data);
		ByteAccess->lpVtbl->Release(ByteAccess);

		if (FAILED(Result)) {
			return Result;
		}
	}

	Context = SafeAlloc(STREAM_IO_CONTEXT, 1);
	if (!Context) {
		return E_OUTOFMEMORY;
	}

	RtlZeroMemory(Context, sizeof(*Context));
	ReferenceStreamFile(File);
	Context->File = File;
	Context->Data = Data;

	if (Buffer) {
		Buffer->lpVtbl->AddRef(Buffer);
		Context->Buffer = Buffer;
	}

	*ContextOut = Context;
	return S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE IInputStream_ReadAsync(
	IN	IInputStream					*This,
	IN	IBuffer							*Buffer,
	IN	ULONG							Count,
	IN	ULONG							Options,
	OUT	IRtAsyncOperationWithProgress	**Operation)
{
	PFILE_STREAM Stream;
	PSTREAM_FILE File;
	PSTREAM_IO_CONTEXT Context;
	LARGE_INTEGER FileSize;
	HRESULT Result;
	ULONG Capacity;

	if (!Operation) {
		return E_POINTER;
	}

	*Operation = NULL;

	if (!Buffer) {
		return E_POINTER;
	}

	Stream = CONTAINING_RECORD(This, FILE_STREAM, Input);
	File = AcquireStreamFile(Stream);

	if (!File) {
		return RO_E_CLOSED;
	}

	Result = Buffer->lpVtbl->get_Capacity(Buffer, &Capacity);

	if (SUCCEEDED(Result) && Count > Capacity) {
		Result = E_INVALIDARG;
	}

	if (SUCCEEDED(Result)) {
		Result = CreateStreamIoContext(File, Buffer, &Context);
	}

	if (FAILED(Result)) {
		ReleaseStreamFile(File);
		return Result;
	}

	//
	// Decide now what is going to be read, and advance the position, so that
	// the caller can start several reads without waiting for each of them.
	//

	AcquireSRWLockExclusive(&Stream->Lock);

	if (GetFileSizeEx(File->Handle, &FileSize)) {
		Context->Offset = Stream->Position;

		if ((ULONGLONG) FileSize.QuadPart > Stream->Position) {
			Context->Count = (ULONG) min(
				(ULONGLONG) Count,
				(ULONGLONG) FileSize.QuadPart - Stream->Position);

			Stream->Position += Context->Count;
		}
	} else {
		Result = LastErrorAsResult();
	}

	ReleaseSRWLockExclusive(&Stream->Lock);
	ReleaseStreamFile(File);

	if (FAILED(Result)) {
		StreamIoCleanup(Context);
		return Result;
	}

	return KxComStartAsyncOperation(&StreamReadDescription, Context, (PPVOID) Operation);
}

STATIC HRESULT STDMETHODCALLTYPE IOutputStream_WriteAsync(
	IN	IOutputStream					*This,
	IN	IBuffer							*Buffer,
	OUT	IRtAsyncOperationWithProgress	**Operation)
{
	PFILE_STREAM Stream;
	PSTREAM_FILE File;
	PSTREAM_IO_CONTEXT Context;
	HRESULT Result;
	ULONG Length;

	if (!Operation) {
		return E_POINTER;
	}

	*Operation = NULL;

	if (!Buffer) {
		return E_POINTER;
	}

	Stream = CONTAINING_RECORD(This, FILE_STREAM, Output);
	File = AcquireStreamFile(Stream);

	if (!File) {
		return RO_E_CLOSED;
	}

	if (File->Writable) {
		Result = Buffer->lpVtbl->get_Length(Buffer, &Length);
	} else {
		Result = E_ACCESSDENIED;
	}

	if (SUCCEEDED(Result)) {
		Result = CreateStreamIoContext(File, Buffer, &Context);
	}

	ReleaseStreamFile(File);

	if (FAILED(Result)) {
		return Result;
	}

	AcquireSRWLockExclusive(&Stream->Lock);

	if (Stream->Position + Length <= MAXLONGLONG) {
		Context->Offset = Stream->Position;
		Context->Count = Length;
		Stream->Position += Length;
	} else {
		Result = HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE);
	}

	ReleaseSRWLockExclusive(&Stream->Lock);

	if (FAILED(Result)) {
		StreamIoCleanup(Context);
		return Result;
	}

	return KxComStartAsyncOperation(&StreamWriteDescription, Context, (PPVOID) Operation);
}

STATIC HRESULT STDMETHODCALLTYPE IOutputStream_FlushAsync(
	IN	IOutputStream		*This,
	OUT	IRtAsyncOperation	**Operation)
{
	PFILE_STREAM Stream;
	PSTREAM_FILE File;
	PSTREAM_IO_CONTEXT Context;
	HRESULT Result;

	if (!Operation) {
		return E_POINTER;
	}

	*Operation = NULL;
	Stream = CONTAINING_RECORD(This, FILE_STREAM, Output);
	File = AcquireStreamFile(Stream);

	if (!File) {
		return RO_E_CLOSED;
	}

	if (File->Writable) {
		Result = CreateStreamIoContext(File, NULL, &Context);
	} else {
		Result = E_ACCESSDENIED;
	}

	ReleaseStreamFile(File);

	if (FAILED(Result)) {
		return Result;
	}

	return KxComStartAsyncOperation(&StreamFlushDescription, Context, (PPVOID) Operation);
}

///////////////////////////////////////////////////////////////////////////////
//
// IRandomAccessStream and IClosable
//

STATIC HRESULT STDMETHODCALLTYPE IRandomAccessStream_get_Size(
	IN	IRandomAccessStream	*This,
	OUT	PULONGLONG			Size)
{
	PSTREAM_FILE File;
	LARGE_INTEGER FileSize;
	HRESULT Result;

	if (!Size) {
		return E_POINTER;
	}

	*Size = 0;
	File = AcquireStreamFile(CONTAINING_RECORD(This, FILE_STREAM, RandomAccess));

	if (!File) {
		return RO_E_CLOSED;
	}

	if (GetFileSizeEx(File->Handle, &FileSize)) {
		*Size = FileSize.QuadPart;
		Result = S_OK;
	} else {
		Result = LastErrorAsResult();
	}

	ReleaseStreamFile(File);
	return Result;
}

STATIC HRESULT STDMETHODCALLTYPE IRandomAccessStream_put_Size(
	IN	IRandomAccessStream	*This,
	IN	ULONGLONG			Size)
{
	PSTREAM_FILE File;
	FILE_END_OF_FILE_INFO EndOfFile;
	HRESULT Result;

	File = AcquireStreamFile(CONTAINING_RECORD(This, FILE_STREAM, RandomAccess));

	if (!File) {
		return RO_E_CLOSED;
	}

	if (!File->Writable) {
		Result = E_ACCESSDENIED;
	} else if (Size > MAXLONGLONG) {
		Result = E_INVALIDARG;
	} else {
		EndOfFile.EndOfFile.QuadPart = Size;
		AcquireSRWLockExclusive(&File->SizeLock);

		if (SetFileInformationByHandle(
			File->Handle,
			FileEndOfFileInfo,
			&EndOfFile,
			sizeof(EndOfFile))) {

			Result = S_OK;
		} else {
			Result = LastErrorAsResult();
		}

		ReleaseSRWLockExclusive(&File->SizeLock);
	}

	ReleaseStreamFile(File);
	return Result;
}

//
// Create another stream which uses the same file.
//
STATIC HRESULT DeriveStream(
	IN	PFILE_STREAM	Stream,
	IN	ULONG			Capabilities,
	IN	ULONGLONG		Position,
	OUT	PFILE_STREAM	*NewStream)
{
	PSTREAM_FILE File;
	HRESULT Result;

	*NewStream = NULL;

	if (Position > MAXLONGLONG) {
		return E_INVALIDARG;
	}

	File = AcquireStreamFile(Stream);
	if (!File) {
		return RO_E_CLOSED;
	}

	if (Capabilities == STREAM_OUTPUT && !File->Writable) {
		Result = E_ACCESSDENIED;
	} else {
		Result = CreateFileStream(File, Capabilities, Position, NewStream);
	}

	ReleaseStreamFile(File);
	return Result;
}

STATIC HRESULT STDMETHODCALLTYPE IRandomAccessStream_GetInputStreamAt(
	IN	IRandomAccessStream	*This,
	IN	ULONGLONG			Position,
	OUT	IInputStream		**InputStream)
{
	PFILE_STREAM NewStream;
	HRESULT Result;

	if (!InputStream) {
		return E_POINTER;
	}

	Result = DeriveStream(
		CONTAINING_RECORD(This, FILE_STREAM, RandomAccess),
		STREAM_INPUT,
		Position,
		&NewStream);

	*InputStream = SUCCEEDED(Result) ? &NewStream->Input : NULL;
	return Result;
}

STATIC HRESULT STDMETHODCALLTYPE IRandomAccessStream_GetOutputStreamAt(
	IN	IRandomAccessStream	*This,
	IN	ULONGLONG			Position,
	OUT	IOutputStream		**OutputStream)
{
	PFILE_STREAM NewStream;
	HRESULT Result;

	if (!OutputStream) {
		return E_POINTER;
	}

	Result = DeriveStream(
		CONTAINING_RECORD(This, FILE_STREAM, RandomAccess),
		STREAM_OUTPUT,
		Position,
		&NewStream);

	*OutputStream = SUCCEEDED(Result) ? &NewStream->Output : NULL;
	return Result;
}

STATIC HRESULT STDMETHODCALLTYPE IRandomAccessStream_get_Position(
	IN	IRandomAccessStream	*This,
	OUT	PULONGLONG			Position)
{
	PFILE_STREAM Stream;
	BOOLEAN Closed;

	if (!Position) {
		return E_POINTER;
	}

	Stream = CONTAINING_RECORD(This, FILE_STREAM, RandomAccess);

	AcquireSRWLockShared(&Stream->Lock);
	Closed = (Stream->File == NULL);
	*Position = Closed ? 0 : Stream->Position;
	ReleaseSRWLockShared(&Stream->Lock);

	return Closed ? RO_E_CLOSED : S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE IRandomAccessStream_Seek(
	IN	IRandomAccessStream	*This,
	IN	ULONGLONG			Position)
{
	PFILE_STREAM Stream;
	HRESULT Result;

	Stream = CONTAINING_RECORD(This, FILE_STREAM, RandomAccess);
	Result = S_OK;

	AcquireSRWLockExclusive(&Stream->Lock);

	if (!Stream->File) {
		Result = RO_E_CLOSED;
	} else if (Position > MAXLONGLONG) {
		Result = E_INVALIDARG;
	} else {
		Stream->Position = Position;
	}

	ReleaseSRWLockExclusive(&Stream->Lock);
	return Result;
}

STATIC HRESULT STDMETHODCALLTYPE IRandomAccessStream_CloneStream(
	IN	IRandomAccessStream	*This,
	OUT	IRandomAccessStream	**Clone)
{
	PFILE_STREAM NewStream;
	HRESULT Result;

	if (!Clone) {
		return E_POINTER;
	}

	Result = DeriveStream(
		CONTAINING_RECORD(This, FILE_STREAM, RandomAccess),
		STREAM_RANDOM_ACCESS | STREAM_INPUT | STREAM_OUTPUT,
		0,
		&NewStream);

	*Clone = SUCCEEDED(Result) ? &NewStream->RandomAccess : NULL;
	return Result;
}

STATIC HRESULT STDMETHODCALLTYPE IRandomAccessStream_get_CanRead(
	IN	IRandomAccessStream	*This,
	OUT	PBOOLEAN			CanRead)
{
	PSTREAM_FILE File;

	if (!CanRead) {
		return E_POINTER;
	}

	*CanRead = FALSE;
	File = AcquireStreamFile(CONTAINING_RECORD(This, FILE_STREAM, RandomAccess));

	if (!File) {
		return RO_E_CLOSED;
	}

	*CanRead = TRUE;
	ReleaseStreamFile(File);
	return S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE IRandomAccessStream_get_CanWrite(
	IN	IRandomAccessStream	*This,
	OUT	PBOOLEAN			CanWrite)
{
	PSTREAM_FILE File;

	if (!CanWrite) {
		return E_POINTER;
	}

	*CanWrite = FALSE;
	File = AcquireStreamFile(CONTAINING_RECORD(This, FILE_STREAM, RandomAccess));

	if (!File) {
		return RO_E_CLOSED;
	}

	*CanWrite = File->Writable;
	ReleaseStreamFile(File);
	return S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE IClosable_Close(
	IN	IClosable	*This)
{
	PFILE_STREAM Stream;
	PSTREAM_FILE File;

	Stream = CONTAINING_RECORD(This, FILE_STREAM, Closable);

	AcquireSRWLockExclusive(&Stream->Lock);
	File = Stream->File;
	Stream->File = NULL;
	ReleaseSRWLockExclusive(&Stream->Lock);

	if (File) {
		ReleaseStreamFile(File);
	}

	return S_OK;
}

STATIC CONST IRandomAccessStreamVtbl FileStreamRandomAccessVtbl = {
	STREAM_INSPECTABLE_ENTRIES(IRandomAccessStream),
	IRandomAccessStream_get_Size,
	IRandomAccessStream_put_Size,
	IRandomAccessStream_GetInputStreamAt,
	IRandomAccessStream_GetOutputStreamAt,
	IRandomAccessStream_get_Position,
	IRandomAccessStream_Seek,
	IRandomAccessStream_CloneStream,
	IRandomAccessStream_get_CanRead,
	IRandomAccessStream_get_CanWrite
};

STATIC CONST IInputStreamVtbl FileStreamInputVtbl = {
	STREAM_INSPECTABLE_ENTRIES(IInputStream),
	IInputStream_ReadAsync
};

STATIC CONST IOutputStreamVtbl FileStreamOutputVtbl = {
	STREAM_INSPECTABLE_ENTRIES(IOutputStream),
	IOutputStream_WriteAsync,
	IOutputStream_FlushAsync
};

STATIC CONST IClosableVtbl FileStreamClosableVtbl = {
	STREAM_INSPECTABLE_ENTRIES(IClosable),
	IClosable_Close
};

///////////////////////////////////////////////////////////////////////////////
//
// Creation
//

STATIC HRESULT CreateFileStream(
	IN	PSTREAM_FILE	File,
	IN	ULONG			Capabilities,
	IN	ULONGLONG		Position,
	OUT	PFILE_STREAM	*StreamOut)
{
	PFILE_STREAM Stream;

	*StreamOut = NULL;

	Stream = SafeAlloc(FILE_STREAM, 1);
	if (!Stream) {
		return E_OUTOFMEMORY;
	}

	RtlZeroMemory(Stream, sizeof(*Stream));
	Stream->RandomAccess.lpVtbl	= &FileStreamRandomAccessVtbl;
	Stream->Input.lpVtbl		= &FileStreamInputVtbl;
	Stream->Output.lpVtbl		= &FileStreamOutputVtbl;
	Stream->Closable.lpVtbl		= &FileStreamClosableVtbl;
	Stream->RefCount			= 1;
	Stream->Capabilities		= Capabilities;
	Stream->Position			= Position;
	InitializeSRWLock(&Stream->Lock);

	ReferenceStreamFile(File);
	Stream->File = File;

	*StreamOut = Stream;
	return S_OK;
}

typedef HRESULT (WINAPI *PFN_CREATE_RANDOM_ACCESS_STREAM_ON_FILE)(
	PCWSTR, ULONG, REFIID, PPVOID);

STATIC PFN_CREATE_RANDOM_ACCESS_STREAM_ON_FILE GetSystemImplementation(
	VOID)
{
	WCHAR Path[MAX_PATH];
	HMODULE Shcore;
	PTEB Teb;
	BOOLEAN OldRewriteDll;
	UINT Length;

	if (!KexShouldUseWorkaroundsForNewerWindows()) {
		return NULL;
	}

	Length = GetSystemDirectoryW(Path, ARRAYSIZE(Path));

	if (Length == 0 || Length >= ARRAYSIZE(Path) ||
		FAILED(StringCchCatW(Path, ARRAYSIZE(Path), L"\\shcore.dll"))) {

		return NULL;
	}

	//
	// SHCORE contains the code of the objects it creates, so it is not
	// unloaded.
	//

	Teb = NtCurrentTeb();
	OldRewriteDll = Teb->KexLdrShouldRewriteDll;
	Teb->KexLdrShouldRewriteDll = FALSE;
	Shcore = LoadLibraryW(Path);
	Teb->KexLdrShouldRewriteDll = OldRewriteDll;

	if (!Shcore) {
		return NULL;
	}

	return (PFN_CREATE_RANDOM_ACCESS_STREAM_ON_FILE) GetProcAddress(
		Shcore,
		"CreateRandomAccessStreamOnFile");
}

//
// AccessMode is a Windows.Storage.FileAccessMode: 0 (Read) or 1 (ReadWrite).
//
KXCOMAPI HRESULT WINAPI CreateRandomAccessStreamOnFile(
	IN	PCWSTR	FilePath,
	IN	ULONG	AccessMode,
	IN	REFIID	RefIID,
	OUT	PPVOID	Object)
{
	PFN_CREATE_RANDOM_ACCESS_STREAM_ON_FILE SystemImplementation;
	PSTREAM_FILE File;
	PFILE_STREAM Stream;
	HRESULT Result;

	SystemImplementation = GetSystemImplementation();
	if (SystemImplementation) {
		return SystemImplementation(FilePath, AccessMode, RefIID, Object);
	}

	if (!Object) {
		return E_INVALIDARG;
	}

	*Object = NULL;

	if (!FilePath || !RefIID || AccessMode > 1) {
		return E_INVALIDARG;
	}

	Result = KxComPinModule();
	if (FAILED(Result)) {
		return Result;
	}

	File = SafeAlloc(STREAM_FILE, 1);
	if (!File) {
		return E_OUTOFMEMORY;
	}

	RtlZeroMemory(File, sizeof(*File));
	File->RefCount = 1;
	File->Writable = (AccessMode == 1);
	InitializeSRWLock(&File->SizeLock);

	//
	// Readers share the file with everyone, because the file is often still
	// open in the program that has just written it.
	//

	File->Handle = CreateFileW(
		FilePath,
		File->Writable ? (GENERIC_READ | GENERIC_WRITE) : GENERIC_READ,
		File->Writable ? FILE_SHARE_READ : (FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE),
		NULL,
		OPEN_EXISTING,
		FILE_ATTRIBUTE_NORMAL,
		NULL);

	if (File->Handle == INVALID_HANDLE_VALUE) {
		Result = LastErrorAsResult();
		SafeFree(File);
		return Result;
	}

	if (GetFileType(File->Handle) != FILE_TYPE_DISK) {
		// Pipes and devices don't have a size and a position.
		ReleaseStreamFile(File);
		return E_INVALIDARG;
	}

	Result = CreateFileStream(
		File,
		STREAM_RANDOM_ACCESS | STREAM_INPUT | STREAM_OUTPUT,
		0,
		&Stream);

	ReleaseStreamFile(File);

	if (FAILED(Result)) {
		return Result;
	}

	Result = StreamQueryInterface(Stream, RefIID, Object);
	StreamRelease(Stream);
	return Result;
}
