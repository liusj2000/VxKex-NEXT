///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     comctl.c
//
// Abstract:
//
//     Redirects imports of TaskDialog and TaskDialogIndirect to KxCctl.dll.
//
//     These functions exist only in version 6 of comctl32.dll, which a program
//     gets if it has a manifest that asks for it. Without the manifest it gets
//     version 5.82, and it can't start.
//
//     comctl32 can't be added to the table in redirects.h, because then KxCctl
//     would replace version 6 in programs which work correctly. Therefore only
//     those imports are redirected which would certainly fail.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kexdllp.h"

#define TASKDIALOG_ORDINAL				344
#define TASKDIALOGINDIRECT_ORDINAL		345

//
// Find out whether TaskDialog or TaskDialogIndirect are imported. The import
// library in the Windows SDK imports them by ordinal. Version 5.82 has no
// functions with these ordinals.
//

STATIC BOOLEAN KexpImportsTaskDialog(
	IN	PVOID						ImageBase,
	IN	PIMAGE_IMPORT_DESCRIPTOR	ImportDescriptor)
{
	PIMAGE_THUNK_DATA Thunk;

	if (ImportDescriptor->OriginalFirstThunk) {
		Thunk = (PIMAGE_THUNK_DATA) RVA_TO_VA(ImageBase, ImportDescriptor->OriginalFirstThunk);
	} else if (ImportDescriptor->TimeDateStamp == 0) {
		Thunk = (PIMAGE_THUNK_DATA) RVA_TO_VA(ImageBase, ImportDescriptor->FirstThunk);
	} else {
		// Bound, and there is no other table that contains the names.
		return FALSE;
	}

	for (; Thunk->u1.AddressOfData; ++Thunk) {
		if (IMAGE_SNAP_BY_ORDINAL(Thunk->u1.Ordinal)) {
			ULONG Ordinal;

			Ordinal = (ULONG) IMAGE_ORDINAL(Thunk->u1.Ordinal);

			if (Ordinal == TASKDIALOG_ORDINAL || Ordinal == TASKDIALOGINDIRECT_ORDINAL) {
				return TRUE;
			}
		} else {
			PIMAGE_IMPORT_BY_NAME Import;

			Import = (PIMAGE_IMPORT_BY_NAME) RVA_TO_VA(ImageBase, Thunk->u1.AddressOfData);

			if (StringEqualA((PCSTR) Import->Name, "TaskDialog") ||
				StringEqualA((PCSTR) Import->Name, "TaskDialogIndirect")) {

				return TRUE;
			}
		}
	}

	return FALSE;
}

//
// Find out which version of comctl32 the DLL loader would use now. This takes
// into account the manifest of the EXE file, no matter whether it is a resource
// or a separate file. Version 5.82 also comes from the WinSxS directory, so it
// is necessary to look at the path.
//

STATIC BOOLEAN KexpComctl32Version6IsActive(
	VOID)
{
	NTSTATUS Status;
	UNICODE_STRING DllName;
	UNICODE_STRING StaticString;
	UNICODE_STRING DynamicString;
	UNICODE_STRING Pattern;
	PUNICODE_STRING FullDllName;
	WCHAR Buffer[MAX_PATH];
	BOOLEAN IsVersion6;
	ULONG Index;

	RtlInitConstantUnicodeString(&DllName, L"comctl32.dll");
	RtlInitConstantUnicodeString(&Pattern, L"common-controls_6595b64144ccf1df_6.");
	RtlInitEmptyUnicodeString(&StaticString, Buffer, sizeof(Buffer));
	RtlInitEmptyUnicodeString(&DynamicString, NULL, 0);
	FullDllName = NULL;

	Status = RtlDosApplyFileIsolationRedirection_Ustr(
		RTL_DOS_APPLY_FILE_REDIRECTION_USTR_FLAG_RESPECT_DOT_LOCAL,
		&DllName,
		NULL,
		&StaticString,
		&DynamicString,
		&FullDllName,
		NULL,
		NULL,
		NULL);

	if (Status == STATUS_SXS_KEY_NOT_FOUND || Status == STATUS_SXS_SECTION_NOT_FOUND) {
		// The file in the system32 directory is version 5.82.
		return FALSE;
	}

	if (!NT_SUCCESS(Status) || !FullDllName) {
		// We don't know. Don't touch the program in this case.
		KexLogWarningEvent(
			L"Unable to determine the version of comctl32.\r\n\r\n"
			L"NTSTATUS error code: %s",
			KexRtlNtStatusToString(Status));

		return TRUE;
	}

	IsVersion6 = FALSE;

	for (Index = 0; Index + Pattern.Length <= FullDllName->Length; Index += sizeof(WCHAR)) {
		UNICODE_STRING Part;

		Part.Buffer = (PWCHAR) RVA_TO_VA(FullDllName->Buffer, Index);
		Part.Length = Pattern.Length;
		Part.MaximumLength = Pattern.Length;

		if (RtlEqualUnicodeString(&Part, &Pattern, TRUE)) {
			IsVersion6 = TRUE;
			break;
		}
	}

	if (DynamicString.Buffer) {
		RtlFreeUnicodeString(&DynamicString);
	}

	return IsVersion6;
}

//
// Find out whether a DLL has a manifest of its own that mentions the common
// controls. The loader uses the manifest with the ID 2 for the static imports of
// a DLL. It isn't active yet when this function is called.
//

STATIC BOOLEAN KexpDllManifestMentionsCommonControls(
	IN	PVOID	ImageBase)
{
	STATIC CONST CHAR Pattern[] = "microsoft.windows.common-controls";
	NTSTATUS Status;
	LDR_RESOURCE_INFO ResourceInfo;
	PIMAGE_RESOURCE_DATA_ENTRY DataEntry;
	PCCHAR Manifest;
	ULONG Size;
	ULONG Index;
	ULONG Matched;

	ResourceInfo.Type = 24;		// RT_MANIFEST
	ResourceInfo.Name = 2;		// ISOLATIONAWARE_MANIFEST_RESOURCE_ID
	ResourceInfo.Language = 0;

	Status = LdrFindResource_U(ImageBase, &ResourceInfo, 3, &DataEntry);

	if (!NT_SUCCESS(Status)) {
		return FALSE;
	}

	Status = LdrAccessResource(ImageBase, DataEntry, (PPVOID) &Manifest, &Size);

	if (!NT_SUCCESS(Status)) {
		return TRUE;
	}

	//
	// Null bytes are skipped, so that UTF-16 is recognized as well. The first
	// character of the pattern occurs in it more than once, but no proper prefix
	// that is longer than one character does, so this simple search is correct.
	//

	for (Index = 0, Matched = 0; Index < Size; ++Index) {
		CHAR Character;

		Character = Manifest[Index];

		if (Character == '\0') {
			continue;
		}

		if (Character >= 'A' && Character <= 'Z') {
			Character += 'a' - 'A';
		}

		if (Character != Pattern[Matched]) {
			Matched = 0;
		}

		if (Character == Pattern[Matched]) {
			++Matched;

			if (Matched == ARRAYSIZE(Pattern) - 1) {
				return TRUE;
			}
		}
	}

	return FALSE;
}

//
// If an import descriptor refers to comctl32.dll and the import of TaskDialog or
// TaskDialogIndirect would fail, change the name of the DLL to kxcctl.dll, which
// has all functions of version 5.82 and these two.
//
// Returns TRUE if the name was changed.
//

KEXAPI BOOLEAN NTAPI KexRedirectTaskDialogImport(
	IN	PVOID						ImageBase,
	IN	PIMAGE_IMPORT_DESCRIPTOR	ImportDescriptor)
{
	NTSTATUS Status;
	PSTR DllName;
	PCSTR NewDllName;
	SIZE_T NewDllNameCb;
	PVOID BaseAddress;
	SIZE_T RegionSize;
	ULONG OldProtect;

	try {
		DllName = (PSTR) RVA_TO_VA(ImageBase, ImportDescriptor->Name);

		if (StringEqualIA(DllName, "comctl32.dll")) {
			NewDllName = "kxcctl.dll";
			NewDllNameCb = sizeof("kxcctl.dll");
		} else if (StringEqualIA(DllName, "comctl32")) {
			NewDllName = "kxcctl";
			NewDllNameCb = sizeof("kxcctl");
		} else {
			return FALSE;
		}

		if (!KexpImportsTaskDialog(ImageBase, ImportDescriptor) ||
			KexpComctl32Version6IsActive()) {

			return FALSE;
		}

		if (ImageBase != NtCurrentPeb()->ImageBaseAddress &&
			KexpDllManifestMentionsCommonControls(ImageBase)) {

			return FALSE;
		}

		BaseAddress = DllName;
		RegionSize = NewDllNameCb;

		Status = NtProtectVirtualMemory(
			NtCurrentProcess(),
			&BaseAddress,
			&RegionSize,
			PAGE_READWRITE,
			&OldProtect);

		if (!NT_SUCCESS(Status)) {
			KexLogErrorEvent(
				L"Failed to redirect the import of TaskDialog.\r\n\r\n"
				L"NTSTATUS error code: %s",
				KexRtlNtStatusToString(Status));

			return FALSE;
		}

		RtlCopyMemory(DllName, NewDllName, NewDllNameCb);

		NtProtectVirtualMemory(
			NtCurrentProcess(),
			&BaseAddress,
			&RegionSize,
			OldProtect,
			&OldProtect);
	} except (GetExceptionCode() == STATUS_ACCESS_VIOLATION) {
		return FALSE;
	}

	KexLogDetailEvent(L"Rewrote DLL import: comctl32 -> kxcctl (TaskDialog without a manifest for version 6)");
	return TRUE;
}
