#include "buildcfg.h"
#include "kxmip.h"

typedef UINT32 TBS_RESULT;

STATIC HMODULE OriginalLoadLibrary(
	LPCWSTR	FileName)
{
	PTEB Teb = NtCurrentTeb();
	BOOLEAN ReEntrant = Teb->KexLdrShouldRewriteDll;
	HMODULE Module;
	Teb->KexLdrShouldRewriteDll = FALSE;
	Module = LoadLibrary(FileName);
	Teb->KexLdrShouldRewriteDll = ReEntrant;
	return Module;
}

HMODULE LoadSystemLibrary(
	LPCWSTR	FileName)
{
	PWSTR SafePath;
	UINT SysDirLength = GetSystemDirectory(NULL, 0);
	SIZE_T SafePathLength;
	UINT GSDResult;
	HMODULE Module;
	if (SysDirLength == 0) return OriginalLoadLibrary(FileName);
	SafePathLength = SysDirLength + wcslen(FileName) + 1;
	SafePath = SafeAlloc(WCHAR, SafePathLength);
	if (!SafePath) return OriginalLoadLibrary(FileName);
	GSDResult = GetSystemDirectory(SafePath, SysDirLength);
	if (GSDResult == 0 || GSDResult >= SysDirLength) {
		SafeFree(SafePath);
		return OriginalLoadLibrary(FileName);
	}
	StringCchCat(SafePath, SafePathLength, L"\\");
	StringCchCat(SafePath, SafePathLength, FileName);
	Module = OriginalLoadLibrary(SafePath);
	SafeFree(SafePath);
	return Module;
}

typedef PVOID TBS_HCONTEXT;

typedef struct _TBS_CONTEXT_PARAMS {
	UINT32	version;
} TYPEDEF_TYPE_NAME(TBS_CONTEXT_PARAMS);

typedef struct _TPM_DEVICE_INFO {
	UINT32	structVersion;
	UINT32	tpmVersion;
	UINT32	tpmInterfaceType;
	UINT32	tpmImpRevision;
} TYPEDEF_TYPE_NAME(TPM_DEVICE_INFO);

#define TBS_SUCCESS						0
#define TBS_CONTEXT_VERSION_ONE			1
#define TBS_COMMAND_LOCALITY_ZERO		0
#define TBS_COMMAND_PRIORITY_NORMAL		200

#define TPM_VERSION_12					1
#define TPM_VERSION_20					2
#define TPM_IFTYPE_1					1		// I/O port or memory mapped

#define TBS_TCGLOG_SRTM_CURRENT			0
#define TBS_TCGLOG_DRTM_RESUME			3

typedef TBS_RESULT (WINAPI *PTBSI_CONTEXT_CREATE) (PCTBS_CONTEXT_PARAMS, TBS_HCONTEXT *);
typedef TBS_RESULT (WINAPI *PTBSIP_CONTEXT_CLOSE) (TBS_HCONTEXT);
typedef TBS_RESULT (WINAPI *PTBSIP_SUBMIT_COMMAND) (TBS_HCONTEXT, UINT32, UINT32, PCBYTE, UINT32, PBYTE, PUINT32);
typedef TBS_RESULT (WINAPI *PTBSI_GET_TCG_LOG) (TBS_HCONTEXT, PBYTE, PUINT32);
typedef TBS_RESULT (WINAPI *PTBSI_GET_TCG_LOG_EX) (UINT32, PBYTE, PUINT32);

//
// Opens a connection to the TPM. This is how Windows 7 tells whether there is one.
//
STATIC TBS_RESULT OpenTpm(
	IN	HMODULE			Tbs,
	OUT	TBS_HCONTEXT	*Context)
{
	PTBSI_CONTEXT_CREATE ContextCreate;
	TBS_CONTEXT_PARAMS Parameters;

	*Context = NULL;

	ContextCreate = (PTBSI_CONTEXT_CREATE) GetProcAddress(Tbs, "Tbsi_Context_Create");
	if (ContextCreate == NULL) {
		return TBS_E_INTERNAL_ERROR;
	}

	Parameters.version = TBS_CONTEXT_VERSION_ONE;
	return ContextCreate(&Parameters, Context);
}

STATIC VOID CloseTpm(
	IN	HMODULE			Tbs,
	IN	TBS_HCONTEXT	Context)
{
	PTBSIP_CONTEXT_CLOSE ContextClose;

	ContextClose = (PTBSIP_CONTEXT_CLOSE) GetProcAddress(Tbs, "Tbsip_Context_Close");
	if (ContextClose != NULL) {
		ContextClose(Context);
	}
}

//
// Asks for one property with TPM2_GetCapability, which changes nothing. A TPM 2.0
// answers with the tag 0x8001. A TPM 1.2 doesn't know the command and answers
// with an error which has the tag 0x00C4.
//
STATIC BOOLEAN IsTpm20(
	IN	HMODULE			Tbs,
	IN	TBS_HCONTEXT	Context)
{
	STATIC CONST BYTE Command[] = {
		0x80, 0x01,					// TPM_ST_NO_SESSIONS
		0x00, 0x00, 0x00, 0x16,		// size of the command
		0x00, 0x00, 0x01, 0x7A,		// TPM_CC_GetCapability
		0x00, 0x00, 0x00, 0x06,		// TPM_CAP_TPM_PROPERTIES
		0x00, 0x00, 0x01, 0x00,		// TPM_PT_FAMILY_INDICATOR
		0x00, 0x00, 0x00, 0x01		// one property
	};

	PTBSIP_SUBMIT_COMMAND SubmitCommand;
	TBS_RESULT Result;
	BYTE Response[256];
	UINT32 ResponseCb;

	SubmitCommand = (PTBSIP_SUBMIT_COMMAND) GetProcAddress(Tbs, "Tbsip_Submit_Command");
	if (SubmitCommand == NULL) {
		return FALSE;
	}

	ResponseCb = sizeof(Response);

	Result = SubmitCommand(
		Context,
		TBS_COMMAND_LOCALITY_ZERO,
		TBS_COMMAND_PRIORITY_NORMAL,
		Command,
		sizeof(Command),
		Response,
		&ResponseCb);

	return Result == TBS_SUCCESS && ResponseCb >= 2 && Response[0] == 0x80 && Response[1] == 0x01;
}

KXMIAPI TBS_RESULT WINAPI Tbsi_GetDeviceInfo(
	IN	UINT32	Size,
	OUT	PVOID	Info)
{
	TBS_RESULT (WINAPI *pTbsi_GetDeviceInfo) (UINT32, PVOID);
	PTPM_DEVICE_INFO DeviceInfo;
	TBS_HCONTEXT Context;
	TBS_RESULT Result;
	HMODULE Tbs;

	Tbs = LoadSystemLibrary(L"tbs.dll");
	if (Tbs == NULL) {
		return TBS_E_INTERNAL_ERROR;
	}

	pTbsi_GetDeviceInfo = (TBS_RESULT (WINAPI *) (UINT32, PVOID)) GetProcAddress(Tbs, "Tbsi_GetDeviceInfo");

	if (pTbsi_GetDeviceInfo) {
		Result = pTbsi_GetDeviceInfo(Size, Info);
	} else if (Size < sizeof(TPM_DEVICE_INFO) || !Info) {
		Result = TBS_E_BAD_PARAMETER;
	} else {
		Result = OpenTpm(Tbs, &Context);

		if (Result == TBS_SUCCESS) {
			DeviceInfo = (PTPM_DEVICE_INFO) Info;
			DeviceInfo->structVersion = 1;
			DeviceInfo->tpmVersion = IsTpm20(Tbs, Context) ? TPM_VERSION_20 : TPM_VERSION_12;
			DeviceInfo->tpmInterfaceType = TPM_IFTYPE_1;
			DeviceInfo->tpmImpRevision = 0;
			CloseTpm(Tbs, Context);
		}
	}

	FreeLibrary(Tbs);
	return Result;
}

//
// Windows 7 keeps one log: that of the current start of the computer. It has no
// copies from resuming, and no dynamic root of trust.
//
KXMIAPI TBS_RESULT WINAPI Tbsi_Get_TCG_Log_Ex(
	IN		UINT32	LogType,
	OUT		PBYTE	Output OPTIONAL,
	IN OUT	PUINT32	OutputCb)
{
	PTBSI_GET_TCG_LOG_EX GetTcgLogEx;
	PTBSI_GET_TCG_LOG GetTcgLog;
	TBS_HCONTEXT Context;
	TBS_RESULT Result;
	HMODULE Tbs;

	Tbs = LoadSystemLibrary(L"tbs.dll");
	if (Tbs == NULL) {
		return TBS_E_INTERNAL_ERROR;
	}

	GetTcgLogEx = (PTBSI_GET_TCG_LOG_EX) GetProcAddress(Tbs, "Tbsi_Get_TCG_Log_Ex");
	GetTcgLog = (PTBSI_GET_TCG_LOG) GetProcAddress(Tbs, "Tbsi_Get_TCG_Log");

	if (GetTcgLogEx != NULL) {
		Result = GetTcgLogEx(LogType, Output, OutputCb);
	} else if (OutputCb == NULL) {
		Result = TBS_E_INVALID_OUTPUT_POINTER;
	} else if (LogType > TBS_TCGLOG_DRTM_RESUME) {
		Result = TBS_E_BAD_PARAMETER;
	} else if (LogType != TBS_TCGLOG_SRTM_CURRENT || GetTcgLog == NULL) {
		Result = TBS_E_NO_EVENT_LOG;
	} else {
		Result = OpenTpm(Tbs, &Context);

		if (Result == TBS_SUCCESS) {
			if (Output == NULL) {
				// A request for the size.
				*OutputCb = 0;
			}

			Result = GetTcgLog(Context, Output, OutputCb);
			CloseTpm(Tbs, Context);
		}
	}

	FreeLibrary(Tbs);
	return Result;
}
