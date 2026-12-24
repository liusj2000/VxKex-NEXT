#pragma once

#include <KexComm.h>
#include <KexDll.h>
#include <KxCom.h>
#include <KxPdf.h>

EXTERN PKEX_PROCESS_DATA KexData;

// Queried on a page to find out whether it was created by this DLL. Returns
// the PPDF_PAGE. {B2A4C0B5-7C1E-4D0C-9C39-6A6E0E1B7C5D}
DEFINE_GUID(IID_KxPdfPage, 0xB2A4C0B5, 0x7C1E, 0x4D0C, 0x9C, 0x39, 0x6A, 0x6E, 0x0E, 0x1B, 0x7C, 0x5D);

// {E8F7FE7A-191C-466D-AD95-975678BDA998}
DEFINE_GUID(IID_KxID2D1DeviceContext, 0xE8F7FE7A, 0x191C, 0x466D, 0xAD, 0x95, 0x97, 0x56, 0x78, 0xBD, 0xA9, 0x98);

// {B4F34A19-2383-4D76-94F6-EC343657C3DC}
DEFINE_GUID(IID_KxID2D1CommandList, 0xB4F34A19, 0x2383, 0x4D76, 0x94, 0xF6, 0xEC, 0x34, 0x36, 0x57, 0xC3, 0xDC);

#define DIP_PER_POINT	(96.0f / 72.0f)

//
// object.c
//
// Every object consists of a PDF_OBJECT followed by its own data. An object has
// one or two interfaces, whose vtables are at the start of the structure.
//

typedef struct _PDF_OBJECT TYPEDEF_TYPE_NAME(PDF_OBJECT);

typedef struct _PDF_OBJECT_CLASS {
	CONST IID	*PrimaryIid;
	CONST IID	*SecondaryIid;		// optional
	CONST IID	*PrivateIid;		// optional
	PCWSTR		RuntimeClassName;	// NULL if this isn't a Windows Runtime object
	VOID		(*Destroy)(PVOID);	// optional, frees everything but the structure
} TYPEDEF_TYPE_NAME(PDF_OBJECT_CLASS);

struct _PDF_OBJECT {
	PCVOID						PrimaryVtbl;
	PCVOID						SecondaryVtbl;
	CONST PDF_OBJECT_CLASS		*Class;
	VOLATILE LONG				RefCount;
	IUnknown * VOLATILE			Marshaler;
};

HRESULT PdfCreateObject(
	IN	SIZE_T						Size,
	IN	CONST PDF_OBJECT_CLASS		*Class,
	IN	PCVOID						PrimaryVtbl,
	IN	PCVOID						SecondaryVtbl OPTIONAL,
	OUT	PPVOID						Object);

HRESULT PdfPinModule(
	VOID);

ULONG PdfAddRef(
	IN	PVOID	Object);

ULONG PdfRelease(
	IN	PVOID	Object);

HRESULT STDMETHODCALLTYPE PdfPrimary_QueryInterface(PVOID, REFIID, PPVOID);
ULONG STDMETHODCALLTYPE PdfPrimary_AddRef(PVOID);
ULONG STDMETHODCALLTYPE PdfPrimary_Release(PVOID);
HRESULT STDMETHODCALLTYPE PdfPrimary_GetIids(PVOID, PULONG, IID **);
HRESULT STDMETHODCALLTYPE PdfPrimary_GetRuntimeClassName(PVOID, HSTRING *);
HRESULT STDMETHODCALLTYPE PdfObject_GetTrustLevel(PVOID, TrustLevel *);
HRESULT STDMETHODCALLTYPE PdfSecondary_QueryInterface(PVOID, REFIID, PPVOID);
ULONG STDMETHODCALLTYPE PdfSecondary_AddRef(PVOID);
ULONG STDMETHODCALLTYPE PdfSecondary_Release(PVOID);
HRESULT STDMETHODCALLTYPE PdfSecondary_GetIids(PVOID, PULONG, IID **);
HRESULT STDMETHODCALLTYPE PdfSecondary_GetRuntimeClassName(PVOID, HSTRING *);

// Object which contains the secondary interface.
#define OBJECT_FROM_SECONDARY(Interface) \
	((PVOID) CONTAINING_RECORD(Interface, PDF_OBJECT, SecondaryVtbl))

#define PRIMARY_UNKNOWN \
	(PVOID) PdfPrimary_QueryInterface, \
	(PVOID) PdfPrimary_AddRef, \
	(PVOID) PdfPrimary_Release

#define PRIMARY_INSPECTABLE \
	PRIMARY_UNKNOWN, \
	(PVOID) PdfPrimary_GetIids, \
	(PVOID) PdfPrimary_GetRuntimeClassName, \
	(PVOID) PdfObject_GetTrustLevel

#define SECONDARY_UNKNOWN \
	(PVOID) PdfSecondary_QueryInterface, \
	(PVOID) PdfSecondary_AddRef, \
	(PVOID) PdfSecondary_Release

#define SECONDARY_INSPECTABLE \
	SECONDARY_UNKNOWN, \
	(PVOID) PdfSecondary_GetIids, \
	(PVOID) PdfSecondary_GetRuntimeClassName, \
	(PVOID) PdfObject_GetTrustLevel

//
// engine.c
//
// PDFium's functions use the __cdecl calling convention, although its header
// also mentions __stdcall. Callbacks are __cdecl, too.
//

typedef struct _FPDF_FILEACCESS {
	ULONG	FileLength;
	INT		(__cdecl *GetBlock)(PVOID Parameter, ULONG Position, PBYTE Buffer, ULONG Size);
	PVOID	Parameter;
} TYPEDEF_TYPE_NAME(FPDF_FILEACCESS);

// All callbacks are optional for programs which don't process user input.
typedef struct _FPDF_FORMFILLINFO {
	INT		Version;
	PVOID	Reserved[31];
} TYPEDEF_TYPE_NAME(FPDF_FORMFILLINFO);

typedef struct _FS_RECTF {
	FLOAT	Left;
	FLOAT	Top;
	FLOAT	Right;
	FLOAT	Bottom;
} TYPEDEF_TYPE_NAME(FS_RECTF);

typedef BOOL (__cdecl *PFN_PAGE_BOX)(PVOID Page, FLOAT *Left, FLOAT *Bottom, FLOAT *Right, FLOAT *Top);

#define FPDF_ERR_PASSWORD	4
#define FPDFBitmap_BGRA		4
#define FPDF_ANNOT			1

#define PDFIUM_FUNCTIONS(X) \
	X(VOID,		FPDF_InitLibrary,					(VOID)) \
	X(ULONG,	FPDF_GetLastError,					(VOID)) \
	X(PVOID,	FPDF_LoadCustomDocument,			(PFPDF_FILEACCESS, PCSTR Password)) \
	X(VOID,		FPDF_CloseDocument,					(PVOID Document)) \
	X(INT,		FPDF_GetPageCount,					(PVOID Document)) \
	X(PVOID,	FPDF_LoadPage,						(PVOID Document, INT Index)) \
	X(VOID,		FPDF_ClosePage,						(PVOID Page)) \
	X(FLOAT,	FPDF_GetPageWidthF,					(PVOID Page)) \
	X(FLOAT,	FPDF_GetPageHeightF,				(PVOID Page)) \
	X(BOOL,		FPDF_GetPageBoundingBox,			(PVOID Page, PFS_RECTF)) \
	X(INT,		FPDFPage_GetRotation,				(PVOID Page)) \
	X(BOOL,		FPDFPage_GetMediaBox,				(PVOID Page, FLOAT *, FLOAT *, FLOAT *, FLOAT *)) \
	X(BOOL,		FPDFPage_GetCropBox,				(PVOID Page, FLOAT *, FLOAT *, FLOAT *, FLOAT *)) \
	X(BOOL,		FPDFPage_GetBleedBox,				(PVOID Page, FLOAT *, FLOAT *, FLOAT *, FLOAT *)) \
	X(BOOL,		FPDFPage_GetTrimBox,				(PVOID Page, FLOAT *, FLOAT *, FLOAT *, FLOAT *)) \
	X(BOOL,		FPDFPage_GetArtBox,					(PVOID Page, FLOAT *, FLOAT *, FLOAT *, FLOAT *)) \
	X(PVOID,	FPDFBitmap_CreateEx,				(INT Width, INT Height, INT Format, PVOID Bits, INT Stride)) \
	X(BOOL,		FPDFBitmap_FillRect,				(PVOID Bitmap, INT Left, INT Top, INT Width, INT Height, ULONG Argb)) \
	X(VOID,		FPDFBitmap_Destroy,					(PVOID Bitmap)) \
	X(VOID,		FPDF_RenderPageBitmap,				(PVOID Bitmap, PVOID Page, INT X, INT Y, INT Width, INT Height, INT Rotate, INT Flags)) \
	X(INT,		FPDF_GetFormType,					(PVOID Document)) \
	X(PVOID,	FPDFDOC_InitFormFillEnvironment,	(PVOID Document, PFPDF_FORMFILLINFO)) \
	X(VOID,		FPDFDOC_ExitFormFillEnvironment,	(PVOID Form)) \
	X(VOID,		FPDF_SetFormFieldHighlightAlpha,	(PVOID Form, BYTE Alpha)) \
	X(VOID,		FORM_OnAfterLoadPage,				(PVOID Page, PVOID Form)) \
	X(VOID,		FORM_OnBeforeClosePage,				(PVOID Page, PVOID Form)) \
	X(VOID,		FPDF_FFLDraw,						(PVOID Form, PVOID Bitmap, PVOID Page, INT X, INT Y, INT Width, INT Height, INT Rotate, INT Flags))

typedef struct _PDFIUM_API {
#define X(ReturnType, Name, Parameters) ReturnType (__cdecl *Name) Parameters;
	PDFIUM_FUNCTIONS(X)
#undef X
} TYPEDEF_TYPE_NAME(PDFIUM_API);

EXTERN PDFIUM_API Pdfium;

VOID PdfInitializeLock(
	VOID);

HRESULT PdfInitializeEngine(
	VOID);

// This lock protects PDFium, which isn't thread safe, and the fields of all
// documents and pages. It can be acquired recursively.
VOID PdfLock(
	VOID);

VOID PdfUnlock(
	VOID);

//
// stream.c
//

#define PDF_READER_BLOCK_SIZE	(64 * 1024)
#define PDF_READER_BLOCKS		16

typedef struct _PDF_READER_BLOCK {
	PBYTE	Data;
	ULONG	Offset;
	ULONG	Length;
	ULONG	LastUse;
} TYPEDEF_TYPE_NAME(PDF_READER_BLOCK);

typedef struct _PDF_READER {
	IRandomAccessStream	*Stream;
	ULONG				FileSize;
	ULONG				UseCounter;
	HRESULT				LastError;
	PDF_READER_BLOCK	Blocks[PDF_READER_BLOCKS];
} TYPEDEF_TYPE_NAME(PDF_READER);

HRESULT PdfReaderInitialize(
	OUT	PPDF_READER			Reader,
	IN	IRandomAccessStream	*Stream);

VOID PdfReaderCleanup(
	IN OUT	PPDF_READER		Reader);

INT __cdecl PdfReaderGetBlock(
	IN	PVOID	Parameter,
	IN	ULONG	Position,
	OUT	PBYTE	Buffer,
	IN	ULONG	Size);

HRESULT PdfReplaceStreamContents(
	IN	IRandomAccessStream	*Stream,
	IN	PCVOID				Data,
	IN	ULONG				Size);

//
// document.c
//

// The open file. Shared by a document and its pages.
typedef struct _PDF_CORE {
	VOLATILE LONG		RefCount;
	PDF_READER			Reader;
	FPDF_FILEACCESS		FileAccess;
	PVOID				Document;
	FPDF_FORMFILLINFO	FormInfo;
	PVOID				Form;
	ULONG				PageCount;
	BOOLEAN				PasswordProtected;
} TYPEDEF_TYPE_NAME(PDF_CORE);

VOID PdfReleaseCore(
	IN	PPDF_CORE	Core);

EXTERN PDF_OBJECT PdfDocumentFactory;

//
// page.c
//

typedef struct _PDF_PAGE {
	PDF_OBJECT	Object;
	ULONG		Index;
	FLOAT		Width;			// DIP
	FLOAT		Height;
	PPDF_CORE	Core;			// NULL if the page was closed
	PVOID		Page;
} TYPEDEF_TYPE_NAME(PDF_PAGE);

HRESULT PdfCreatePage(
	IN	PPDF_CORE	Core,
	IN	ULONG		Index,
	OUT	IPdfPage	**Page);

EXTERN PDF_OBJECT PdfPageRenderOptionsFactory;

//
// render.c
//

typedef struct _PDF_RENDER_OPTIONS {
	RtRect	SourceRect;
	ULONG	DestinationWidth;
	ULONG	DestinationHeight;
	ULONG	BackgroundArgb;
	GUID	BitmapEncoderId;
} TYPEDEF_TYPE_NAME(PDF_RENDER_OPTIONS);

HRESULT PdfRenderPageToStream(
	IN	PPDF_PAGE				Page,
	IN	IRandomAccessStream		*Stream,
	IN	PPDF_RENDER_OPTIONS		Options);

HRESULT PdfRenderPagePreview(
	IN	PPDF_PAGE				Page);
