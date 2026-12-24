///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     diskinfo.c
//
// Abstract:
//
//     Implements GetDiskSpaceInformationA/W (Windows 10 1809+) on top of the
//     volume information that Windows 7 can provide.
//
// Environment:
//
//     Win32 mode.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxbasep.h"

typedef HRESULT (WINAPI *PFN_GET_DISK_SPACE_INFORMATION_W)(
	PCWSTR, PDISK_SPACE_INFORMATION);

STATIC HRESULT KxBasepDiskSpaceError(
	IN	ULONG	Win32Error)
{
	RtlSetLastWin32Error(Win32Error);
	return HRESULT_FROM_WIN32(Win32Error);
}

//
// Convert RootPath to a full path with a trailing backslash and make sure that
// it names a root directory. If RootPath is NULL, the root of the current disk
// is returned.
//
// Returns a Win32 error code. On success the caller frees *VolumeRoot.
//
STATIC ULONG KxBasepGetVolumeRoot(
	IN	PCWSTR	RootPath OPTIONAL,
	OUT	PWSTR	*VolumeRoot)
{
	PCWSTR InputPath;
	PWSTR FullPath;
	PWSTR Root;
	ULONG BufferCch;
	ULONG FullPathCch;
	ULONG Error;

	*VolumeRoot = NULL;
	InputPath = RootPath ? RootPath : L".";
	FullPath = NULL;
	Root = NULL;

	BufferCch = GetFullPathNameW(InputPath, 0, NULL, NULL);
	if (BufferCch == 0) {
		return GetLastError();
	}

	// Leave space for a trailing backslash.
	BufferCch += 2;

	FullPath = SafeAlloc(WCHAR, BufferCch);
	Root = SafeAlloc(WCHAR, BufferCch);

	if (!FullPath || !Root) {
		Error = ERROR_NOT_ENOUGH_MEMORY;
		goto Failure;
	}

	FullPathCch = GetFullPathNameW(InputPath, BufferCch - 1, FullPath, NULL);

	if (FullPathCch == 0) {
		Error = GetLastError();
		goto Failure;
	}

	if (FullPathCch >= BufferCch - 1) {
		// The current directory was changed by another thread.
		Error = ERROR_INSUFFICIENT_BUFFER;
		goto Failure;
	}

	if (FullPath[FullPathCch - 1] != L'\\') {
		FullPath[FullPathCch++] = L'\\';
		FullPath[FullPathCch] = UNICODE_NULL;
	}

	if (FullPath[0] != L'\\' && FullPath[1] == L':' && (!RootPath || FullPathCch == 3)) {
		//
		// The root of a drive letter. GetVolumePathNameW must be avoided here
		// because it fails for drive letters which were created by SUBST.
		//

		FullPath[3] = UNICODE_NULL;
		SafeFree(Root);
		*VolumeRoot = FullPath;
		return ERROR_SUCCESS;
	}

	if (!GetVolumePathNameW(FullPath, Root, BufferCch)) {
		Error = GetLastError();
		goto Failure;
	}

	if (RootPath) {
		UNICODE_STRING FullPathString;
		UNICODE_STRING RootString;

		RtlInitUnicodeString(&FullPathString, FullPath);
		RtlInitUnicodeString(&RootString, Root);

		if (!RtlEqualUnicodeString(&FullPathString, &RootString, TRUE)) {
			Error = ERROR_DIR_NOT_ROOT;
			goto Failure;
		}
	}

	SafeFree(FullPath);
	*VolumeRoot = Root;
	return ERROR_SUCCESS;

Failure:
	if (FullPath) {
		SafeFree(FullPath);
	}

	if (Root) {
		SafeFree(Root);
	}

	return Error;
}

//
// Not compared against Windows 10: the exact error codes for subdirectories
// and for drives without media.
//
KXBASEAPI HRESULT WINAPI GetDiskSpaceInformationW(
	IN	PCWSTR					RootPath OPTIONAL,
	OUT	PDISK_SPACE_INFORMATION	DiskSpaceInfo)
{
	NTSTATUS Status;
	IO_STATUS_BLOCK IoStatusBlock;
	FILE_FS_FULL_SIZE_INFORMATION FullSize;
	NTFS_VOLUME_DATA_BUFFER NtfsData;
	DISK_SPACE_INFORMATION Information;
	PFN_GET_DISK_SPACE_INFORMATION_W SystemFunction;
	PWSTR VolumeRoot;
	HANDLE VolumeHandle;
	ULONG BytesReturned;
	ULONG Error;

	if (KexShouldUseWorkaroundsForNewerWindows()) {
		SystemFunction = (PFN_GET_DISK_SPACE_INFORMATION_W) GetProcAddress(
			(HMODULE) BaseGetBaseDllHandle(),
			"GetDiskSpaceInformationW");

		if (SystemFunction) {
			return SystemFunction(RootPath, DiskSpaceInfo);
		}
	}

	if (!DiskSpaceInfo) {
		return KxBasepDiskSpaceError(ERROR_INVALID_PARAMETER);
	}

	Error = KxBasepGetVolumeRoot(RootPath, &VolumeRoot);
	if (Error != ERROR_SUCCESS) {
		return KxBasepDiskSpaceError(Error);
	}

	VolumeHandle = CreateFileW(
		VolumeRoot,
		FILE_READ_ATTRIBUTES | SYNCHRONIZE,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		NULL,
		OPEN_EXISTING,
		FILE_FLAG_BACKUP_SEMANTICS,
		NULL);

	Error = GetLastError();
	SafeFree(VolumeRoot);

	if (VolumeHandle == INVALID_HANDLE_VALUE) {
		return KxBasepDiskSpaceError(Error);
	}

	Status = NtQueryVolumeInformationFile(
		VolumeHandle,
		&IoStatusBlock,
		&FullSize,
		sizeof(FullSize),
		FileFsFullSizeInformation);

	if (!NT_SUCCESS(Status)) {
		FILE_FS_SIZE_INFORMATION Size;

		//
		// Some file systems, such as CDFS, only support the older information
		// class. They don't have quotas either.
		//

		Status = NtQueryVolumeInformationFile(
			VolumeHandle,
			&IoStatusBlock,
			&Size,
			sizeof(Size),
			FileFsSizeInformation);

		if (NT_SUCCESS(Status)) {
			FullSize.TotalAllocationUnits			= Size.TotalAllocationUnits;
			FullSize.CallerAvailableAllocationUnits	= Size.AvailableAllocationUnits;
			FullSize.ActualAvailableAllocationUnits	= Size.AvailableAllocationUnits;
			FullSize.SectorsPerAllocationUnit		= Size.SectorsPerAllocationUnit;
			FullSize.BytesPerSector					= Size.BytesPerSector;
		}
	}
	if (!NT_SUCCESS(Status)) {
		NtClose(VolumeHandle);
		return KxBasepDiskSpaceError(RtlNtStatusToDosError(Status));
	}

	RtlZeroMemory(&Information, sizeof(Information));

	//
	// The "total" and "caller available" values are subject to disk quotas.
	//

	Information.ActualTotalAllocationUnits		= FullSize.TotalAllocationUnits.QuadPart;
	Information.ActualAvailableAllocationUnits	= FullSize.ActualAvailableAllocationUnits.QuadPart;
	Information.CallerTotalAllocationUnits		= FullSize.TotalAllocationUnits.QuadPart;
	Information.CallerAvailableAllocationUnits	= FullSize.CallerAvailableAllocationUnits.QuadPart;
	Information.SectorsPerAllocationUnit		= FullSize.SectorsPerAllocationUnit;
	Information.BytesPerSector					= FullSize.BytesPerSector;

	if (Information.ActualTotalAllocationUnits > Information.ActualAvailableAllocationUnits) {
		Information.UsedAllocationUnits =
			Information.ActualTotalAllocationUnits -
			Information.ActualAvailableAllocationUnits;
	}

	//
	// NTFS can tell us the real size of the volume, regardless of quotas. This
	// request fails on other file systems and on network drives, which is not
	// an error.
	//

	if (DeviceIoControl(
		VolumeHandle,
		FSCTL_GET_NTFS_VOLUME_DATA,
		NULL,
		0,
		&NtfsData,
		sizeof(NtfsData),
		&BytesReturned,
		NULL) && BytesReturned >= sizeof(NtfsData)) {

		Information.ActualTotalAllocationUnits		= NtfsData.TotalClusters.QuadPart;
		Information.UsedAllocationUnits				= NtfsData.TotalClusters.QuadPart - NtfsData.FreeClusters.QuadPart;
		Information.TotalReservedAllocationUnits	= NtfsData.TotalReserved.QuadPart;
	}

	NtClose(VolumeHandle);

	//
	// The remaining fields describe storage pools and the "reserved storage"
	// feature. Neither exists on Windows 7, so zero is the actual amount.
	//

	*DiskSpaceInfo = Information;
	return S_OK;
}

KXBASEAPI HRESULT WINAPI GetDiskSpaceInformationA(
	IN	PCSTR					RootPath OPTIONAL,
	OUT	PDISK_SPACE_INFORMATION	DiskSpaceInfo)
{
	HRESULT Result;
	PWSTR RootPathWide;
	UINT CodePage;
	INT Cch;

	if (!RootPath) {
		return GetDiskSpaceInformationW(NULL, DiskSpaceInfo);
	}

	CodePage = AreFileApisANSI() ? CP_ACP : CP_OEMCP;
	Cch = MultiByteToWideChar(CodePage, 0, RootPath, -1, NULL, 0);

	if (Cch <= 0) {
		return KxBasepDiskSpaceError(GetLastError());
	}

	RootPathWide = SafeAlloc(WCHAR, Cch);
	if (!RootPathWide) {
		return KxBasepDiskSpaceError(ERROR_NOT_ENOUGH_MEMORY);
	}

	if (MultiByteToWideChar(CodePage, 0, RootPath, -1, RootPathWide, Cch) <= 0) {
		Result = KxBasepDiskSpaceError(GetLastError());
	} else {
		Result = GetDiskSpaceInformationW(RootPathWide, DiskSpaceInfo);
	}

	SafeFree(RootPathWide);
	return Result;
}
