#include "buildcfg.h"
#include "kxdxp.h"

KXDXAPI HRESULT WINAPI MFCreateDXGISurfaceBuffer(
    REFIID				riid,
    IUnknown*			punkSurface,
    UINT				uSubresourceIndex,
    BOOL				fBottomUpWhenLinear,
    IMFMediaBuffer**	ppBuffer)
{
	return E_NOTIMPL;
}

KXDXAPI DWORD WINAPI MFMapDXGIFormatToDX9Format(
	IN	DXGI_FORMAT	dx11)
{
	switch (dx11) {
	case DXGI_FORMAT_R32G32B32A32_FLOAT:
		return D3DFMT_A32B32G32R32F;
	case DXGI_FORMAT_R16G16B16A16_FLOAT:
		return D3DFMT_A16B16G16R16F;
	case DXGI_FORMAT_R16G16B16A16_UNORM:
		return D3DFMT_A16B16G16R16;
	case DXGI_FORMAT_R16G16B16A16_SNORM:
		return D3DFMT_Q16W16V16U16;
	case DXGI_FORMAT_R32G32_FLOAT:
		return D3DFMT_G32R32F;
	case DXGI_FORMAT_R10G10B10A2_UNORM:
		return D3DFMT_A2B10G10R10;
	case DXGI_FORMAT_R8G8B8A8_SNORM:
		return D3DFMT_Q8W8V8U8;
	case DXGI_FORMAT_R16G16_FLOAT:
		return D3DFMT_G16R16F;
	case DXGI_FORMAT_R16G16_UNORM:
		return D3DFMT_G16R16;
	case DXGI_FORMAT_R16G16_SNORM:
		return D3DFMT_V16U16;
	case DXGI_FORMAT_D32_FLOAT:
		return D3DFMT_D32F_LOCKABLE;
	case DXGI_FORMAT_R32_FLOAT:
		return D3DFMT_R32F;
	case DXGI_FORMAT_D24_UNORM_S8_UINT:
		return D3DFMT_D24S8;
	case DXGI_FORMAT_R8G8_SNORM:
		return D3DFMT_V8U8;
	case DXGI_FORMAT_R16_FLOAT:
		return D3DFMT_R16F;
	case DXGI_FORMAT_D16_UNORM:
		return D3DFMT_D16_LOCKABLE;
	case DXGI_FORMAT_R16_UNORM:
		return D3DFMT_L16;
	case DXGI_FORMAT_R8_UNORM:
		return D3DFMT_L8;
	case DXGI_FORMAT_A8_UNORM:
		return D3DFMT_A8;
	case DXGI_FORMAT_BC1_UNORM:
	case DXGI_FORMAT_BC1_UNORM_SRGB:
		return D3DFMT_DXT1;
	case DXGI_FORMAT_BC2_UNORM:
	case DXGI_FORMAT_BC2_UNORM_SRGB:
		return D3DFMT_DXT2;
	case DXGI_FORMAT_BC3_UNORM:
	case DXGI_FORMAT_BC3_UNORM_SRGB:
		return D3DFMT_DXT4;
	case DXGI_FORMAT_R8G8B8A8_UNORM:
		return D3DFMT_A8B8G8R8;
	case DXGI_FORMAT_B8G8R8A8_UNORM:
	case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
	case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
		return D3DFMT_A8R8G8B8;
	case DXGI_FORMAT_B8G8R8X8_UNORM:
	case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:
		return D3DFMT_X8R8G8B8;
	case DXGI_FORMAT_AYUV:
		return MAKEFOURCC('A', 'Y', 'U', 'V');
	case DXGI_FORMAT_Y410:
		return MAKEFOURCC('Y', '4', '1', '0');
	case DXGI_FORMAT_Y416:
		return MAKEFOURCC('Y', '4', '1', '6');
	case DXGI_FORMAT_NV12:
		return MAKEFOURCC('N', 'V', '1', '2');
	case DXGI_FORMAT_P010:
		return MAKEFOURCC('P', '0', '1', '0');
	case DXGI_FORMAT_P016:
		return MAKEFOURCC('P', '0', '1', '6');
	case DXGI_FORMAT_420_OPAQUE:
		return MAKEFOURCC('4', '2', '0', 'O');
	case DXGI_FORMAT_YUY2:
		return D3DFMT_YUY2;
	case DXGI_FORMAT_Y210:
		return MAKEFOURCC('Y', '2', '1', '0');
	case DXGI_FORMAT_Y216:
		return MAKEFOURCC('Y', '2', '1', '6');
	case DXGI_FORMAT_NV11:
		return MAKEFOURCC('N', 'V', '1', '1');
	case DXGI_FORMAT_AI44:
		return MAKEFOURCC('A', 'I', '4', '4');
	case DXGI_FORMAT_IA44:
		return MAKEFOURCC('I', 'A', '4', '4');
	case DXGI_FORMAT_P8:
		return D3DFMT_P8;
	case DXGI_FORMAT_A8P8:
		return D3DFMT_A8P8;
	default:
		return 0;
	}
}

KXDXAPI DXGI_FORMAT WINAPI MFMapDX9FormatToDXGIFormat(
	IN	DWORD	dx9)
{
	switch (dx9) {
	case D3DFMT_A32B32G32R32F:
		return DXGI_FORMAT_R32G32B32A32_FLOAT;
	case D3DFMT_A16B16G16R16F:
		return DXGI_FORMAT_R16G16B16A16_FLOAT;
	case D3DFMT_A16B16G16R16:
		return DXGI_FORMAT_R16G16B16A16_UNORM;
	case D3DFMT_Q16W16V16U16:
		return DXGI_FORMAT_R16G16B16A16_SNORM;
	case D3DFMT_G32R32F:
		return DXGI_FORMAT_R32G32_FLOAT;
	case D3DFMT_A2B10G10R10:
		return DXGI_FORMAT_R10G10B10A2_UNORM;
	case D3DFMT_Q8W8V8U8:
		return DXGI_FORMAT_R8G8B8A8_SNORM;
	case D3DFMT_G16R16F:
		return DXGI_FORMAT_R16G16_FLOAT;
	case D3DFMT_G16R16:
		return DXGI_FORMAT_R16G16_UNORM;
	case D3DFMT_V16U16:
		return DXGI_FORMAT_R16G16_SNORM;
	case D3DFMT_D32F_LOCKABLE:
		return DXGI_FORMAT_D32_FLOAT;
	case D3DFMT_R32F:
		return DXGI_FORMAT_R32_FLOAT;
	case D3DFMT_D24S8:
		return DXGI_FORMAT_D24_UNORM_S8_UINT;
	case D3DFMT_V8U8:
		return DXGI_FORMAT_R8G8_SNORM;
	case D3DFMT_R16F:
		return DXGI_FORMAT_R16_FLOAT;
	case D3DFMT_L16:
		return DXGI_FORMAT_R16_UNORM;
	case D3DFMT_L8:
		return DXGI_FORMAT_R8_UNORM;
	case D3DFMT_A8:
		return DXGI_FORMAT_A8_UNORM;
	case D3DFMT_DXT1:
		return DXGI_FORMAT_BC1_UNORM;
	case D3DFMT_DXT2:
		return DXGI_FORMAT_BC2_UNORM;
	case D3DFMT_DXT4:
		return DXGI_FORMAT_BC3_UNORM;
	case D3DFMT_A8R8G8B8:
		return DXGI_FORMAT_B8G8R8A8_UNORM;
	case D3DFMT_X8R8G8B8:
		return DXGI_FORMAT_B8G8R8X8_UNORM;
	case MAKEFOURCC('A', 'Y', 'U', 'V'):
		return DXGI_FORMAT_AYUV;
	case MAKEFOURCC('Y', '4', '1', '0'):
		return DXGI_FORMAT_Y410;
	case MAKEFOURCC('Y', '4', '1', '6'):
		return DXGI_FORMAT_Y416;
	case MAKEFOURCC('N', 'V', '1', '2'):
		return DXGI_FORMAT_NV12;
	case MAKEFOURCC('P', '0', '1', '0'):
		return DXGI_FORMAT_P010;
	case MAKEFOURCC('P', '0', '1', '6'):
		return DXGI_FORMAT_P016;
	case MAKEFOURCC('4', '2', '0', 'O'):
		return DXGI_FORMAT_420_OPAQUE;
	case D3DFMT_YUY2:
		return DXGI_FORMAT_YUY2;
	case MAKEFOURCC('Y', '2', '1', '0'):
		return DXGI_FORMAT_Y210;
	case MAKEFOURCC('Y', '2', '1', '6'):
		return DXGI_FORMAT_Y216;
	case MAKEFOURCC('N', 'V', '1', '1'):
		return DXGI_FORMAT_NV11;
	case MAKEFOURCC('A', 'I', '4', '4'):
		return DXGI_FORMAT_AI44;
	case MAKEFOURCC('I', 'A', '4', '4'):
		return DXGI_FORMAT_IA44;
	case D3DFMT_P8:
		return DXGI_FORMAT_P8;
	case D3DFMT_A8P8:
		return DXGI_FORMAT_A8P8;
	default:
		return DXGI_FORMAT_UNKNOWN;
	}
}

//
// MFTEnumEx with additional search attributes (Windows 10).
//

#define KXDX_MFT_ENUM_FLAG_SYNCMFT	0x00000001
#define KXDX_MFT_ENUM_FLAG_ASYNCMFT	0x00000002
#define KXDX_MFT_ENUM_FLAG_HARDWARE	0x00000004

// mfobjects.h doesn't compile with the options in buildcfg.h. These are the first
// methods of IMFAttributes; the others aren't used here.
typedef struct _KXDX_MF_ATTRIBUTES KXDX_MF_ATTRIBUTES;
typedef struct _KXDX_MF_ATTRIBUTES_VTBL {
	HRESULT	(STDMETHODCALLTYPE *QueryInterface) (KXDX_MF_ATTRIBUTES *, REFIID, PPVOID);
	ULONG	(STDMETHODCALLTYPE *AddRef) (KXDX_MF_ATTRIBUTES *);
	ULONG	(STDMETHODCALLTYPE *Release) (KXDX_MF_ATTRIBUTES *);
	HRESULT	(STDMETHODCALLTYPE *GetItem) (KXDX_MF_ATTRIBUTES *, REFGUID, PVOID);
	HRESULT	(STDMETHODCALLTYPE *GetItemType) (KXDX_MF_ATTRIBUTES *, REFGUID, PULONG);
} KXDX_MF_ATTRIBUTES_VTBL;

struct _KXDX_MF_ATTRIBUTES {
	CONST KXDX_MF_ATTRIBUTES_VTBL	*lpVtbl;
};

typedef HRESULT (WINAPI *PFN_MFT_ENUM_EX) (
	GUID	Category,
	UINT32	Flags,
	PCVOID	InputType,
	PCVOID	OutputType,
	PPVOID	*Activate,
	UINT32	*NumberOfActivate);

STATIC CONST GUID KxDxMftEnumAdapterLuid =
	{0x1D39518C, 0xE220, 0x4DA8, {0xA0, 0x7F, 0xBA, 0x17, 0x25, 0x52, 0xD6, 0xB1}};

KXDXAPI HRESULT WINAPI MFTEnum2(
	IN	GUID				Category,
	IN	UINT32				Flags,
	IN	PCVOID				InputType OPTIONAL,
	IN	PCVOID				OutputType OPTIONAL,
	IN	KXDX_MF_ATTRIBUTES	*Attributes OPTIONAL,
	OUT	PPVOID				*Activate,
	OUT	UINT32				*NumberOfActivate)
{
	PFN_MFT_ENUM_EX pMFTEnumEx;
	ULONG AttributeType;
	HMODULE KxDx;
	ULONG Error;

	if (Activate == NULL || NumberOfActivate == NULL) {
		return E_POINTER;
	}

	*Activate = NULL;
	*NumberOfActivate = 0;

	if (Attributes != NULL &&
		SUCCEEDED(Attributes->lpVtbl->GetItemType(Attributes, &KxDxMftEnumAdapterLuid, &AttributeType))) {

		// The caller wants the hardware transforms of one adapter.
		unless (Flags & KXDX_MFT_ENUM_FLAG_HARDWARE) {
			return E_INVALIDARG;
		}

		// Windows 7 doesn't tell which adapter a hardware transform belongs to, so
		// none is known to match. Software transforms don't depend on the adapter.
		Flags &= ~KXDX_MFT_ENUM_FLAG_HARDWARE;

		unless (Flags & (KXDX_MFT_ENUM_FLAG_SYNCMFT | KXDX_MFT_ENUM_FLAG_ASYNCMFT)) {
			KexLogInformationEvent(L"MFTEnum2: hardware transforms of one adapter can't be found on Windows 7");
			return S_OK;
		}
	}

	// We forward MFTEnumEx to MFPlat. Some editions of Windows don't have this DLL,
	// so it is not imported. This loads it when necessary.
	pMFTEnumEx = NULL;

	if (GetModuleHandleEx(
		GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		(PCWSTR) MFTEnum2,
		&KxDx)) {

		pMFTEnumEx = (PFN_MFT_ENUM_EX)
			GetProcAddress(KxDx, "MFTEnumEx");
	}

	if (pMFTEnumEx == NULL) {
		Error = GetLastError();
		return HRESULT_FROM_WIN32(Error);
	}

	return pMFTEnumEx(Category, Flags, InputType, OutputType, Activate, NumberOfActivate);
}
