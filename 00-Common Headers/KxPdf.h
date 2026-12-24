#pragma once

#include <KexComm.h>
#include <KxCom.h>
#include <dxgi.h>
#include <d2d1.h>

#ifndef KXPDFAPI
#  define KXPDFAPI
#endif

//
// Interfaces of the Windows.Data.Pdf namespace.
//

// {433A0B5F-C007-4788-90F2-08143D922599}
DEFINE_GUID(IID_IPdfDocumentStatics, 0x433A0B5F, 0xC007, 0x4788, 0x90, 0xF2, 0x08, 0x14, 0x3D, 0x92, 0x25, 0x99);

// {AC7EBEDD-80FA-4089-846E-81B77FF5A86C}
DEFINE_GUID(IID_IPdfDocument, 0xAC7EBEDD, 0x80FA, 0x4089, 0x84, 0x6E, 0x81, 0xB7, 0x7F, 0xF5, 0xA8, 0x6C);

// {9DB4B0C8-5320-4CFC-AD76-493FDAD0E594}
DEFINE_GUID(IID_IPdfPage, 0x9DB4B0C8, 0x5320, 0x4CFC, 0xAD, 0x76, 0x49, 0x3F, 0xDA, 0xD0, 0xE5, 0x94);

// {22170471-313E-44E8-835D-63A3E7624A10}
DEFINE_GUID(IID_IPdfPageDimensions, 0x22170471, 0x313E, 0x44E8, 0x83, 0x5D, 0x63, 0xA3, 0xE7, 0x62, 0x4A, 0x10);

// {3C98056F-B7CF-4C29-9A04-52D90267F425}
DEFINE_GUID(IID_IPdfPageRenderOptions, 0x3C98056F, 0xB7CF, 0x4C29, 0x9A, 0x04, 0x52, 0xD9, 0x02, 0x67, 0xF4, 0x25);

// {7D9DCD91-D277-4947-8527-07A0DAEDA94A}
DEFINE_GUID(IID_IPdfRendererNative, 0x7D9DCD91, 0xD277, 0x4947, 0x85, 0x27, 0x07, 0xA0, 0xDA, 0xED, 0xA9, 0x4A);

// IAsyncOperation<PdfDocument>
// {D6B166EC-099A-5EE2-AD2E-F4C88614AABB}
DEFINE_GUID(IID_IAsyncOperation_PdfDocument, 0xD6B166EC, 0x099A, 0x5EE2, 0xAD, 0x2E, 0xF4, 0xC8, 0x86, 0x14, 0xAA, 0xBB);

// Windows.Storage.IStorageItem
// {4207A996-CA2F-42F7-BDE8-8B10457A7F30}
DEFINE_GUID(IID_IStorageItem, 0x4207A996, 0xCA2F, 0x42F7, 0xBD, 0xE8, 0x8B, 0x10, 0x45, 0x7A, 0x7F, 0x30);

typedef struct _RtSize {
	FLOAT	Width;
	FLOAT	Height;
} RtSize;

typedef struct _RtRect {
	FLOAT	X;
	FLOAT	Y;
	FLOAT	Width;
	FLOAT	Height;
} RtRect;

typedef struct _RtColor {
	BYTE	A;
	BYTE	R;
	BYTE	G;
	BYTE	B;
} RtColor;

KEX_DECLARE_INTERFACE(IPdfDocumentStatics);
KEX_DECLARE_INTERFACE(IPdfDocument);
KEX_DECLARE_INTERFACE(IPdfPage);
KEX_DECLARE_INTERFACE(IPdfPageDimensions);
KEX_DECLARE_INTERFACE(IPdfPageRenderOptions);
KEX_DECLARE_INTERFACE(IPdfRendererNative);
KEX_DECLARE_INTERFACE(IStorageItem);

struct _IPdfDocumentStaticsVtbl {
	KEX_INSPECTABLE_METHODS(IPdfDocumentStatics);
	HRESULT (STDMETHODCALLTYPE *LoadFromFileAsync)(IPdfDocumentStatics *, IInspectable *File, IRtAsyncOperation **);
	HRESULT (STDMETHODCALLTYPE *LoadFromFileWithPasswordAsync)(IPdfDocumentStatics *, IInspectable *File, HSTRING Password, IRtAsyncOperation **);
	HRESULT (STDMETHODCALLTYPE *LoadFromStreamAsync)(IPdfDocumentStatics *, IRandomAccessStream *, IRtAsyncOperation **);
	HRESULT (STDMETHODCALLTYPE *LoadFromStreamWithPasswordAsync)(IPdfDocumentStatics *, IRandomAccessStream *, HSTRING Password, IRtAsyncOperation **);
};

struct _IPdfDocumentVtbl {
	KEX_INSPECTABLE_METHODS(IPdfDocument);
	HRESULT (STDMETHODCALLTYPE *GetPage)(IPdfDocument *, ULONG, IPdfPage **);
	HRESULT (STDMETHODCALLTYPE *get_PageCount)(IPdfDocument *, PULONG);
	HRESULT (STDMETHODCALLTYPE *get_IsPasswordProtected)(IPdfDocument *, PBOOLEAN);
};

struct _IPdfPageVtbl {
	KEX_INSPECTABLE_METHODS(IPdfPage);
	HRESULT (STDMETHODCALLTYPE *RenderToStreamAsync)(IPdfPage *, IRandomAccessStream *, IRtAsyncAction **);
	HRESULT (STDMETHODCALLTYPE *RenderWithOptionsToStreamAsync)(IPdfPage *, IRandomAccessStream *, IPdfPageRenderOptions *, IRtAsyncAction **);
	HRESULT (STDMETHODCALLTYPE *PreparePageAsync)(IPdfPage *, IRtAsyncAction **);
	HRESULT (STDMETHODCALLTYPE *get_Index)(IPdfPage *, PULONG);
	HRESULT (STDMETHODCALLTYPE *get_Size)(IPdfPage *, RtSize *);
	HRESULT (STDMETHODCALLTYPE *get_Dimensions)(IPdfPage *, IPdfPageDimensions **);
	HRESULT (STDMETHODCALLTYPE *get_Rotation)(IPdfPage *, PULONG);
	HRESULT (STDMETHODCALLTYPE *get_PreferredZoom)(IPdfPage *, FLOAT *);
};

struct _IPdfPageDimensionsVtbl {
	KEX_INSPECTABLE_METHODS(IPdfPageDimensions);
	HRESULT (STDMETHODCALLTYPE *get_MediaBox)(IPdfPageDimensions *, RtRect *);
	HRESULT (STDMETHODCALLTYPE *get_CropBox)(IPdfPageDimensions *, RtRect *);
	HRESULT (STDMETHODCALLTYPE *get_BleedBox)(IPdfPageDimensions *, RtRect *);
	HRESULT (STDMETHODCALLTYPE *get_TrimBox)(IPdfPageDimensions *, RtRect *);
	HRESULT (STDMETHODCALLTYPE *get_ArtBox)(IPdfPageDimensions *, RtRect *);
};

struct _IPdfPageRenderOptionsVtbl {
	KEX_INSPECTABLE_METHODS(IPdfPageRenderOptions);
	HRESULT (STDMETHODCALLTYPE *get_SourceRect)(IPdfPageRenderOptions *, RtRect *);
	HRESULT (STDMETHODCALLTYPE *put_SourceRect)(IPdfPageRenderOptions *, RtRect);
	HRESULT (STDMETHODCALLTYPE *get_DestinationWidth)(IPdfPageRenderOptions *, PULONG);
	HRESULT (STDMETHODCALLTYPE *put_DestinationWidth)(IPdfPageRenderOptions *, ULONG);
	HRESULT (STDMETHODCALLTYPE *get_DestinationHeight)(IPdfPageRenderOptions *, PULONG);
	HRESULT (STDMETHODCALLTYPE *put_DestinationHeight)(IPdfPageRenderOptions *, ULONG);
	HRESULT (STDMETHODCALLTYPE *get_BackgroundColor)(IPdfPageRenderOptions *, RtColor *);
	HRESULT (STDMETHODCALLTYPE *put_BackgroundColor)(IPdfPageRenderOptions *, RtColor);
	HRESULT (STDMETHODCALLTYPE *get_IsIgnoringHighContrast)(IPdfPageRenderOptions *, PBOOLEAN);
	HRESULT (STDMETHODCALLTYPE *put_IsIgnoringHighContrast)(IPdfPageRenderOptions *, BOOLEAN);
	HRESULT (STDMETHODCALLTYPE *get_BitmapEncoderId)(IPdfPageRenderOptions *, GUID *);
	HRESULT (STDMETHODCALLTYPE *put_BitmapEncoderId)(IPdfPageRenderOptions *, GUID);
};

// Only the methods up to get_Path are declared.
struct _IStorageItemVtbl {
	KEX_INSPECTABLE_METHODS(IStorageItem);
	PVOID	RenameAsyncOverloadDefaultOptions;
	PVOID	RenameAsync;
	PVOID	DeleteAsyncOverloadDefaultOptions;
	PVOID	DeleteAsync;
	PVOID	GetBasicPropertiesAsync;
	HRESULT (STDMETHODCALLTYPE *get_Name)(IStorageItem *, HSTRING *);
	HRESULT (STDMETHODCALLTYPE *get_Path)(IStorageItem *, HSTRING *);
};

//
// windows.data.pdf.interop.h
//

typedef struct _PDF_RENDER_PARAMS {
	D2D1_RECT_F		SourceRect;
	UINT32			DestinationWidth;
	UINT32			DestinationHeight;
	D2D1_COLOR_F	BackgroundColor;
	BOOLEAN			IgnoreHighContrast;
} TYPEDEF_TYPE_NAME(PDF_RENDER_PARAMS);

struct _IPdfRendererNativeVtbl {
	HRESULT (STDMETHODCALLTYPE *QueryInterface)(IPdfRendererNative *, REFIID, PPVOID);
	ULONG (STDMETHODCALLTYPE *AddRef)(IPdfRendererNative *);
	ULONG (STDMETHODCALLTYPE *Release)(IPdfRendererNative *);
	HRESULT (STDMETHODCALLTYPE *RenderPageToSurface)(IPdfRendererNative *, IUnknown *Page, IDXGISurface *, POINT Offset, PPDF_RENDER_PARAMS);
	HRESULT (STDMETHODCALLTYPE *RenderPageToDeviceContext)(IPdfRendererNative *, IUnknown *Page, IUnknown *D2DDeviceContext, PPDF_RENDER_PARAMS);
};

KXPDFAPI HRESULT WINAPI PdfCreateRenderer(
	IN	IDXGIDevice			*Device,
	OUT	IPdfRendererNative	**Renderer);
