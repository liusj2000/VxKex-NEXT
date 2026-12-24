#include "buildcfg.h"
#include "kxbasep.h"

KXBASEAPI BOOL WINAPI GetOsSafeBootMode(
	OUT	PBOOL	IsSafeBootMode)
{
	*IsSafeBootMode = FALSE;
	return TRUE;
}

KXBASEAPI BOOL WINAPI GetFirmwareType(
	OUT	PFIRMWARE_TYPE	FirmwareType)
{
	*FirmwareType = FirmwareTypeUnknown;
	return TRUE;
}

//
// On Windows 7, WOW64 rejects SystemVhdBootInformation without passing it to
// the kernel. 32-bit applications on 64-bit Windows get the answer by asking
// whether the volume which contains Windows is stored in a VHD.
//
// Returns a Win32 error code.
//
STATIC ULONG KxBasepQueryWindowsVolumeIsVhd(
	OUT	PBOOL	VolumeIsVhd)
{
	// See VirtDisk.h
	CONST ULONG GetStorageDependencyFlagParents = 1;
	CONST ULONG StorageDependencyInfoVersion1 = 1;
	CONST ULONG VirtDiskNotVirtualDisk = 0xC03A0015;

	ULONG (WINAPI *pGetStorageDependencyInformation) (HANDLE, ULONG, ULONG, PVOID, PULONG);
	WCHAR Path[MAX_PATH];
	WCHAR VolumeRoot[MAX_PATH];
	ULONGLONG Buffer[32];
	HMODULE VirtDisk;
	HANDLE VolumeHandle;
	ULONG Length;
	ULONG SizeUsed;
	ULONG Error;

	Length = GetSystemWindowsDirectoryW(Path, ARRAYSIZE(Path));
	if (Length == 0 || Length >= ARRAYSIZE(Path)) {
		return ERROR_PATH_NOT_FOUND;
	}

	if (!GetVolumePathNameW(Path, VolumeRoot, ARRAYSIZE(VolumeRoot))) {
		return GetLastError();
	}

	Length = GetSystemDirectoryW(Path, ARRAYSIZE(Path));
	if (Length == 0 || Length >= ARRAYSIZE(Path) ||
		FAILED(StringCchCatW(Path, ARRAYSIZE(Path), L"\\virtdisk.dll"))) {

		return ERROR_PATH_NOT_FOUND;
	}

	VirtDisk = LoadLibraryW(Path);
	if (!VirtDisk) {
		return GetLastError();
	}

	pGetStorageDependencyInformation = (ULONG (WINAPI *) (HANDLE, ULONG, ULONG, PVOID, PULONG))
		GetProcAddress(VirtDisk, "GetStorageDependencyInformation");

	if (!pGetStorageDependencyInformation) {
		Error = GetLastError();
		FreeLibrary(VirtDisk);
		return Error;
	}

	VolumeHandle = CreateFileW(
		VolumeRoot,
		FILE_READ_ATTRIBUTES | SYNCHRONIZE,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		NULL,
		OPEN_EXISTING,
		FILE_FLAG_BACKUP_SEMANTICS,
		NULL);

	if (VolumeHandle == INVALID_HANDLE_VALUE) {
		Error = GetLastError();
		FreeLibrary(VirtDisk);
		return Error;
	}

	RtlZeroMemory(Buffer, sizeof(Buffer));
	*(PULONG) Buffer = StorageDependencyInfoVersion1;
	SizeUsed = 0;

	Error = pGetStorageDependencyInformation(
		VolumeHandle,
		GetStorageDependencyFlagParents,
		sizeof(Buffer),
		Buffer,
		&SizeUsed);

	NtClose(VolumeHandle);
	FreeLibrary(VirtDisk);

	if (Error == VirtDiskNotVirtualDisk) {
		*VolumeIsVhd = FALSE;
		return ERROR_SUCCESS;
	}

	// We only care about whether there is a dependency, not what it looks like.
	if (Error == ERROR_SUCCESS || Error == ERROR_INSUFFICIENT_BUFFER) {
		*VolumeIsVhd = TRUE;
		return ERROR_SUCCESS;
	}

	return Error;
}

//
// The return value tells whether the call succeeded, and the answer is placed
// in *NativeVhdBoot. (Not compared against Windows 10.)
//
KXBASEAPI BOOL WINAPI IsNativeVhdBoot(
	OUT	PBOOL	NativeVhdBoot)
{
	NTSTATUS Status;
	SYSTEM_VHD_BOOT_INFORMATION StackBuffer;
	PSYSTEM_VHD_BOOT_INFORMATION Information;
	ULONG Length;
	ULONG ReturnLength;
	ULONG Attempt;

	if (!NativeVhdBoot) {
		RtlSetLastWin32Error(ERROR_INVALID_PARAMETER);
		return FALSE;
	}

	//
	// If the system was booted from a VHD, the structure is followed by the
	// path of the VHD file, and a larger buffer is required.
	//

	Information = &StackBuffer;
	Length = sizeof(StackBuffer);

	for (Attempt = 0; ; ++Attempt) {
		ReturnLength = 0;

		Status = NtQuerySystemInformation(
			SystemVhdBootInformation,
			Information,
			Length,
			&ReturnLength);

		if (Status != STATUS_BUFFER_TOO_SMALL && Status != STATUS_INFO_LENGTH_MISMATCH) {
			break;
		}

		if (ReturnLength <= Length || Attempt == 3) {
			break;
		}

		if (Information != &StackBuffer) {
			SafeFree(Information);
		}

		Length = ReturnLength;
		Information = (PSYSTEM_VHD_BOOT_INFORMATION) SafeAlloc(BYTE, Length);

		if (!Information) {
			RtlSetLastWin32Error(ERROR_NOT_ENOUGH_MEMORY);
			return FALSE;
		}
	}

	if (NT_SUCCESS(Status)) {
		*NativeVhdBoot = (Information->OsDiskIsVhd != FALSE);
	}

	if (Information != &StackBuffer) {
		SafeFree(Information);
	}

	if (Status == STATUS_INVALID_INFO_CLASS && KexRtlOperatingSystemBitness() != KexRtlCurrentProcessBitness()) {
		ULONG Error;

		Error = KxBasepQueryWindowsVolumeIsVhd(NativeVhdBoot);

		if (Error != ERROR_SUCCESS) {
			RtlSetLastWin32Error(Error);
			return FALSE;
		}

		return TRUE;
	}

	if (!NT_SUCCESS(Status)) {
		BaseSetLastNTError(Status);
		return FALSE;
	}

	return TRUE;
}