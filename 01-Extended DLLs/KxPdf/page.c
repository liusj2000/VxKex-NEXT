///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     page.c
//
// Abstract:
//
//     Implements the Windows.Data.Pdf classes PdfPage, PdfPageDimensions and
//     PdfPageRenderOptions.
//
//     Not compared against Windows 10: the coordinate system of the boxes in
//     PdfPageDimensions. They are in DIPs, relative to the top left corner of
//     the media box, and don't take the rotation of the page into account.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxpdfp.h"

#define PDF_BOX_COUNT 5	// media, crop, bleed, trim, art

typedef struct _PDF_PAGE_DIMENSIONS {
	PDF_OBJECT	Object;
	RtRect		Boxes[PDF_BOX_COUNT];
} TYPEDEF_TYPE_NAME(PDF_PAGE_DIMENSIONS);

typedef struct _PDF_PAGE_RENDER_OPTIONS {
	PDF_OBJECT	Object;
	RtRect		SourceRect;
	ULONG		DestinationWidth;
	ULONG		DestinationHeight;
	RtColor		BackgroundColor;
	BOOLEAN		IsIgnoringHighContrast;
	GUID		BitmapEncoderId;
} TYPEDEF_TYPE_NAME(PDF_PAGE_RENDER_OPTIONS);

typedef struct _PAGE_CONTEXT {
	PPDF_PAGE			Page;
	IRandomAccessStream	*Stream;
	PDF_RENDER_OPTIONS	Options;
} TYPEDEF_TYPE_NAME(PAGE_CONTEXT);

// CLSID_WICPngEncoder, which is also the value of BitmapEncoder.PngEncoderId
STATIC CONST GUID PngEncoderId =
	{0x27949969, 0x876A, 0x41D7, {0x94, 0x47, 0x56, 0x8F, 0x6A, 0x35, 0xA4, 0xDC}};

///////////////////////////////////////////////////////////////////////////////
//
// PdfPageDimensions
//

STATIC HRESULT GetBox(
	IN	PPDF_PAGE_DIMENSIONS	This,
	IN	ULONG					Index,
	OUT	RtRect					*Rect)
{
	if (!Rect) {
		return E_POINTER;
	}

	*Rect = This->Boxes[Index];
	return S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE PdfPageDimensions_get_MediaBox(PPDF_PAGE_DIMENSIONS This, RtRect *Rect)
{ return GetBox(This, 0, Rect); }
STATIC HRESULT STDMETHODCALLTYPE PdfPageDimensions_get_CropBox(PPDF_PAGE_DIMENSIONS This, RtRect *Rect)
{ return GetBox(This, 1, Rect); }
STATIC HRESULT STDMETHODCALLTYPE PdfPageDimensions_get_BleedBox(PPDF_PAGE_DIMENSIONS This, RtRect *Rect)
{ return GetBox(This, 2, Rect); }
STATIC HRESULT STDMETHODCALLTYPE PdfPageDimensions_get_TrimBox(PPDF_PAGE_DIMENSIONS This, RtRect *Rect)
{ return GetBox(This, 3, Rect); }
STATIC HRESULT STDMETHODCALLTYPE PdfPageDimensions_get_ArtBox(PPDF_PAGE_DIMENSIONS This, RtRect *Rect)
{ return GetBox(This, 4, Rect); }

STATIC CONST PDF_OBJECT_CLASS PdfPageDimensionsClass = {
	&IID_IPdfPageDimensions,
	NULL,
	NULL,
	L"Windows.Data.Pdf.PdfPageDimensions",
	NULL
};

STATIC CONST PVOID PdfPageDimensionsVtbl[] = {
	PRIMARY_INSPECTABLE,
	(PVOID) PdfPageDimensions_get_MediaBox,
	(PVOID) PdfPageDimensions_get_CropBox,
	(PVOID) PdfPageDimensions_get_BleedBox,
	(PVOID) PdfPageDimensions_get_TrimBox,
	(PVOID) PdfPageDimensions_get_ArtBox
};

STATIC HRESULT STDMETHODCALLTYPE PdfPage_get_Dimensions(
	IN	PPDF_PAGE			This,
	OUT	IPdfPageDimensions	**DimensionsOut)
{
	PPDF_PAGE_DIMENSIONS Dimensions;
	PFN_PAGE_BOX GetPageBox[PDF_BOX_COUNT];
	FS_RECTF Boxes[PDF_BOX_COUNT];
	FS_RECTF BoundingBox;
	HRESULT Result;
	ULONG Index;

	if (!DimensionsOut) {
		return E_POINTER;
	}

	*DimensionsOut = NULL;

	Result = PdfCreateObject(
		sizeof(PDF_PAGE_DIMENSIONS),
		&PdfPageDimensionsClass,
		PdfPageDimensionsVtbl,
		NULL,
		(PPVOID) &Dimensions);

	if (FAILED(Result)) {
		return Result;
	}

	PdfLock();

	if (!This->Core) {
		PdfUnlock();
		PdfRelease(Dimensions);
		return RO_E_CLOSED;
	}

	GetPageBox[0] = Pdfium.FPDFPage_GetMediaBox;
	GetPageBox[1] = Pdfium.FPDFPage_GetCropBox;
	GetPageBox[2] = Pdfium.FPDFPage_GetBleedBox;
	GetPageBox[3] = Pdfium.FPDFPage_GetTrimBox;
	GetPageBox[4] = Pdfium.FPDFPage_GetArtBox;

	// This is the visible area of the page. It takes inherited boxes into
	// account, unlike the functions above.
	if (!Pdfium.FPDF_GetPageBoundingBox(This->Page, &BoundingBox)) {
		PdfUnlock();
		PdfRelease(Dimensions);
		return E_FAIL;
	}

	for (Index = 0; Index < PDF_BOX_COUNT; ++Index) {
		if (!GetPageBox[Index](
			This->Page,
			&Boxes[Index].Left,
			&Boxes[Index].Bottom,
			&Boxes[Index].Right,
			&Boxes[Index].Top)) {

			// The default value of the crop box is the media box, and the
			// default value of the others is the crop box.
			Boxes[Index] = (Index <= 1) ? BoundingBox : Boxes[1];
		}
	}

	PdfUnlock();

	for (Index = 0; Index < PDF_BOX_COUNT; ++Index) {
		Dimensions->Boxes[Index].X		= (Boxes[Index].Left - Boxes[0].Left) * DIP_PER_POINT;
		Dimensions->Boxes[Index].Y		= (Boxes[0].Top - Boxes[Index].Top) * DIP_PER_POINT;
		Dimensions->Boxes[Index].Width	= (Boxes[Index].Right - Boxes[Index].Left) * DIP_PER_POINT;
		Dimensions->Boxes[Index].Height	= (Boxes[Index].Top - Boxes[Index].Bottom) * DIP_PER_POINT;
	}

	*DimensionsOut = (IPdfPageDimensions *) Dimensions;
	return S_OK;
}

///////////////////////////////////////////////////////////////////////////////
//
// Asynchronous methods of PdfPage
//

STATIC VOID CALLBACK PageCleanup(
	IN	PVOID	Parameter)
{
	PPAGE_CONTEXT Context;

	Context = (PPAGE_CONTEXT) Parameter;

	if (Context->Stream) {
		Context->Stream->lpVtbl->Release(Context->Stream);
	}

	PdfRelease(Context->Page);
	SafeFree(Context);
}

STATIC HRESULT CALLBACK RenderWorker(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	IN	PVOID					Parameter,
	OUT	PKXCOM_ASYNC_RESULT		OperationResult)
{
	PPAGE_CONTEXT Context;

	Context = (PPAGE_CONTEXT) Parameter;
	return PdfRenderPageToStream(Context->Page, Context->Stream, &Context->Options);
}

STATIC HRESULT CALLBACK PrepareWorker(
	IN	PKXCOM_ASYNC_OPERATION	Operation,
	IN	PVOID					Parameter,
	OUT	PKXCOM_ASYNC_RESULT		OperationResult)
{
	return PdfRenderPagePreview(((PPAGE_CONTEXT) Parameter)->Page);
}

STATIC CONST KXCOM_ASYNC_DESCRIPTION RenderDescription = {
	&IID_IRtAsyncAction,
	L"Windows.Foundation.IAsyncAction",
	KxComAsyncResultNone,
	FALSE,
	RenderWorker,
	PageCleanup
};

STATIC CONST KXCOM_ASYNC_DESCRIPTION PrepareDescription = {
	&IID_IRtAsyncAction,
	L"Windows.Foundation.IAsyncAction",
	KxComAsyncResultNone,
	FALSE,
	PrepareWorker,
	PageCleanup
};

STATIC BOOLEAN IsPageClosed(
	IN	PPDF_PAGE	Page)
{
	BOOLEAN Closed;

	PdfLock();
	Closed = (Page->Core == NULL);
	PdfUnlock();

	return Closed;
}

STATIC HRESULT CreatePageContext(
	IN	PPDF_PAGE		Page,
	OUT	PPAGE_CONTEXT	*ContextOut)
{
	PPAGE_CONTEXT Context;

	*ContextOut = NULL;

	if (IsPageClosed(Page)) {
		return RO_E_CLOSED;
	}

	Context = SafeAlloc(PAGE_CONTEXT, 1);
	if (!Context) {
		return E_OUTOFMEMORY;
	}

	RtlZeroMemory(Context, sizeof(*Context));
	PdfAddRef(Page);
	Context->Page = Page;

	*ContextOut = Context;
	return S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE PdfPage_RenderWithOptionsToStreamAsync(
	IN	PPDF_PAGE				This,
	IN	IUnknown				*OutputStream,
	IN	IPdfPageRenderOptions	*Options OPTIONAL,
	OUT	IRtAsyncAction			**Action)
{
	PPAGE_CONTEXT Context;
	HRESULT Result;
	RtColor Color;
	BOOLEAN CanWrite;

	if (!Action) {
		return E_POINTER;
	}

	*Action = NULL;

	if (!OutputStream) {
		return E_INVALIDARG;
	}

	Result = CreatePageContext(This, &Context);
	if (FAILED(Result)) {
		return Result;
	}

	Result = OutputStream->lpVtbl->QueryInterface(
		OutputStream,
		&IID_IRandomAccessStream,
		(PPVOID) &Context->Stream);

	if (SUCCEEDED(Result)) {
		Result = Context->Stream->lpVtbl->get_CanWrite(Context->Stream, &CanWrite);

		if (SUCCEEDED(Result) && !CanWrite) {
			Result = E_ACCESSDENIED;
		}
	}

	Context->Options.BackgroundArgb = 0xFFFFFFFF;
	Context->Options.BitmapEncoderId = PngEncoderId;

	// Take a copy of the options, because the program can change them while
	// the page is being drawn.
	if (SUCCEEDED(Result) && Options) {
		Result = Options->lpVtbl->get_SourceRect(Options, &Context->Options.SourceRect);

		if (SUCCEEDED(Result)) {
			Result = Options->lpVtbl->get_DestinationWidth(Options, &Context->Options.DestinationWidth);
		}

		if (SUCCEEDED(Result)) {
			Result = Options->lpVtbl->get_DestinationHeight(Options, &Context->Options.DestinationHeight);
		}

		if (SUCCEEDED(Result)) {
			Result = Options->lpVtbl->get_BitmapEncoderId(Options, &Context->Options.BitmapEncoderId);
		}

		if (SUCCEEDED(Result)) {
			Result = Options->lpVtbl->get_BackgroundColor(Options, &Color);
		}

		if (SUCCEEDED(Result)) {
			Context->Options.BackgroundArgb =
				((ULONG) Color.A << 24) | ((ULONG) Color.R << 16) |
				((ULONG) Color.G << 8) | Color.B;
		}
	}

	if (FAILED(Result)) {
		PageCleanup(Context);
		return Result;
	}

	return KxComStartAsyncOperation(&RenderDescription, Context, (PPVOID) Action);
}

STATIC HRESULT STDMETHODCALLTYPE PdfPage_RenderToStreamAsync(
	IN	PPDF_PAGE		This,
	IN	IUnknown		*OutputStream,
	OUT	IRtAsyncAction	**Action)
{
	return PdfPage_RenderWithOptionsToStreamAsync(This, OutputStream, NULL, Action);
}

//
// Loads the fonts and images of the page, so that it can be drawn faster.
//
STATIC HRESULT STDMETHODCALLTYPE PdfPage_PreparePageAsync(
	IN	PPDF_PAGE		This,
	OUT	IRtAsyncAction	**Action)
{
	PPAGE_CONTEXT Context;
	HRESULT Result;

	if (!Action) {
		return E_POINTER;
	}

	*Action = NULL;

	Result = CreatePageContext(This, &Context);
	if (FAILED(Result)) {
		return Result;
	}

	return KxComStartAsyncOperation(&PrepareDescription, Context, (PPVOID) Action);
}

///////////////////////////////////////////////////////////////////////////////
//
// Properties of PdfPage
//

STATIC HRESULT STDMETHODCALLTYPE PdfPage_get_Index(
	IN	PPDF_PAGE	This,
	OUT	PULONG		Index)
{
	if (!Index) {
		return E_POINTER;
	}

	*Index = This->Index;
	return IsPageClosed(This) ? RO_E_CLOSED : S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE PdfPage_get_Size(
	IN	PPDF_PAGE	This,
	OUT	RtSize		*Size)
{
	if (!Size) {
		return E_POINTER;
	}

	Size->Width = This->Width;
	Size->Height = This->Height;
	return IsPageClosed(This) ? RO_E_CLOSED : S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE PdfPage_get_Rotation(
	IN	PPDF_PAGE	This,
	OUT	PULONG		Rotation)
{
	if (!Rotation) {
		return E_POINTER;
	}

	*Rotation = 0;
	PdfLock();

	if (!This->Core) {
		PdfUnlock();
		return RO_E_CLOSED;
	}

	// Both PDFium and PdfPageRotation use multiples of 90 degrees, clockwise.
	*Rotation = (ULONG) Pdfium.FPDFPage_GetRotation(This->Page) & 3;
	PdfUnlock();
	return S_OK;
}

//
// A page can state its natural magnification in the optional PZ entry, for
// which 1.0 is the neutral value. PDFium has no function to read that entry, so
// the few documents which contain it are treated as if they didn't.
//
STATIC HRESULT STDMETHODCALLTYPE PdfPage_get_PreferredZoom(
	IN	PPDF_PAGE	This,
	OUT	FLOAT		*Zoom)
{
	if (!Zoom) {
		return E_POINTER;
	}

	*Zoom = 1.0f;
	return IsPageClosed(This) ? RO_E_CLOSED : S_OK;
}

STATIC VOID ClosePage(
	IN	PVOID	Object)
{
	PPDF_PAGE Page;
	PPDF_CORE Core;

	Page = (PPDF_PAGE) Object;

	PdfLock();
	Core = Page->Core;
	Page->Core = NULL;

	if (Page->Page) {
		if (Core->Form) {
			Pdfium.FORM_OnBeforeClosePage(Page->Page, Core->Form);
		}

		Pdfium.FPDF_ClosePage(Page->Page);
		Page->Page = NULL;
	}

	PdfUnlock();

	if (Core) {
		PdfReleaseCore(Core);
	}
}

STATIC HRESULT STDMETHODCALLTYPE PdfPage_Close(
	IN	PVOID	This)
{
	ClosePage(OBJECT_FROM_SECONDARY(This));
	return S_OK;
}

STATIC CONST PDF_OBJECT_CLASS PdfPageClass = {
	&IID_IPdfPage,
	&IID_IClosable,
	&IID_KxPdfPage,
	L"Windows.Data.Pdf.PdfPage",
	ClosePage
};

STATIC CONST PVOID PdfPageVtbl[] = {
	PRIMARY_INSPECTABLE,
	(PVOID) PdfPage_RenderToStreamAsync,
	(PVOID) PdfPage_RenderWithOptionsToStreamAsync,
	(PVOID) PdfPage_PreparePageAsync,
	(PVOID) PdfPage_get_Index,
	(PVOID) PdfPage_get_Size,
	(PVOID) PdfPage_get_Dimensions,
	(PVOID) PdfPage_get_Rotation,
	(PVOID) PdfPage_get_PreferredZoom
};

STATIC CONST PVOID PdfPageClosableVtbl[] = {
	SECONDARY_INSPECTABLE,
	(PVOID) PdfPage_Close
};

HRESULT PdfCreatePage(
	IN	PPDF_CORE	Core,
	IN	ULONG		Index,
	OUT	IPdfPage	**PageOut)
{
	PPDF_PAGE Page;
	HRESULT Result;

	*PageOut = NULL;

	Result = PdfCreateObject(
		sizeof(PDF_PAGE),
		&PdfPageClass,
		PdfPageVtbl,
		PdfPageClosableVtbl,
		(PPVOID) &Page);

	if (FAILED(Result)) {
		return Result;
	}

	InterlockedIncrement(&Core->RefCount);
	Page->Core = Core;
	Page->Index = Index;

	PdfLock();
	Page->Page = Pdfium.FPDF_LoadPage(Core->Document, (INT) Index);

	if (Page->Page) {
		if (Core->Form) {
			Pdfium.FORM_OnAfterLoadPage(Page->Page, Core->Form);
		}

		// These already take the crop box and the rotation into account.
		Page->Width = Pdfium.FPDF_GetPageWidthF(Page->Page) * DIP_PER_POINT;
		Page->Height = Pdfium.FPDF_GetPageHeightF(Page->Page) * DIP_PER_POINT;
	}

	PdfUnlock();

	if (!Page->Page || !(Page->Width > 0.0f) || !(Page->Height > 0.0f)) {
		PdfRelease(Page);
		return FAILED(Core->Reader.LastError) ? Core->Reader.LastError : E_FAIL;
	}

	*PageOut = (IPdfPage *) Page;
	return S_OK;
}

///////////////////////////////////////////////////////////////////////////////
//
// PdfPageRenderOptions
//

#define DEFINE_OPTION(Name, Type) \
STATIC HRESULT STDMETHODCALLTYPE PdfPageRenderOptions_get_##Name(PPDF_PAGE_RENDER_OPTIONS This, Type *Value) \
{ \
	if (!Value) { \
		return E_POINTER; \
	} \
	*Value = This->Name; \
	return S_OK; \
} \
STATIC HRESULT STDMETHODCALLTYPE PdfPageRenderOptions_put_##Name(PPDF_PAGE_RENDER_OPTIONS This, Type Value) \
{ \
	This->Name = Value; \
	return S_OK; \
}

DEFINE_OPTION(SourceRect, RtRect)
DEFINE_OPTION(DestinationWidth, ULONG)
DEFINE_OPTION(DestinationHeight, ULONG)
DEFINE_OPTION(BackgroundColor, RtColor)
DEFINE_OPTION(BitmapEncoderId, GUID)

// Pages are always drawn with their own colors, so this has no further effect.
DEFINE_OPTION(IsIgnoringHighContrast, BOOLEAN)

STATIC CONST PDF_OBJECT_CLASS PdfPageRenderOptionsClass = {
	&IID_IPdfPageRenderOptions,
	NULL,
	NULL,
	L"Windows.Data.Pdf.PdfPageRenderOptions",
	NULL
};

STATIC CONST PVOID PdfPageRenderOptionsVtbl[] = {
	PRIMARY_INSPECTABLE,
	(PVOID) PdfPageRenderOptions_get_SourceRect,
	(PVOID) PdfPageRenderOptions_put_SourceRect,
	(PVOID) PdfPageRenderOptions_get_DestinationWidth,
	(PVOID) PdfPageRenderOptions_put_DestinationWidth,
	(PVOID) PdfPageRenderOptions_get_DestinationHeight,
	(PVOID) PdfPageRenderOptions_put_DestinationHeight,
	(PVOID) PdfPageRenderOptions_get_BackgroundColor,
	(PVOID) PdfPageRenderOptions_put_BackgroundColor,
	(PVOID) PdfPageRenderOptions_get_IsIgnoringHighContrast,
	(PVOID) PdfPageRenderOptions_put_IsIgnoringHighContrast,
	(PVOID) PdfPageRenderOptions_get_BitmapEncoderId,
	(PVOID) PdfPageRenderOptions_put_BitmapEncoderId
};

STATIC HRESULT STDMETHODCALLTYPE PdfPageRenderOptionsFactory_ActivateInstance(
	IN	PVOID			This,
	OUT	IInspectable	**Instance)
{
	PPDF_PAGE_RENDER_OPTIONS Options;
	HRESULT Result;

	if (!Instance) {
		return E_POINTER;
	}

	*Instance = NULL;

	Result = PdfCreateObject(
		sizeof(PDF_PAGE_RENDER_OPTIONS),
		&PdfPageRenderOptionsClass,
		PdfPageRenderOptionsVtbl,
		NULL,
		(PPVOID) &Options);

	if (FAILED(Result)) {
		return Result;
	}

	Options->BackgroundColor.A = 255;
	Options->BackgroundColor.R = 255;
	Options->BackgroundColor.G = 255;
	Options->BackgroundColor.B = 255;
	Options->BitmapEncoderId = PngEncoderId;

	*Instance = (IInspectable *) Options;
	return S_OK;
}

STATIC CONST PDF_OBJECT_CLASS PdfPageRenderOptionsFactoryClass = {
	&IID_IActivationFactory,
	NULL,
	NULL,
	L"Windows.Data.Pdf.PdfPageRenderOptions",
	NULL
};

STATIC CONST PVOID PdfPageRenderOptionsFactoryVtbl[] = {
	PRIMARY_INSPECTABLE,
	(PVOID) PdfPageRenderOptionsFactory_ActivateInstance
};

// The initial reference is never released.
PDF_OBJECT PdfPageRenderOptionsFactory = {
	PdfPageRenderOptionsFactoryVtbl,
	NULL,
	&PdfPageRenderOptionsFactoryClass,
	1,
	NULL
};
