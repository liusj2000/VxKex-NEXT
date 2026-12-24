///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     ncrypt.c
//
// Abstract:
//
//     NCryptCreateClaim (Windows 10).
//
//     A claim proves that a key is protected by a TPM or by virtualization-based
//     security. The key storage providers of Windows 7 can't create one, and a
//     claim made by software would prove nothing. Every valid key therefore gets
//     NTE_NOT_SUPPORTED.
//
// Revision History:
//
//     liusj                25-Dec-2026  Initial creation.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxcrypp.h"
#include <ncrypt.h>

typedef SECURITY_STATUS (WINAPI *PNCRYPT_GET_PROPERTY) (
	NCRYPT_HANDLE, LPCWSTR, PBYTE, DWORD, DWORD *, DWORD);

STATIC BOOLEAN IsValidKeyHandle(
	IN	NCRYPT_KEY_HANDLE	Key)
{
	PNCRYPT_GET_PROPERTY GetProperty;
	SECURITY_STATUS Status;
	HMODULE Ncrypt;
	ULONG Size;

	if (Key == 0) {
		return FALSE;
	}

	// The caller got the handle from ncrypt.dll, so it is loaded.
	Ncrypt = GetModuleHandle(L"ncrypt.dll");
	if (Ncrypt == NULL) {
		return FALSE;
	}

	GetProperty = (PNCRYPT_GET_PROPERTY) GetProcAddress(Ncrypt, "NCryptGetProperty");
	if (GetProperty == NULL) {
		return FALSE;
	}

	try {
		Size = 0;
		Status = GetProperty(Key, NCRYPT_ALGORITHM_PROPERTY, NULL, 0, &Size, 0);
	} except (EXCEPTION_EXECUTE_HANDLER) {
		return FALSE;
	}

	return Status == ERROR_SUCCESS;
}

KXCRYPAPI SECURITY_STATUS WINAPI NCryptCreateClaim(
	IN	NCRYPT_KEY_HANDLE	SubjectKey,
	IN	NCRYPT_KEY_HANDLE	AuthorityKey OPTIONAL,
	IN	ULONG				ClaimType,
	IN	PVOID				ParameterList OPTIONAL,
	OUT	PBYTE				ClaimBlob OPTIONAL,
	IN	ULONG				ClaimBlobCb,
	OUT	PULONG				ResultCb,
	IN	ULONG				Flags)
{
	if (ResultCb == NULL) {
		return NTE_INVALID_PARAMETER;
	}

	*ResultCb = 0;

	if (ClaimBlob == NULL && ClaimBlobCb != 0) {
		return NTE_INVALID_PARAMETER;
	}

	if (!IsValidKeyHandle(SubjectKey) || (AuthorityKey != 0 && !IsValidKeyHandle(AuthorityKey))) {
		return NTE_INVALID_HANDLE;
	}

	KexLogInformationEvent(L"NCryptCreateClaim: this version of Windows has no key attestation (claim type %lu)", ClaimType);
	return NTE_NOT_SUPPORTED;
}
