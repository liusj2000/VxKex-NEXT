#include "buildcfg.h"
#include "kexdllp.h"

//
// Windows 8 introduced constant handles which stand for the tokens of the
// caller. They are inline functions in the SDK headers, so programs contain the
// constants and there is no import that could be missing:
//
//   GetCurrentProcessToken()			(HANDLE) -4
//   GetCurrentThreadToken()			(HANDLE) -5
//   GetCurrentThreadEffectiveToken()	(HANDLE) -6
//
// They can only be used for querying. The Windows 7 kernel doesn't know them and
// fails with STATUS_INVALID_HANDLE. Real handles are never negative.
//
#define CURRENT_PROCESS_TOKEN			(-4)
#define CURRENT_THREAD_TOKEN			(-5)
#define CURRENT_THREAD_EFFECTIVE_TOKEN	(-6)

//
// Opens the token of the process, also if the calling thread impersonates
// someone who may not do that. Windows 7 checks the access against the thread,
// but newer Windows needs no access check for its constant handle.
//
STATIC NTSTATUS KexpOpenOwnProcessToken(
	IN	ACCESS_MASK	DesiredAccess,
	OUT	PHANDLE		OpenedToken)
{
	NTSTATUS Status;
	NTSTATUS RestoreStatus;
	HANDLE ThreadToken;
	HANDLE NoToken;

	Status = NtOpenProcessToken(NtCurrentProcess(), DesiredAccess, OpenedToken);
	if (NT_SUCCESS(Status)) {
		return Status;
	}

	//
	// Unless the impersonation can be restored afterwards, don't interrupt it.
	//

	if (!NT_SUCCESS(NtOpenThreadToken(NtCurrentThread(), TOKEN_IMPERSONATE, TRUE, &ThreadToken))) {
		return Status;
	}

	NoToken = NULL;
	RestoreStatus = NtSetInformationThread(
		NtCurrentThread(),
		ThreadImpersonationToken,
		&NoToken,
		sizeof(NoToken));

	if (NT_SUCCESS(RestoreStatus)) {
		Status = NtOpenProcessToken(NtCurrentProcess(), DesiredAccess, OpenedToken);

		RestoreStatus = NtSetInformationThread(
			NtCurrentThread(),
			ThreadImpersonationToken,
			&ThreadToken,
			sizeof(ThreadToken));

		if (!NT_SUCCESS(RestoreStatus)) {
			//
			// The thread must not go on with more rights than its caller
			// believes it to have.
			//

			RtlRaiseStatus(RestoreStatus);
		}
	}

	NtClose(ThreadToken);
	return Status;
}

//
// Opens the token which a constant handle stands for. The caller has to close
// *OpenedToken. If TokenHandle is any other handle, the function succeeds and
// *OpenedToken is NULL.
//
// STATUS_NO_TOKEN is returned for CURRENT_THREAD_TOKEN if the thread isn't
// impersonating, as in newer Windows.
//
KEXAPI NTSTATUS NTAPI KexRtlOpenCurrentToken(
	IN	HANDLE					TokenHandle,
	IN	TOKEN_INFORMATION_CLASS	TokenInformationClass,
	OUT	PHANDLE					OpenedToken)
{
	NTSTATUS Status;
	ACCESS_MASK DesiredAccess;

	*OpenedToken = NULL;

	DesiredAccess = (TokenInformationClass == TokenSource) ? TOKEN_QUERY_SOURCE : TOKEN_QUERY;

	switch ((LONG_PTR) TokenHandle) {
	case CURRENT_PROCESS_TOKEN:
		return KexpOpenOwnProcessToken(DesiredAccess, OpenedToken);

	case CURRENT_THREAD_TOKEN:
	case CURRENT_THREAD_EFFECTIVE_TOKEN:
		//
		// The access check is made against the process, because a thread which
		// impersonates someone else may not have access to its own token.
		//

		Status = NtOpenThreadToken(NtCurrentThread(), DesiredAccess, TRUE, OpenedToken);

		if (Status == STATUS_NO_TOKEN && (LONG_PTR) TokenHandle == CURRENT_THREAD_EFFECTIVE_TOKEN) {
			Status = NtOpenProcessToken(NtCurrentProcess(), DesiredAccess, OpenedToken);
		}

		return Status;

	default:
		return STATUS_SUCCESS;
	}
}

KEXAPI NTSTATUS NTAPI Ext_NtQueryInformationToken(
	IN	HANDLE					TokenHandle,
	IN	TOKEN_INFORMATION_CLASS	TokenInformationClass,
	OUT	PVOID					TokenInformation OPTIONAL,
	IN	ULONG					TokenInformationLength,
	OUT	PULONG					ReturnLength)
{
	NTSTATUS Status;
	HANDLE OpenedToken;

	Status = KexRtlOpenCurrentToken(TokenHandle, TokenInformationClass, &OpenedToken);
	if (!NT_SUCCESS(Status)) {
		return Status;
	}

	Status = NtQueryInformationToken(
		OpenedToken ? OpenedToken : TokenHandle,
		TokenInformationClass,
		TokenInformation,
		TokenInformationLength,
		ReturnLength);

	if (OpenedToken) {
		NtClose(OpenedToken);
	}

	return Status;
}
