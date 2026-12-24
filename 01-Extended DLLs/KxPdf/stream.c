///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     stream.c
//
// Abstract:
//
//     Synchronous access to Windows Runtime streams.
//
//     Files are read in blocks, and the most recently used blocks are kept.
//     PDFium makes many small requests, and starting an asynchronous operation
//     for each of them would be slow.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxpdfp.h"

///////////////////////////////////////////////////////////////////////////////
//
// Completion handler which signals an event
//

typedef struct _WAIT_HANDLER {
	PDF_OBJECT	Object;
	HANDLE		Event;
} TYPEDEF_TYPE_NAME(WAIT_HANDLER);

STATIC VOID DestroyWaitHandler(
	IN	PVOID	Object)
{
	PWAIT_HANDLER Handler;

	Handler = (PWAIT_HANDLER) Object;

	if (Handler->Event) {
		CloseHandle(Handler->Event);
	}
}

STATIC HRESULT STDMETHODCALLTYPE WaitHandler_Invoke(
	IN	PWAIT_HANDLER	This,
	IN	PVOID			Operation,
	IN	ULONG			Status)
{
	SetEvent(This->Event);
	return S_OK;
}

STATIC CONST PDF_OBJECT_CLASS WaitHandlerClass = {
	&IID_IUnknown,
	NULL,
	NULL,
	NULL,
	DestroyWaitHandler
};

STATIC CONST PVOID WaitHandlerVtbl[] = {
	PRIMARY_UNKNOWN,
	(PVOID) WaitHandler_Invoke
};

//
// Wait until an operation has completed, failed or was canceled. The outcome is
// returned by the GetResults method of the operation.
//
STATIC HRESULT WaitForOperation(
	IN	IRtAsyncOperationWithProgress	*Operation)
{
	PWAIT_HANDLER Handler;
	HRESULT Result;

	Result = PdfCreateObject(
		sizeof(WAIT_HANDLER),
		&WaitHandlerClass,
		WaitHandlerVtbl,
		NULL,
		(PPVOID) &Handler);

	if (FAILED(Result)) {
		return Result;
	}

	Handler->Event = CreateEventW(NULL, TRUE, FALSE, NULL);

	if (Handler->Event) {
		Result = Operation->lpVtbl->put_Completed(Operation, (IRtAsyncHandler *) Handler);

		if (SUCCEEDED(Result)) {
			WaitForSingleObject(Handler->Event, INFINITE);
		}
	} else {
		Result = HRESULT_FROM_WIN32(GetLastError());
	}

	PdfRelease(Handler);
	return Result;
}

///////////////////////////////////////////////////////////////////////////////
//
// Buffer
//

typedef struct _MEMORY_BUFFER {
	PDF_OBJECT	Object;
	ULONG		Capacity;
	ULONG		Length;
	BYTE		Data[1];
} TYPEDEF_TYPE_NAME(MEMORY_BUFFER);

STATIC HRESULT STDMETHODCALLTYPE MemoryBuffer_get_Capacity(
	IN	PMEMORY_BUFFER	This,
	OUT	PULONG			Capacity)
{
	if (!Capacity) {
		return E_POINTER;
	}

	*Capacity = This->Capacity;
	return S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE MemoryBuffer_get_Length(
	IN	PMEMORY_BUFFER	This,
	OUT	PULONG			Length)
{
	if (!Length) {
		return E_POINTER;
	}

	*Length = This->Length;
	return S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE MemoryBuffer_put_Length(
	IN	PMEMORY_BUFFER	This,
	IN	ULONG			Length)
{
	if (Length > This->Capacity) {
		return E_INVALIDARG;
	}

	This->Length = Length;
	return S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE MemoryBuffer_Buffer(
	IN	PVOID			This,
	OUT	PBYTE			*Data)
{
	if (!Data) {
		return E_POINTER;
	}

	*Data = ((PMEMORY_BUFFER) OBJECT_FROM_SECONDARY(This))->Data;
	return S_OK;
}

STATIC CONST PDF_OBJECT_CLASS MemoryBufferClass = {
	&IID_IBuffer,
	&IID_IBufferByteAccess,
	NULL,
	L"Windows.Storage.Streams.Buffer",
	NULL
};

STATIC CONST PVOID MemoryBufferVtbl[] = {
	PRIMARY_INSPECTABLE,
	(PVOID) MemoryBuffer_get_Capacity,
	(PVOID) MemoryBuffer_get_Length,
	(PVOID) MemoryBuffer_put_Length
};

STATIC CONST PVOID MemoryBufferByteAccessVtbl[] = {
	SECONDARY_UNKNOWN,
	(PVOID) MemoryBuffer_Buffer
};

STATIC HRESULT CreateMemoryBuffer(
	IN	ULONG			Capacity,
	OUT	PMEMORY_BUFFER	*Buffer)
{
	HRESULT Result;

	if (Capacity > MAXLONG) {
		return E_OUTOFMEMORY;
	}

	Result = PdfCreateObject(
		FIELD_OFFSET(MEMORY_BUFFER, Data) + Capacity + 1,
		&MemoryBufferClass,
		MemoryBufferVtbl,
		MemoryBufferByteAccessVtbl,
		(PPVOID) Buffer);

	if (SUCCEEDED(Result)) {
		(*Buffer)->Capacity = Capacity;
	}

	return Result;
}

///////////////////////////////////////////////////////////////////////////////
//
// Reading
//

//
// Copy the contents of the buffer which was returned by a stream. It isn't
// necessarily the buffer that was passed to ReadAsync.
//
STATIC HRESULT CopyFromBuffer(
	IN	IBuffer	*Buffer,
	OUT	PBYTE	Destination,
	IN	ULONG	MaximumLength,
	OUT	PULONG	LengthOut)
{
	IBufferByteAccess *ByteAccess;
	HRESULT Result;
	PBYTE Data;
	ULONG Length;

	*LengthOut = 0;

	Result = Buffer->lpVtbl->get_Length(Buffer, &Length);
	if (FAILED(Result)) {
		return Result;
	}

	if (Length > MaximumLength) {
		return E_BOUNDS;
	}

	Result = Buffer->lpVtbl->QueryInterface(Buffer, &IID_IBufferByteAccess, (PPVOID) &ByteAccess);
	if (FAILED(Result)) {
		return Result;
	}

	Result = ByteAccess->lpVtbl->Buffer(ByteAccess, &Data);

	if (SUCCEEDED(Result)) {
		RtlCopyMemory(Destination, Data, Length);
		*LengthOut = Length;
	}

	ByteAccess->lpVtbl->Release(ByteAccess);
	return Result;
}

STATIC HRESULT ReadFromStream(
	IN	IRandomAccessStream	*Stream,
	IN	ULONG				Offset,
	OUT	PBYTE				Destination,
	IN	ULONG				Size)
{
	IInputStream *InputStream;
	PMEMORY_BUFFER Buffer;
	HRESULT Result;
	ULONG Done;

	Result = CreateMemoryBuffer(Size, &Buffer);
	if (FAILED(Result)) {
		return Result;
	}

	Result = Stream->lpVtbl->GetInputStreamAt(Stream, Offset, &InputStream);
	if (FAILED(Result)) {
		PdfRelease(Buffer);
		return Result;
	}

	Done = 0;

	while (Done < Size) {
		IRtAsyncOperationWithProgress *Operation;
		IBuffer *ResultBuffer;
		ULONG Length;

		Result = InputStream->lpVtbl->ReadAsync(
			InputStream,
			(IBuffer *) Buffer,
			Size - Done,
			0,
			&Operation);

		if (FAILED(Result)) {
			break;
		}

		ResultBuffer = NULL;
		Result = WaitForOperation(Operation);

		if (SUCCEEDED(Result)) {
			Result = Operation->lpVtbl->GetResults(Operation, &ResultBuffer);
		}

		Operation->lpVtbl->Release(Operation);

		if (FAILED(Result)) {
			break;
		}

		if (!ResultBuffer) {
			Result = E_UNEXPECTED;
			break;
		}

		Result = CopyFromBuffer(ResultBuffer, Destination + Done, Size - Done, &Length);
		ResultBuffer->lpVtbl->Release(ResultBuffer);

		if (FAILED(Result)) {
			break;
		}

		if (Length == 0) {
			// The stream is shorter than it was when the document was opened.
			Result = HRESULT_FROM_WIN32(ERROR_HANDLE_EOF);
			break;
		}

		Done += Length;
	}

	InputStream->lpVtbl->Release(InputStream);
	PdfRelease(Buffer);
	return Result;
}

HRESULT PdfReaderInitialize(
	OUT	PPDF_READER			Reader,
	IN	IRandomAccessStream	*Stream)
{
	IRandomAccessStream *Clone;
	ULONGLONG Size;
	HRESULT Result;

	RtlZeroMemory(Reader, sizeof(*Reader));

	Result = Stream->lpVtbl->get_Size(Stream, &Size);
	if (FAILED(Result)) {
		return Result;
	}

	if (Size > 0xFFFFFFFF) {
		// PDFium uses 32-bit offsets.
		return HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE);
	}

	//
	// Use a stream of our own if possible, so that the document remains usable
	// if the program closes the stream. Some streams can't be cloned.
	//

	Clone = NULL;
	Result = Stream->lpVtbl->CloneStream(Stream, &Clone);

	if (SUCCEEDED(Result) && Clone) {
		Reader->Stream = Clone;
	} else {
		Stream->lpVtbl->AddRef(Stream);
		Reader->Stream = Stream;
	}

	Reader->FileSize = (ULONG) Size;
	return S_OK;
}

VOID PdfReaderCleanup(
	IN OUT	PPDF_READER		Reader)
{
	ULONG Index;

	for (Index = 0; Index < ARRAYSIZE(Reader->Blocks); ++Index) {
		SafeFree(Reader->Blocks[Index].Data);
	}

	if (Reader->Stream) {
		Reader->Stream->lpVtbl->Release(Reader->Stream);
		Reader->Stream = NULL;
	}
}

STATIC PPDF_READER_BLOCK GetReaderBlock(
	IN	PPDF_READER	Reader,
	IN	ULONG		Offset)
{
	PPDF_READER_BLOCK Block;
	ULONG Index;
	HRESULT Result;

	// Find the block, or else the one which hasn't been used for the longest time.
	Block = &Reader->Blocks[0];

	for (Index = 0; Index < ARRAYSIZE(Reader->Blocks); ++Index) {
		if (Reader->Blocks[Index].Length != 0 &&
			Reader->Blocks[Index].Offset == Offset) {

			Block = &Reader->Blocks[Index];
			Block->LastUse = ++Reader->UseCounter;
			return Block;
		}

		if (Reader->Blocks[Index].LastUse < Block->LastUse) {
			Block = &Reader->Blocks[Index];
		}
	}

	if (!Block->Data) {
		Block->Data = SafeAlloc(BYTE, PDF_READER_BLOCK_SIZE);

		if (!Block->Data) {
			Reader->LastError = E_OUTOFMEMORY;
			return NULL;
		}
	}

	Block->Length = 0;
	Block->LastUse = ++Reader->UseCounter;

	Result = ReadFromStream(
		Reader->Stream,
		Offset,
		Block->Data,
		min(PDF_READER_BLOCK_SIZE, Reader->FileSize - Offset));

	if (FAILED(Result)) {
		KexLogWarningEvent(L"Failed to read from a PDF stream (0x%08lx)", Result);
		Reader->LastError = Result;
		return NULL;
	}

	Block->Offset = Offset;
	Block->Length = min(PDF_READER_BLOCK_SIZE, Reader->FileSize - Offset);
	return Block;
}

//
// Called by PDFium while the engine lock is held. Returns nonzero on success.
//
INT __cdecl PdfReaderGetBlock(
	IN	PVOID	Parameter,
	IN	ULONG	Position,
	OUT	PBYTE	Buffer,
	IN	ULONG	Size)
{
	PPDF_READER Reader;

	Reader = (PPDF_READER) Parameter;

	if (Position > Reader->FileSize || Size > Reader->FileSize - Position) {
		return FALSE;
	}

	while (Size != 0) {
		PPDF_READER_BLOCK Block;
		ULONG OffsetInBlock;
		ULONG Length;

		OffsetInBlock = Position % PDF_READER_BLOCK_SIZE;
		Block = GetReaderBlock(Reader, Position - OffsetInBlock);

		if (!Block) {
			return FALSE;
		}

		Length = min(Size, Block->Length - OffsetInBlock);
		RtlCopyMemory(Buffer, Block->Data + OffsetInBlock, Length);

		Buffer += Length;
		Position += Length;
		Size -= Length;
	}

	return TRUE;
}

///////////////////////////////////////////////////////////////////////////////
//
// Writing
//

//
// Write data to the beginning of a stream and remove everything after it.
//
HRESULT PdfReplaceStreamContents(
	IN	IRandomAccessStream	*Stream,
	IN	PCVOID				Data,
	IN	ULONG				Size)
{
	IOutputStream *OutputStream;
	PMEMORY_BUFFER Buffer;
	IRtAsyncOperationWithProgress *Operation;
	HRESULT Result;
	ULONG Written;

	Result = CreateMemoryBuffer(Size, &Buffer);
	if (FAILED(Result)) {
		return Result;
	}

	RtlCopyMemory(Buffer->Data, Data, Size);
	Buffer->Length = Size;

	Result = Stream->lpVtbl->GetOutputStreamAt(Stream, 0, &OutputStream);
	if (FAILED(Result)) {
		PdfRelease(Buffer);
		return Result;
	}

	Result = OutputStream->lpVtbl->WriteAsync(OutputStream, (IBuffer *) Buffer, &Operation);

	if (SUCCEEDED(Result)) {
		Written = 0;
		Result = WaitForOperation(Operation);

		if (SUCCEEDED(Result)) {
			Result = Operation->lpVtbl->GetResults(Operation, &Written);
		}

		if (SUCCEEDED(Result) && Written != Size) {
			Result = HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
		}

		Operation->lpVtbl->Release(Operation);
	}

	OutputStream->lpVtbl->Release(OutputStream);
	PdfRelease(Buffer);

	if (SUCCEEDED(Result)) {
		Result = Stream->lpVtbl->put_Size(Stream, Size);
	}

	return Result;
}
