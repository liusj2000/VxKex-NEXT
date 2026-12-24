///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     render.c
//
// Abstract:
//
//     Draws PDF pages. Implements PdfCreateRenderer and the IPdfRendererNative
//     interface.
//
//     A page is drawn to a bitmap by PDFium, and the bitmap is then drawn with
//     Direct2D or encoded with WIC.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxpdfp.h"

// wincodec.h includes intsafe.h, which has its own versions of these.
#undef LODWORD
#undef HIDWORD
#include <wincodec.h>
#include <math.h>

// The compiler references this symbol if floating point numbers are used. It
// is normally defined by the startup code of the C runtime library.
INT _fltused;

// The resolution is reduced if a page would need more pixels than this.
// 34.8 million pixels are an A4 page at 600 DPI.
#ifdef KEX_ARCH_X64
#  define MAX_PAGE_PIXELS	(64.0 * 1024 * 1024)
#  define MAX_TILE_BYTES	(256 * 1024 * 1024)
#else
#  define MAX_PAGE_PIXELS	(32.0 * 1024 * 1024)
#  define MAX_TILE_BYTES	(64 * 1024 * 1024)
#endif

// Resolution for command lists, which don't have a resolution of their own.
#define COMMAND_LIST_DPI	300.0

// Largest size of a whole page in pixels, of which only a part may be drawn.
#define MAX_PAGE_EXTENT		(256.0 * 1024 * 1024)

typedef struct _PDF_RENDERER {
	PDF_OBJECT		Object;
	IDXGIDevice		*Device;
	ID2D1Factory	*Factory;
	SRWLOCK			Lock;		// protects Factory
} TYPEDEF_TYPE_NAME(PDF_RENDERER);

// Describes which part of a page is drawn, and the size of the result.
typedef struct _PDF_VIEW {
	RtRect	Source;				// DIP
	FLOAT	Width;				// in units of the destination
	FLOAT	Height;
} TYPEDEF_TYPE_NAME(PDF_VIEW);

// The same in pixels.
typedef struct _PDF_PIXEL_VIEW {
	INT		PageWidth;			// size of the whole page
	INT		PageHeight;
	INT		X;					// position of the visible part in the page
	INT		Y;
	ULONG	Width;				// size of the visible part
	ULONG	Height;
} TYPEDEF_TYPE_NAME(PDF_PIXEL_VIEW);

// The Windows 7 SDK doesn't have the interfaces of Direct2D 1.1. We only need
// two methods of ID2D1DeviceContext.
typedef struct _KX_DEVICE_CONTEXT KX_DEVICE_CONTEXT;

typedef struct _KX_DEVICE_CONTEXT_VTBL {
	ID2D1RenderTargetVtbl	Base;
	PVOID					Unused1[18];	// CreateBitmap ... SetTarget
	VOID					(STDMETHODCALLTYPE *GetTarget)(KX_DEVICE_CONTEXT *, IUnknown **);
	PVOID					Unused2[5];		// SetRenderingControls ... SetUnitMode
	ULONG					(STDMETHODCALLTYPE *GetUnitMode)(KX_DEVICE_CONTEXT *);
} KX_DEVICE_CONTEXT_VTBL;

struct _KX_DEVICE_CONTEXT {
	CONST KX_DEVICE_CONTEXT_VTBL	*lpVtbl;
};

#define UNIT_MODE_PIXELS 1

///////////////////////////////////////////////////////////////////////////////
//
// Drawing with PDFium
//

STATIC VOID PremultiplyAlpha(
	IN OUT	PULONG	Pixels,
	IN		SIZE_T	Count)
{
	SIZE_T Index;

	for (Index = 0; Index < Count; ++Index) {
		ULONG Pixel;
		ULONG Alpha;

		Pixel = Pixels[Index];
		Alpha = Pixel >> 24;

		if (Alpha == 0) {
			Pixels[Index] = 0;
		} else if (Alpha != 255) {
			Pixels[Index] =
				(Alpha << 24) |
				((((Pixel >> 16) & 0xFF) * Alpha + 127) / 255) << 16 |
				((((Pixel >> 8) & 0xFF) * Alpha + 127) / 255) << 8 |
				(((Pixel & 0xFF) * Alpha + 127) / 255);
		}
	}
}

//
// Draw a part of a page. X and Y are the position of the bitmap in the page.
// The bitmap is top-down, its format is B8G8R8A8 with straight alpha.
//
STATIC HRESULT DrawPagePixels(
	IN	PPDF_PAGE			Page,
	IN	PPDF_PIXEL_VIEW		View,
	IN	INT					X,
	IN	INT					Y,
	IN	ULONG				Width,
	IN	ULONG				Height,
	IN	ULONG				BackgroundArgb,
	OUT	PULONG				Pixels)
{
	PVOID Bitmap;

	PdfLock();

	if (!Page->Core) {
		PdfUnlock();
		return RO_E_CLOSED;
	}

	Bitmap = Pdfium.FPDFBitmap_CreateEx(
		(INT) Width,
		(INT) Height,
		FPDFBitmap_BGRA,
		Pixels,
		(INT) Width * sizeof(ULONG));

	if (!Bitmap) {
		PdfUnlock();
		return E_OUTOFMEMORY;
	}

	Pdfium.FPDFBitmap_FillRect(Bitmap, 0, 0, (INT) Width, (INT) Height, BackgroundArgb);

	Pdfium.FPDF_RenderPageBitmap(
		Bitmap, Page->Page, -X, -Y, View->PageWidth, View->PageHeight, 0, FPDF_ANNOT);

	if (Page->Core->Form) {
		Pdfium.FPDF_FFLDraw(
			Page->Core->Form, Bitmap, Page->Page,
			-X, -Y, View->PageWidth, View->PageHeight, 0, FPDF_ANNOT);
	}

	Pdfium.FPDFBitmap_Destroy(Bitmap);
	PdfUnlock();
	return S_OK;
}

//
// Fill in the defaults for the source rectangle and the destination size.
//
STATIC HRESULT CreateView(
	IN	PPDF_PAGE	Page,
	IN	RtRect		*SourceRect,
	IN	ULONG		DestinationWidth,
	IN	ULONG		DestinationHeight,
	OUT	PPDF_VIEW	View)
{
	if (SourceRect->X == 0.0f && SourceRect->Y == 0.0f &&
		SourceRect->Width == 0.0f && SourceRect->Height == 0.0f) {

		View->Source.X = 0.0f;
		View->Source.Y = 0.0f;
		View->Source.Width = Page->Width;
		View->Source.Height = Page->Height;
	} else if (SourceRect->Width > 0.0f && SourceRect->Height > 0.0f) {
		View->Source = *SourceRect;
	} else {
		return E_INVALIDARG;
	}

	View->Width = (FLOAT) DestinationWidth;
	View->Height = (FLOAT) DestinationHeight;

	if (DestinationWidth == 0 && DestinationHeight == 0) {
		View->Width = View->Source.Width;
		View->Height = View->Source.Height;
	} else if (DestinationWidth == 0) {
		View->Width = View->Height * View->Source.Width / View->Source.Height;
	} else if (DestinationHeight == 0) {
		View->Height = View->Width * View->Source.Height / View->Source.Width;
	}

	return S_OK;
}

STATIC HRESULT CreatePixelView(
	IN	PPDF_PAGE		Page,
	IN	PPDF_VIEW		View,
	IN	DOUBLE			PixelsPerUnit,
	OUT	PPDF_PIXEL_VIEW	PixelView)
{
	DOUBLE Width;
	DOUBLE Height;
	DOUBLE ScaleX;
	DOUBLE ScaleY;

	// The small number compensates for rounding errors, for example if the
	// width is 100.00001 pixels.
	Width = ceil(View->Width * PixelsPerUnit - 0.001);
	Height = ceil(View->Height * PixelsPerUnit - 0.001);
	Width = max(Width, 1.0);
	Height = max(Height, 1.0);

	ScaleX = Width / View->Source.Width;
	ScaleY = Height / View->Source.Height;

	// Written in such a way that NaN is rejected.
	if (!(Page->Width * ScaleX <= MAX_PAGE_EXTENT) ||
		!(Page->Height * ScaleY <= MAX_PAGE_EXTENT) ||
		!(fabs(View->Source.X * ScaleX) <= MAX_PAGE_EXTENT) ||
		!(fabs(View->Source.Y * ScaleY) <= MAX_PAGE_EXTENT) ||
		!(Width <= MAX_PAGE_EXTENT) ||
		!(Height <= MAX_PAGE_EXTENT)) {

		return E_INVALIDARG;
	}

	PixelView->Width = (ULONG) Width;
	PixelView->Height = (ULONG) Height;
	PixelView->PageWidth = max(1, (INT) floor(Page->Width * ScaleX + 0.5));
	PixelView->PageHeight = max(1, (INT) floor(Page->Height * ScaleY + 0.5));
	PixelView->X = (INT) floor(View->Source.X * ScaleX + 0.5);
	PixelView->Y = (INT) floor(View->Source.Y * ScaleY + 0.5);
	return S_OK;
}

//
// Draw a page at a small size. This makes PDFium load everything it needs.
//
HRESULT PdfRenderPagePreview(
	IN	PPDF_PAGE	Page)
{
	STATIC CONST ULONG PreviewSize = 64;
	PDF_PIXEL_VIEW View;
	HRESULT Result;
	PULONG Pixels;

	Pixels = SafeAlloc(ULONG, PreviewSize * PreviewSize);
	if (!Pixels) {
		return E_OUTOFMEMORY;
	}

	View.X = 0;
	View.Y = 0;
	View.PageWidth = PreviewSize;
	View.PageHeight = PreviewSize;
	View.Width = PreviewSize;
	View.Height = PreviewSize;

	Result = DrawPagePixels(Page, &View, 0, 0, PreviewSize, PreviewSize, 0xFFFFFFFF, Pixels);
	SafeFree(Pixels);
	return Result;
}

///////////////////////////////////////////////////////////////////////////////
//
// Drawing with Direct2D
//

STATIC HRESULT DrawPageToRenderTarget(
	IN	ID2D1RenderTarget	*RenderTarget,
	IN	PPDF_PAGE			Page,
	IN	PPDF_RENDER_PARAMS	Params OPTIONAL,
	IN	DOUBLE				PixelsPerUnit,
	IN	FLOAT				OffsetX,
	IN	FLOAT				OffsetY)
{
	CONST ID2D1RenderTargetVtbl *Vtbl;
	PDF_VIEW View;
	PDF_PIXEL_VIEW PixelView;
	RtRect SourceRect;
	D2D1_BITMAP_PROPERTIES BitmapProperties;
	D2D1_ANTIALIAS_MODE OldAntialiasMode;
	HRESULT Result;
	PULONG Pixels;
	DOUBLE PixelCount;
	ULONG BackgroundArgb;
	ULONG MaximumExtent;
	ULONG TileWidth;
	ULONG TileHeight;
	ULONG X;
	ULONG Y;
	BOOLEAN SeveralTiles;

	Vtbl = RenderTarget->lpVtbl;
	RtlZeroMemory(&SourceRect, sizeof(SourceRect));
	BackgroundArgb = 0xFFFFFFFF;

	if (Params) {
		CONST FLOAT *Color;
		ULONG Components[4];
		ULONG Index;

		SourceRect.X = Params->SourceRect.left;
		SourceRect.Y = Params->SourceRect.top;
		SourceRect.Width = Params->SourceRect.right - Params->SourceRect.left;
		SourceRect.Height = Params->SourceRect.bottom - Params->SourceRect.top;

		// red, green, blue, alpha
		Color = (CONST FLOAT *) &Params->BackgroundColor;

		for (Index = 0; Index < ARRAYSIZE(Components); ++Index) {
			if (Color[Index] >= 1.0f) {
				Components[Index] = 255;
			} else if (Color[Index] > 0.0f) {
				Components[Index] = (ULONG) (Color[Index] * 255.0f + 0.5f);
			} else {
				Components[Index] = 0;
			}
		}

		BackgroundArgb =
			(Components[3] << 24) | (Components[0] << 16) |
			(Components[1] << 8) | Components[2];
	}

	Result = CreateView(
		Page,
		&SourceRect,
		Params ? Params->DestinationWidth : 0,
		Params ? Params->DestinationHeight : 0,
		&View);

	if (FAILED(Result)) {
		return Result;
	}

	PixelCount = (DOUBLE) View.Width * View.Height * PixelsPerUnit * PixelsPerUnit;

	if (PixelCount > MAX_PAGE_PIXELS) {
		PixelsPerUnit *= sqrt(MAX_PAGE_PIXELS / PixelCount);
	}

	Result = CreatePixelView(Page, &View, PixelsPerUnit, &PixelView);
	if (FAILED(Result)) {
		return Result;
	}

	//
	// The size of a bitmap is limited by Direct2D and by the amount of
	// contiguous memory that we're likely to get. Use several if necessary.
	//

	MaximumExtent = Vtbl->GetMaximumBitmapSize(RenderTarget);
	MaximumExtent = min(MaximumExtent, 16384);
	MaximumExtent = max(MaximumExtent, 1);

	TileWidth = min(PixelView.Width, MaximumExtent);
	TileHeight = min(PixelView.Height, MaximumExtent);
	TileHeight = min(TileHeight, MAX_TILE_BYTES / (TileWidth * sizeof(ULONG)));

	Pixels = (PULONG) VirtualAlloc(
		NULL,
		(SIZE_T) TileWidth * TileHeight * sizeof(ULONG),
		MEM_RESERVE | MEM_COMMIT,
		PAGE_READWRITE);

	if (!Pixels) {
		return E_OUTOFMEMORY;
	}

	RtlZeroMemory(&BitmapProperties, sizeof(BitmapProperties));
	BitmapProperties.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
	BitmapProperties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
	BitmapProperties.dpiX = 96.0f;
	BitmapProperties.dpiY = 96.0f;

	// Smooth edges would be visible as thin lines between the bitmaps.
	SeveralTiles = (TileWidth < PixelView.Width || TileHeight < PixelView.Height);
	OldAntialiasMode = D2D1_ANTIALIAS_MODE_PER_PRIMITIVE;

	if (SeveralTiles) {
		OldAntialiasMode = Vtbl->GetAntialiasMode(RenderTarget);
		Vtbl->SetAntialiasMode(RenderTarget, D2D1_ANTIALIAS_MODE_ALIASED);
	}

	for (Y = 0; Y < PixelView.Height && SUCCEEDED(Result); Y += TileHeight) {
		for (X = 0; X < PixelView.Width && SUCCEEDED(Result); X += TileWidth) {
			ID2D1Bitmap *Bitmap;
			D2D1_SIZE_U Size;
			D2D1_RECT_F Destination;

			Size.width = min(TileWidth, PixelView.Width - X);
			Size.height = min(TileHeight, PixelView.Height - Y);

			Result = DrawPagePixels(
				Page,
				&PixelView,
				PixelView.X + (INT) X,
				PixelView.Y + (INT) Y,
				Size.width,
				Size.height,
				BackgroundArgb,
				Pixels);

			if (FAILED(Result)) {
				break;
			}

			if ((BackgroundArgb >> 24) != 255) {
				PremultiplyAlpha(Pixels, (SIZE_T) Size.width * Size.height);
			}

			Result = Vtbl->CreateBitmap(
				RenderTarget,
				Size,
				Pixels,
				Size.width * sizeof(ULONG),
				&BitmapProperties,
				&Bitmap);

			if (FAILED(Result)) {
				break;
			}

			Destination.left	= OffsetX + (FLOAT) ((DOUBLE) View.Width * X / PixelView.Width);
			Destination.top		= OffsetY + (FLOAT) ((DOUBLE) View.Height * Y / PixelView.Height);
			Destination.right	= OffsetX + (FLOAT) ((DOUBLE) View.Width * (X + Size.width) / PixelView.Width);
			Destination.bottom	= OffsetY + (FLOAT) ((DOUBLE) View.Height * (Y + Size.height) / PixelView.Height);

			Vtbl->DrawBitmap(
				RenderTarget,
				Bitmap,
				&Destination,
				1.0f,
				D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
				NULL);

			Bitmap->lpVtbl->Base.Base.Release((IUnknown *) Bitmap);
		}
	}

	if (SeveralTiles) {
		Vtbl->SetAntialiasMode(RenderTarget, OldAntialiasMode);
	}

	VirtualFree(Pixels, 0, MEM_RELEASE);
	return Result;
}

//
// Find out how many pixels a unit of the current coordinate system should have.
//
STATIC DOUBLE GetDeviceContextScale(
	IN	KX_DEVICE_CONTEXT	*DeviceContext)
{
	ID2D1RenderTarget *RenderTarget;
	D2D1_MATRIX_3X2_F Transform;
	IUnknown *Target;
	IUnknown *CommandList;
	DOUBLE ScaleX;
	DOUBLE ScaleY;
	DOUBLE Scale;
	FLOAT DpiX;
	FLOAT DpiY;

	RenderTarget = (ID2D1RenderTarget *) DeviceContext;
	DeviceContext->lpVtbl->Base.GetTransform(RenderTarget, &Transform);

	ScaleX = sqrt((DOUBLE) Transform._11 * Transform._11 + (DOUBLE) Transform._12 * Transform._12);
	ScaleY = sqrt((DOUBLE) Transform._21 * Transform._21 + (DOUBLE) Transform._22 * Transform._22);
	Scale = max(ScaleX, ScaleY);

	Target = NULL;
	CommandList = NULL;
	DeviceContext->lpVtbl->GetTarget(DeviceContext, &Target);

	if (Target) {
		Target->lpVtbl->QueryInterface(Target, &IID_KxID2D1CommandList, (PPVOID) &CommandList);
		Target->lpVtbl->Release(Target);
	}

	if (CommandList) {
		CommandList->lpVtbl->Release(CommandList);

		//
		// Command lists are used for printing, among other things. Programs
		// which want a certain resolution ask for a page of that many pixels
		// and scale it down, so use at least one pixel per unit.
		//

		return max(Scale * COMMAND_LIST_DPI / 96.0, 1.0);
	}

	if (DeviceContext->lpVtbl->GetUnitMode(DeviceContext) != UNIT_MODE_PIXELS) {
		DeviceContext->lpVtbl->Base.GetDpi(RenderTarget, &DpiX, &DpiY);
		Scale *= max(DpiX, DpiY) / 96.0;
	}

	return max(Scale, 0.01);
}

///////////////////////////////////////////////////////////////////////////////
//
// IPdfRendererNative
//

STATIC HRESULT GetPageObject(
	IN	IUnknown	*Page OPTIONAL,
	OUT	PPDF_PAGE	*PageObject)
{
	*PageObject = NULL;

	if (!Page ||
		FAILED(Page->lpVtbl->QueryInterface(Page, &IID_KxPdfPage, (PPVOID) PageObject))) {

		return E_INVALIDARG;
	}

	return S_OK;
}

STATIC HRESULT STDMETHODCALLTYPE PdfRenderer_RenderPageToDeviceContext(
	IN	PPDF_RENDERER		This,
	IN	IUnknown			*Page,
	IN	IUnknown			*D2DDeviceContext,
	IN	PPDF_RENDER_PARAMS	Params OPTIONAL)
{
	KX_DEVICE_CONTEXT *DeviceContext;
	PPDF_PAGE PageObject;
	HRESULT Result;

	if (!D2DDeviceContext) {
		return E_INVALIDARG;
	}

	Result = GetPageObject(Page, &PageObject);
	if (FAILED(Result)) {
		return Result;
	}

	Result = D2DDeviceContext->lpVtbl->QueryInterface(
		D2DDeviceContext,
		&IID_KxID2D1DeviceContext,
		(PPVOID) &DeviceContext);

	if (SUCCEEDED(Result)) {
		Result = DrawPageToRenderTarget(
			(ID2D1RenderTarget *) DeviceContext,
			PageObject,
			Params,
			GetDeviceContextScale(DeviceContext),
			0.0f,
			0.0f);

		D2DDeviceContext->lpVtbl->Release(D2DDeviceContext);
	}

	PdfRelease(PageObject);
	return Result;
}

STATIC HRESULT GetD2DFactory(
	IN	PPDF_RENDERER	Renderer,
	OUT	ID2D1Factory	**Factory)
{
	HRESULT Result;

	Result = S_OK;
	AcquireSRWLockExclusive(&Renderer->Lock);

	if (!Renderer->Factory) {
		Result = D2D1CreateFactory(
			D2D1_FACTORY_TYPE_MULTI_THREADED,
			&IID_ID2D1Factory,
			NULL,
			(PPVOID) &Renderer->Factory);
	}

	*Factory = Renderer->Factory;
	ReleaseSRWLockExclusive(&Renderer->Lock);
	return Result;
}

//
// Offset is the position of the page on the surface, in pixels.
//
STATIC HRESULT STDMETHODCALLTYPE PdfRenderer_RenderPageToSurface(
	IN	PPDF_RENDERER		This,
	IN	IUnknown			*Page,
	IN	IDXGISurface		*Surface,
	IN	POINT				Offset,
	IN	PPDF_RENDER_PARAMS	Params OPTIONAL)
{
	ID2D1Factory *Factory;
	ID2D1RenderTarget *RenderTarget;
	D2D1_RENDER_TARGET_PROPERTIES Properties;
	DXGI_SURFACE_DESC SurfaceDesc;
	PPDF_PAGE PageObject;
	HRESULT Result;
	HRESULT EndDrawResult;

	if (!Surface) {
		return E_INVALIDARG;
	}

	Result = GetPageObject(Page, &PageObject);
	if (FAILED(Result)) {
		return Result;
	}

	Result = GetD2DFactory(This, &Factory);

	if (SUCCEEDED(Result)) {
		Result = Surface->lpVtbl->GetDesc(Surface, &SurfaceDesc);
	}

	if (FAILED(Result)) {
		PdfRelease(PageObject);
		return Result;
	}

	RtlZeroMemory(&Properties, sizeof(Properties));
	Properties.type = D2D1_RENDER_TARGET_TYPE_DEFAULT;
	Properties.pixelFormat.format = SurfaceDesc.Format;
	Properties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
	Properties.dpiX = 96.0f;
	Properties.dpiY = 96.0f;

	if (SurfaceDesc.Format == DXGI_FORMAT_B8G8R8X8_UNORM) {
		Properties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_IGNORE;
	}

	Result = Factory->lpVtbl->CreateDxgiSurfaceRenderTarget(
		Factory,
		Surface,
		&Properties,
		&RenderTarget);

	if (SUCCEEDED(Result)) {
		RenderTarget->lpVtbl->BeginDraw(RenderTarget);

		Result = DrawPageToRenderTarget(
			RenderTarget,
			PageObject,
			Params,
			1.0,
			(FLOAT) Offset.x,
			(FLOAT) Offset.y);

		EndDrawResult = RenderTarget->lpVtbl->EndDraw(RenderTarget, NULL, NULL);

		if (SUCCEEDED(Result)) {
			Result = EndDrawResult;
		}

		RenderTarget->lpVtbl->Base.Base.Release((IUnknown *) RenderTarget);
	}

	PdfRelease(PageObject);
	return Result;
}

STATIC VOID DestroyRenderer(
	IN	PVOID	Object)
{
	PPDF_RENDERER Renderer;

	Renderer = (PPDF_RENDERER) Object;

	if (Renderer->Factory) {
		Renderer->Factory->lpVtbl->Base.Release((IUnknown *) Renderer->Factory);
	}

	if (Renderer->Device) {
		Renderer->Device->lpVtbl->Release(Renderer->Device);
	}
}

STATIC CONST PDF_OBJECT_CLASS PdfRendererClass = {
	&IID_IPdfRendererNative,
	NULL,
	NULL,
	NULL,
	DestroyRenderer
};

STATIC CONST PVOID PdfRendererVtbl[] = {
	PRIMARY_UNKNOWN,
	(PVOID) PdfRenderer_RenderPageToSurface,
	(PVOID) PdfRenderer_RenderPageToDeviceContext
};

KXPDFAPI HRESULT WINAPI PdfCreateRenderer(
	IN	IDXGIDevice			*Device,
	OUT	IPdfRendererNative	**RendererOut)
{
	PPDF_RENDERER Renderer;
	IDXGIDevice *DxgiDevice;
	HRESULT Result;

	if (!RendererOut) {
		return E_INVALIDARG;
	}

	*RendererOut = NULL;

	if (!Device) {
		return E_INVALIDARG;
	}

	Result = PdfPinModule();
	if (FAILED(Result)) {
		return Result;
	}

	Result = Device->lpVtbl->QueryInterface(Device, &IID_IDXGIDevice, (PPVOID) &DxgiDevice);
	if (FAILED(Result)) {
		return Result;
	}

	// Without the engine nothing can be drawn, so report that problem now.
	Result = PdfInitializeEngine();

	if (SUCCEEDED(Result)) {
		Result = PdfCreateObject(
			sizeof(PDF_RENDERER),
			&PdfRendererClass,
			PdfRendererVtbl,
			NULL,
			(PPVOID) &Renderer);
	}

	if (FAILED(Result)) {
		DxgiDevice->lpVtbl->Release(DxgiDevice);
		return Result;
	}

	InitializeSRWLock(&Renderer->Lock);
	Renderer->Device = DxgiDevice;
	*RendererOut = (IPdfRendererNative *) Renderer;
	return S_OK;
}

///////////////////////////////////////////////////////////////////////////////
//
// Encoding with WIC
//

#define RELEASE_INTERFACE(Interface) \
	do { \
		if (Interface) { \
			(Interface)->lpVtbl->Release(Interface); \
			(Interface) = NULL; \
		} \
	} while (0)

STATIC HRESULT EncodePixels(
	IN	PULONG		Pixels,
	IN	ULONG		Width,
	IN	ULONG		Height,
	IN	CONST GUID	*EncoderId,
	OUT	IStream		**Output)
{
	IWICImagingFactory *Factory = NULL;
	IWICBitmap *Bitmap = NULL;
	IWICBitmapEncoder *Encoder = NULL;
	IWICBitmapFrameEncode *Frame = NULL;
	IWICFormatConverter *Converter = NULL;
	IWICPalette *Palette = NULL;
	IPropertyBag2 *Properties = NULL;
	IStream *Stream = NULL;
	WICPixelFormatGUID Format;
	HRESULT Result;

	*Output = NULL;

	Result = CoCreateInstance(
		&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
		&IID_IWICImagingFactory, (PPVOID) &Factory);
	if (FAILED(Result)) goto Exit;

	Result = Factory->lpVtbl->CreateBitmapFromMemory(
		Factory, Width, Height, &GUID_WICPixelFormat32bppBGRA,
		Width * sizeof(ULONG), Width * Height * sizeof(ULONG), (PBYTE) Pixels, &Bitmap);
	if (FAILED(Result)) goto Exit;

	Result = CoCreateInstance(
		EncoderId, NULL, CLSCTX_INPROC_SERVER,
		&IID_IWICBitmapEncoder, (PPVOID) &Encoder);
	if (FAILED(Result)) goto Exit;

	Result = CreateStreamOnHGlobal(NULL, TRUE, &Stream);
	if (FAILED(Result)) goto Exit;

	Result = Encoder->lpVtbl->Initialize(Encoder, Stream, WICBitmapEncoderNoCache);
	if (FAILED(Result)) goto Exit;

	Result = Encoder->lpVtbl->CreateNewFrame(Encoder, &Frame, &Properties);
	if (FAILED(Result)) goto Exit;

	Result = Frame->lpVtbl->Initialize(Frame, Properties);
	if (FAILED(Result)) goto Exit;

	Result = Frame->lpVtbl->SetSize(Frame, Width, Height);
	if (FAILED(Result)) goto Exit;

	Result = Frame->lpVtbl->SetResolution(Frame, 96.0, 96.0);
	if (FAILED(Result)) goto Exit;

	// The encoder replaces the format with one that it supports.
	Format = GUID_WICPixelFormat32bppBGRA;
	Result = Frame->lpVtbl->SetPixelFormat(Frame, &Format);
	if (FAILED(Result)) goto Exit;

	if (IsEqualGUID(&Format, &GUID_WICPixelFormat32bppBGRA)) {
		Result = Frame->lpVtbl->WriteSource(Frame, (IWICBitmapSource *) Bitmap, NULL);
	} else {
		if (IsEqualGUID(&Format, &GUID_WICPixelFormat8bppIndexed)) {
			Result = Factory->lpVtbl->CreatePalette(Factory, &Palette);
			if (FAILED(Result)) goto Exit;

			Result = Palette->lpVtbl->InitializeFromBitmap(
				Palette, (IWICBitmapSource *) Bitmap, 256, FALSE);
			if (FAILED(Result)) goto Exit;

			Result = Frame->lpVtbl->SetPalette(Frame, Palette);
			if (FAILED(Result)) goto Exit;
		}

		Result = Factory->lpVtbl->CreateFormatConverter(Factory, &Converter);
		if (FAILED(Result)) goto Exit;

		Result = Converter->lpVtbl->Initialize(
			Converter, (IWICBitmapSource *) Bitmap, &Format, WICBitmapDitherTypeNone,
			Palette, 0.0, WICBitmapPaletteTypeCustom);
		if (FAILED(Result)) goto Exit;

		Result = Frame->lpVtbl->WriteSource(Frame, (IWICBitmapSource *) Converter, NULL);
	}

	if (FAILED(Result)) goto Exit;

	Result = Frame->lpVtbl->Commit(Frame);
	if (FAILED(Result)) goto Exit;

	Result = Encoder->lpVtbl->Commit(Encoder);
	if (FAILED(Result)) goto Exit;

	*Output = Stream;
	Stream = NULL;

Exit:
	RELEASE_INTERFACE(Converter);
	RELEASE_INTERFACE(Palette);
	RELEASE_INTERFACE(Properties);
	RELEASE_INTERFACE(Frame);
	RELEASE_INTERFACE(Encoder);
	RELEASE_INTERFACE(Bitmap);
	RELEASE_INTERFACE(Factory);
	RELEASE_INTERFACE(Stream);
	return Result;
}

HRESULT PdfRenderPageToStream(
	IN	PPDF_PAGE				Page,
	IN	IRandomAccessStream		*Stream,
	IN	PPDF_RENDER_OPTIONS		Options)
{
	PDF_VIEW View;
	PDF_PIXEL_VIEW PixelView;
	IStream *Encoded;
	STATSTG Statistics;
	HGLOBAL Memory;
	PVOID Data;
	PULONG Pixels;
	HRESULT Result;

	Result = CreateView(
		Page,
		&Options->SourceRect,
		Options->DestinationWidth,
		Options->DestinationHeight,
		&View);

	if (FAILED(Result)) {
		return Result;
	}

	Result = CreatePixelView(Page, &View, 1.0, &PixelView);
	if (FAILED(Result)) {
		return Result;
	}

	if ((ULONGLONG) PixelView.Width * PixelView.Height > MAXLONG / sizeof(ULONG)) {
		return E_OUTOFMEMORY;
	}

	Pixels = (PULONG) VirtualAlloc(
		NULL,
		(SIZE_T) PixelView.Width * PixelView.Height * sizeof(ULONG),
		MEM_RESERVE | MEM_COMMIT,
		PAGE_READWRITE);

	if (!Pixels) {
		return E_OUTOFMEMORY;
	}

	Result = DrawPagePixels(
		Page,
		&PixelView,
		PixelView.X,
		PixelView.Y,
		PixelView.Width,
		PixelView.Height,
		Options->BackgroundArgb,
		Pixels);

	Encoded = NULL;

	if (SUCCEEDED(Result)) {
		Result = EncodePixels(
			Pixels,
			PixelView.Width,
			PixelView.Height,
			&Options->BitmapEncoderId,
			&Encoded);
	}

	VirtualFree(Pixels, 0, MEM_RELEASE);

	if (FAILED(Result)) {
		return Result;
	}

	Result = Encoded->lpVtbl->Stat(Encoded, &Statistics, STATFLAG_NONAME);

	if (SUCCEEDED(Result)) {
		Result = GetHGlobalFromStream(Encoded, &Memory);
	}

	if (SUCCEEDED(Result)) {
		Data = GlobalLock(Memory);

		if (Data) {
			Result = PdfReplaceStreamContents(Stream, Data, Statistics.cbSize.LowPart);
			GlobalUnlock(Memory);
		} else {
			Result = E_OUTOFMEMORY;
		}
	}

	Encoded->lpVtbl->Release(Encoded);
	return Result;
}
