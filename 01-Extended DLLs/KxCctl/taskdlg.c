///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     taskdlg.c
//
// Abstract:
//
//     TaskDialog and TaskDialogIndirect for programs which import them from
//     comctl32.dll without having a manifest for version 6 of the common
//     controls. Such programs get version 5.82, which doesn't contain them.
//
//     Windows 7 contains these functions in version 6. We load it with an
//     activation context of our own, and call the functions while the context is
//     active, because the dialog box needs it when it creates its controls.
//
//     The program itself must not notice that. In particular, windows which it
//     creates in its callback function must not become version 6 controls.
//
// Environment:
//
//     Win32 mode
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxcctlp.h"

typedef HRESULT (WINAPI *PFN_TASKDIALOG)(
	HWND, HINSTANCE, PCWSTR, PCWSTR, PCWSTR, TASKDIALOG_COMMON_BUTTON_FLAGS, PCWSTR, INT *);
typedef HRESULT (WINAPI *PFN_TASKDIALOGINDIRECT)(
	CONST TASKDIALOGCONFIG *, INT *, INT *, BOOL *);
typedef BOOL (WINAPI *PFN_SETWINDOWSUBCLASS)(
	HWND, SUBCLASSPROC, UINT_PTR, DWORD_PTR);
typedef BOOL (WINAPI *PFN_REMOVEWINDOWSUBCLASS)(
	HWND, SUBCLASSPROC, UINT_PTR);
typedef LRESULT (WINAPI *PFN_DEFSUBCLASSPROC)(
	HWND, UINT, WPARAM, LPARAM);

typedef struct _COMCTL6 {
	HANDLE						ActivationContext;
	PFN_TASKDIALOG				TaskDialog;
	PFN_TASKDIALOGINDIRECT		TaskDialogIndirect;
	PFN_SETWINDOWSUBCLASS		SetWindowSubclass;
	PFN_REMOVEWINDOWSUBCLASS	RemoveWindowSubclass;
	PFN_DEFSUBCLASSPROC			DefSubclassProc;
} TYPEDEF_TYPE_NAME(COMCTL6);

//
// A task dialog can have several pages, which are shown one after another (see
// TDM_NAVIGATE_PAGE). Each of them has its own callback function.
//

typedef struct _TASKDLG_PAGE {
	struct _TASKDLG_PAGE		*Next;
	struct _TASKDLG_CALL		*Call;
	PFTASKDIALOGCALLBACK		Callback;
	LONG_PTR					CallbackData;
} TYPEDEF_TYPE_NAME(TASKDLG_PAGE);

typedef struct _TASKDLG_CALL {
	PCCOMCTL6					Comctl6;
	HANDLE						CallerContext;
	BOOLEAN						Subclassed;
	PTASKDLG_PAGE				Pages;
} TYPEDEF_TYPE_NAME(TASKDLG_CALL);

STATIC PCCOMCTL6 volatile LoadedComctl6 = NULL;

//
// Load version 6 of comctl32. It is never unloaded.
//

STATIC HRESULT CctlLoadComctl6(
	OUT	PCCOMCTL6	*Comctl6Out)
{
	PCOMCTL6 Comctl6;
	ACTCTX Parameters;
	ULONG_PTR Cookie;
	HMODULE Module;
	HRESULT Result;
	PTEB Teb;
	BOOLEAN OldRewriteDll;

	*Comctl6Out = LoadedComctl6;

	if (*Comctl6Out) {
		return S_OK;
	}

	Comctl6 = SafeAlloc(COMCTL6, 1);

	if (!Comctl6) {
		return E_OUTOFMEMORY;
	}

	RtlZeroMemory(&Parameters, sizeof(Parameters));
	Parameters.cbSize			= sizeof(Parameters);
	Parameters.dwFlags			= ACTCTX_FLAG_HMODULE_VALID | ACTCTX_FLAG_RESOURCE_NAME_VALID;
	Parameters.hModule			= CctlDllHandle;
	Parameters.lpResourceName	= MAKEINTRESOURCE(COMCTL6_MANIFEST_ID);

	Comctl6->ActivationContext = CreateActCtx(&Parameters);

	if (Comctl6->ActivationContext == INVALID_HANDLE_VALUE) {
		Result = HRESULT_FROM_WIN32(GetLastError());
		KexLogErrorEvent(L"Failed to create the activation context for comctl32 version 6 (0x%08lx)", Result);
		SafeFree(Comctl6);
		return Result;
	}

	if (!ActivateActCtx(Comctl6->ActivationContext, &Cookie)) {
		Result = HRESULT_FROM_WIN32(GetLastError());
		ReleaseActCtx(Comctl6->ActivationContext);
		SafeFree(Comctl6);
		return Result;
	}

	Teb = NtCurrentTeb();
	OldRewriteDll = Teb->KexLdrShouldRewriteDll;
	Teb->KexLdrShouldRewriteDll = FALSE;
	Module = LoadLibrary(L"comctl32.dll");
	Result = Module ? S_OK : HRESULT_FROM_WIN32(GetLastError());
	Teb->KexLdrShouldRewriteDll = OldRewriteDll;

	DeactivateActCtx(0, Cookie);

	if (Module) {
		Comctl6->TaskDialog				= (PFN_TASKDIALOG) GetProcAddress(Module, "TaskDialog");
		Comctl6->TaskDialogIndirect		= (PFN_TASKDIALOGINDIRECT) GetProcAddress(Module, "TaskDialogIndirect");
		Comctl6->SetWindowSubclass		= (PFN_SETWINDOWSUBCLASS) GetProcAddress(Module, "SetWindowSubclass");
		Comctl6->RemoveWindowSubclass	= (PFN_REMOVEWINDOWSUBCLASS) GetProcAddress(Module, "RemoveWindowSubclass");
		Comctl6->DefSubclassProc		= (PFN_DEFSUBCLASSPROC) GetProcAddress(Module, "DefSubclassProc");

		if (!Comctl6->TaskDialog || !Comctl6->TaskDialogIndirect ||
			!Comctl6->SetWindowSubclass || !Comctl6->RemoveWindowSubclass || !Comctl6->DefSubclassProc) {

			Result = HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
		}
	}

	if (FAILED(Result)) {
		KexLogErrorEvent(L"Failed to load comctl32 version 6 (0x%08lx)", Result);

		if (Module) {
			FreeLibrary(Module);
		}

		ReleaseActCtx(Comctl6->ActivationContext);
		SafeFree(Comctl6);
		return Result;
	}

	*Comctl6Out = (PCCOMCTL6) InterlockedCompareExchangePointer(
		(PVOID volatile *) &LoadedComctl6,
		Comctl6,
		NULL);

	if (*Comctl6Out) {
		// Another thread was faster.
		FreeLibrary(Module);
		ReleaseActCtx(Comctl6->ActivationContext);
		SafeFree(Comctl6);
	} else {
		*Comctl6Out = Comctl6;
	}

	return S_OK;
}

STATIC HRESULT CALLBACK CctlTaskDialogCallback(
	IN	HWND		Window,
	IN	UINT		Notification,
	IN	WPARAM		WParam,
	IN	LPARAM		LParam,
	IN	LONG_PTR	CallbackData);

//
// Prepare a copy of a configuration whose callback function goes through
// CctlTaskDialogCallback.
//

STATIC BOOLEAN CctlAddPage(
	IN		PTASKDLG_CALL		Call,
	IN OUT	TASKDIALOGCONFIG	*Configuration)
{
	PTASKDLG_PAGE Page;

	Page = SafeAlloc(TASKDLG_PAGE, 1);

	if (!Page) {
		return FALSE;
	}

	Page->Next			= Call->Pages;
	Page->Call			= Call;
	Page->Callback		= Configuration->pfCallback;
	Page->CallbackData	= Configuration->lpCallbackData;
	Call->Pages			= Page;

	Configuration->pfCallback		= CctlTaskDialogCallback;
	Configuration->lpCallbackData	= (LONG_PTR) Page;
	return TRUE;
}

STATIC LRESULT CALLBACK CctlTaskDialogSubclassProc(
	IN	HWND		Window,
	IN	UINT		Message,
	IN	WPARAM		WParam,
	IN	LPARAM		LParam,
	IN	UINT_PTR	SubclassId,
	IN	DWORD_PTR	Reference)
{
	PTASKDLG_CALL Call;
	CONST TASKDIALOGCONFIG *Configuration;
	TASKDIALOGCONFIG NewConfiguration;

	Call = (PTASKDLG_CALL) Reference;

	if (Message == TDM_NAVIGATE_PAGE) {
		Configuration = (CONST TASKDIALOGCONFIG *) LParam;

		if (Configuration && Configuration->cbSize == sizeof(*Configuration) && Configuration->pfCallback) {
			NewConfiguration = *Configuration;

			if (CctlAddPage(Call, &NewConfiguration)) {
				return Call->Comctl6->DefSubclassProc(Window, Message, WParam, (LPARAM) &NewConfiguration);
			}
		}
	} else if (Message == WM_NCDESTROY) {
		Call->Comctl6->RemoveWindowSubclass(Window, CctlTaskDialogSubclassProc, SubclassId);
	}

	return Call->Comctl6->DefSubclassProc(Window, Message, WParam, LParam);
}

//
// Call the callback function of the program with the activation context that was
// active when the program called TaskDialogIndirect.
//

STATIC HRESULT CALLBACK CctlTaskDialogCallback(
	IN	HWND		Window,
	IN	UINT		Notification,
	IN	WPARAM		WParam,
	IN	LPARAM		LParam,
	IN	LONG_PTR	CallbackData)
{
	PTASKDLG_PAGE Page;
	PTASKDLG_CALL Call;
	ULONG_PTR Cookie;
	HRESULT Result;

	Page = (PTASKDLG_PAGE) CallbackData;
	Call = Page->Call;

	if (!Call->Subclassed) {
		Call->Subclassed = TRUE;
		Call->Comctl6->SetWindowSubclass(
			Window,
			CctlTaskDialogSubclassProc,
			(UINT_PTR) CctlDllHandle,
			(DWORD_PTR) Call);
	}

	// NULL stands for the default activation context of the process.
	if (!ActivateActCtx(Call->CallerContext, &Cookie)) {
		return Page->Callback(Window, Notification, WParam, LParam, Page->CallbackData);
	}

	try {
		Result = Page->Callback(Window, Notification, WParam, LParam, Page->CallbackData);
	} finally {
		DeactivateActCtx(0, Cookie);
	}

	return Result;
}

KXCCTLAPI HRESULT WINAPI Ext_TaskDialogIndirect(
	IN	CONST TASKDIALOGCONFIG	*Configuration,
	OUT	INT						*Button OPTIONAL,
	OUT	INT						*RadioButton OPTIONAL,
	OUT	BOOL					*VerificationFlagChecked OPTIONAL)
{
	PCCOMCTL6 Comctl6;
	TASKDLG_CALL Call;
	TASKDIALOGCONFIG NewConfiguration;
	ULONG_PTR Cookie;
	HRESULT Result;

	Result = CctlLoadComctl6(&Comctl6);

	if (FAILED(Result)) {
		return Result;
	}

	RtlZeroMemory(&Call, sizeof(Call));
	Call.Comctl6 = Comctl6;

	// Invalid configurations are left to the original function.
	if (Configuration && Configuration->cbSize == sizeof(*Configuration) && Configuration->pfCallback) {
		if (!GetCurrentActCtx(&Call.CallerContext)) {
			Call.CallerContext = NULL;
		}

		NewConfiguration = *Configuration;

		if (!CctlAddPage(&Call, &NewConfiguration)) {
			Result = E_OUTOFMEMORY;
			goto Exit;
		}

		Configuration = &NewConfiguration;
	}

	if (!ActivateActCtx(Comctl6->ActivationContext, &Cookie)) {
		Result = HRESULT_FROM_WIN32(GetLastError());
		goto Exit;
	}

	try {
		Result = Comctl6->TaskDialogIndirect(
			Configuration,
			Button,
			RadioButton,
			VerificationFlagChecked);
	} finally {
		DeactivateActCtx(0, Cookie);
	}

Exit:
	while (Call.Pages) {
		PTASKDLG_PAGE Page;

		Page = Call.Pages;
		Call.Pages = Page->Next;
		SafeFree(Page);
	}

	if (Call.CallerContext) {
		ReleaseActCtx(Call.CallerContext);
	}

	return Result;
}

KXCCTLAPI HRESULT WINAPI Ext_TaskDialog(
	IN	HWND							OwnerWindow OPTIONAL,
	IN	HINSTANCE						Instance OPTIONAL,
	IN	PCWSTR							WindowTitle OPTIONAL,
	IN	PCWSTR							MainInstruction OPTIONAL,
	IN	PCWSTR							Content OPTIONAL,
	IN	TASKDIALOG_COMMON_BUTTON_FLAGS	CommonButtons,
	IN	PCWSTR							Icon OPTIONAL,
	OUT	INT								*Button OPTIONAL)
{
	PCCOMCTL6 Comctl6;
	ULONG_PTR Cookie;
	HRESULT Result;

	Result = CctlLoadComctl6(&Comctl6);

	if (FAILED(Result)) {
		return Result;
	}

	if (!ActivateActCtx(Comctl6->ActivationContext, &Cookie)) {
		return HRESULT_FROM_WIN32(GetLastError());
	}

	try {
		Result = Comctl6->TaskDialog(
			OwnerWindow,
			Instance,
			WindowTitle,
			MainInstruction,
			Content,
			CommonButtons,
			Icon,
			Button);
	} finally {
		DeactivateActCtx(0, Cookie);
	}

	return Result;
}
