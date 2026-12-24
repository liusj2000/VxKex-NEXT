#include "buildcfg.h"
#include "kxmip.h"

//
// Sensor groups come from the Frame Server of Windows 10, which combines several
// cameras into one device. Windows 7 has no driver or service which could create
// one, so no symbolic link names a sensor group. Applications use normal cameras
// through MFEnumDeviceSources or DirectShow.
//

#define MF_E_NOT_FOUND_ ((HRESULT) 0xC00D36D5L)

KXMIAPI HRESULT WINAPI MFCreateSensorGroup(
	IN	PCWSTR	SymbolicLink,
	OUT	PPVOID	SensorGroup)
{
	if (SensorGroup == NULL) {
		return E_POINTER;
	}

	*SensorGroup = NULL;

	if (SymbolicLink == NULL) {
		return E_INVALIDARG;
	}

	KexLogInformationEvent(L"MFCreateSensorGroup: no sensor group for %s", SymbolicLink);
	return MF_E_NOT_FOUND_;
}
