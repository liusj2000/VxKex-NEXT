#include "buildcfg.h"
#include "kxdxp.h"
#include <d3d11.h>

#if defined(KEX_TARGET_TYPE_EXE) || defined(KEX_TARGET_TYPE_DLL)
#  if defined(KEX_ARCH_X64)
#    pragma comment(lib, "d3d11_x64.lib")
#  elif defined(KEX_ARCH_X86)
#    pragma comment(lib, "d3d11_x86.lib")
#  endif
#endif

//
// Windows 8 and above always have a Direct3D 11 device: if there is no suitable
// display driver, the Microsoft Basic Render Driver takes its place. Windows 7
// returns DXGI_ERROR_UNSUPPORTED instead. The software rasterizer (WARP) is an
// equivalent, but programs which can render without Direct3D 11 may become
// slower if they get it. That's why the fallback must be enabled for a program,
// by setting the environment variable VXKEX_D3D11_WARP_FALLBACK to 1.
//
STATIC BOOLEAN ShouldRetryWithWarp(
	IN	IDXGIAdapter	*Adapter OPTIONAL,
	IN	D3D_DRIVER_TYPE	DriverType,
	IN	HRESULT			Result)
{
	WCHAR Value[4];

	if (Result != DXGI_ERROR_UNSUPPORTED ||
		Adapter != NULL ||
		DriverType != D3D_DRIVER_TYPE_HARDWARE) {

		return FALSE;
	}

	if (GetEnvironmentVariableW(L"VXKEX_D3D11_WARP_FALLBACK", Value, ARRAYSIZE(Value)) != 1 ||
		Value[0] != L'1') {

		return FALSE;
	}

	KexLogInformationEvent(L"No Direct3D 11 hardware device is available. Using WARP instead.");
	return TRUE;
}

KXDXAPI HRESULT WINAPI Ext_D3D11CreateDevice(
	IN	IDXGIAdapter			*Adapter OPTIONAL,
	IN	D3D_DRIVER_TYPE			DriverType,
	IN	HMODULE					Software,
	IN	UINT					Flags,
	IN	CONST D3D_FEATURE_LEVEL	*FeatureLevels OPTIONAL,
	IN	UINT					NumberOfFeatureLevels,
	IN	UINT					SDKVersion,
	OUT	ID3D11Device			**Device OPTIONAL,
	OUT	D3D_FEATURE_LEVEL		*FeatureLevel OPTIONAL,
	OUT	ID3D11DeviceContext		**ImmediateContext OPTIONAL)
{
	HRESULT Result;

	Result = D3D11CreateDevice(
		Adapter, DriverType, Software, Flags, FeatureLevels, NumberOfFeatureLevels,
		SDKVersion, Device, FeatureLevel, ImmediateContext);

	if (ShouldRetryWithWarp(Adapter, DriverType, Result)) {
		Result = D3D11CreateDevice(
			NULL, D3D_DRIVER_TYPE_WARP, NULL, Flags, FeatureLevels, NumberOfFeatureLevels,
			SDKVersion, Device, FeatureLevel, ImmediateContext);
	}

	return Result;
}

KXDXAPI HRESULT WINAPI Ext_D3D11CreateDeviceAndSwapChain(
	IN	IDXGIAdapter				*Adapter OPTIONAL,
	IN	D3D_DRIVER_TYPE				DriverType,
	IN	HMODULE						Software,
	IN	UINT						Flags,
	IN	CONST D3D_FEATURE_LEVEL		*FeatureLevels OPTIONAL,
	IN	UINT						NumberOfFeatureLevels,
	IN	UINT						SDKVersion,
	IN	CONST DXGI_SWAP_CHAIN_DESC	*SwapChainDesc OPTIONAL,
	OUT	IDXGISwapChain				**SwapChain OPTIONAL,
	OUT	ID3D11Device				**Device OPTIONAL,
	OUT	D3D_FEATURE_LEVEL			*FeatureLevel OPTIONAL,
	OUT	ID3D11DeviceContext			**ImmediateContext OPTIONAL)
{
	HRESULT Result;

	Result = D3D11CreateDeviceAndSwapChain(
		Adapter, DriverType, Software, Flags, FeatureLevels, NumberOfFeatureLevels,
		SDKVersion, SwapChainDesc, SwapChain, Device, FeatureLevel, ImmediateContext);

	if (ShouldRetryWithWarp(Adapter, DriverType, Result)) {
		Result = D3D11CreateDeviceAndSwapChain(
			NULL, D3D_DRIVER_TYPE_WARP, NULL, Flags, FeatureLevels, NumberOfFeatureLevels,
			SDKVersion, SwapChainDesc, SwapChain, Device, FeatureLevel, ImmediateContext);
	}

	return Result;
}

KXDXAPI HRESULT WINAPI D3D11On12CreateDevice(
	IN	IUnknown				*pDevice,
	UINT						Flags,
	IN	const D3D_FEATURE_LEVEL	*pFeatureLevels	OPTIONAL,
	UINT						FeatureLevels,
	IN	IUnknown				* const	*ppCommandQueues	OPTIONAL,
	UINT						NumQueues,
	UINT						NodeMask,
	OUT	ID3D11Device			**ppDevice OPTIONAL,
	OUT	ID3D11DeviceContext		**ppImmediateContext	OPTIONAL,
	OUT	D3D_FEATURE_LEVEL		*pChosenFeatureLevel	OPTIONAL)
{
	return D3D11CreateDevice((IDXGIAdapter*)pDevice, D3D_DRIVER_TYPE_HARDWARE, NULL, Flags, pChosenFeatureLevel, FeatureLevels, D3D11_SDK_VERSION, ppDevice, pChosenFeatureLevel, ppImmediateContext);
}