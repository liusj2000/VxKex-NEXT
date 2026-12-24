///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     cookies.c
//
// Abstract:
//
//     InternetGetCookieEx2 and InternetFreeCookies (Windows 8.1).
//
//     The names and values come from InternetGetCookieEx, which applies the
//     rules for domain, path, zone and secure connections. It doesn't return the
//     other attributes. Those of persistent cookies are read from the cookie
//     files, which WinINet lists in its cache. A cookie without a file is a
//     session cookie: its domain and path are unknown and stay NULL, which the
//     documentation of INTERNET_COOKIE2 allows.
//
// Revision History:
//
//     liusj                25-Dec-2026  Initial creation.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxinetp.h"

typedef struct _INTERNET_COOKIE2 {
	PWSTR		pwszName;
	PWSTR		pwszValue;
	PWSTR		pwszDomain;
	PWSTR		pwszPath;
	DWORD		dwFlags;
	FILETIME	ftExpires;
	BOOL		fExpiresSet;
} TYPEDEF_TYPE_NAME(INTERNET_COOKIE2);

#define COOKIE_IS_SECURE			0x00000001
#define COOKIE_IS_SESSION			0x00000002
#define COOKIE_THIRD_PARTY			0x00000010
#define COOKIE_IS_RESTRICTED		0x00000200
#define COOKIE_NON_SCRIPT			0x00001000
#define COOKIE_HTTPONLY				0x00002000
#define COOKIE_HOST_ONLY			0x00004000
#define COOKIE_HOST_ONLY_APPLIED	0x00008000
#define COOKIE_RESTRICTED_ZONE		0x00020000

#define COOKIE_FILE_FLAGS (COOKIE_IS_SECURE | COOKIE_IS_RESTRICTED | COOKIE_HTTPONLY | \
						   COOKIE_HOST_ONLY | COOKIE_HOST_ONLY_APPLIED)

#define COOKIE_FILE_MAX_SIZE		(1024 * 1024)
#define COOKIE_FILE_LINES			9

//
// Returns "name=value; name2=value2", allocated from the process heap.
//
STATIC ULONG GetCookieData(
	IN	PCWSTR	Url,
	IN	PCWSTR	CookieName OPTIONAL,
	IN	ULONG	Flags,
	OUT	PPWSTR	CookieData)
{
	ULONG Cch;
	ULONG Attempt;

	*CookieData = NULL;
	Cch = 2048;

	// Cookies can be added between two calls.
	for (Attempt = 0; Attempt < 8; ++Attempt) {
		PWSTR Buffer;
		ULONG Size;
		ULONG Error;

		Buffer = SafeAlloc(WCHAR, Cch + 1);
		if (Buffer == NULL) {
			return ERROR_NOT_ENOUGH_MEMORY;
		}

		Size = Cch;

		if (InternetGetCookieExW(Url, CookieName, Buffer, &Size, Flags, NULL)) {
			Buffer[Cch] = '\0';
			*CookieData = Buffer;
			return ERROR_SUCCESS;
		}

		Error = GetLastError();
		SafeFree(Buffer);

		if (Error != ERROR_INSUFFICIENT_BUFFER && Error != ERROR_MORE_DATA) {
			return Error;
		}

		Cch = max(Size, Cch) * 2;
	}

	return ERROR_INSUFFICIENT_BUFFER;
}

//
// Splits off the next cookie. Returns NULL at the end of the data.
//
STATIC PWSTR NextCookie(
	IN OUT	PPWSTR	Position)
{
	PWSTR Start;
	PWSTR End;

	Start = *Position;

	while (*Start == ';' || *Start == ' ') {
		++Start;
	}

	if (*Start == '\0') {
		return NULL;
	}

	End = Start;

	while (*End != '\0' && !(End[0] == ';' && (End[1] == ' ' || End[1] == '\0'))) {
		++End;
	}

	if (*End != '\0') {
		*End++ = '\0';
	}

	*Position = End;
	return Start;
}

//
// If Cookie is one of the cookies in CookieData ("name=value; name2=value2"),
// returns TRUE.
//
STATIC BOOLEAN ContainsCookie(
	IN	PCWSTR	CookieData OPTIONAL,
	IN	PCWSTR	Cookie)
{
	SIZE_T Cch;
	PCWSTR Position;

	if (CookieData == NULL) {
		return FALSE;
	}

	Cch = wcslen(Cookie);
	Position = CookieData;

	until (Position == NULL) {
		if (wcsncmp(Position, Cookie, Cch) == 0 &&
			(Position[Cch] == '\0' || (Position[Cch] == ';' && (Position[Cch + 1] == ' ' || Position[Cch + 1] == '\0')))) {
			return TRUE;
		}

		// Go to the next cookie.
		Position = wcschr(Position, ';');

		if (Position != NULL) {
			++Position;

			if (*Position == ' ') {
				++Position;
			}
		}
	}

	return FALSE;
}

//
// DomainAndPath is, for example, "example.com/shop/".
//
STATIC BOOLEAN CookieAppliesToUrl(
	IN	PCWSTR	DomainAndPath,
	IN	PCWSTR	Host,
	IN	PCWSTR	UrlPath)
{
	PCWSTR Path;
	SIZE_T CchDomain;
	SIZE_T CchHost;
	SIZE_T CchPath;

	Path = wcschr(DomainAndPath, '/');
	if (Path == NULL) {
		return FALSE;
	}

	CchDomain = Path - DomainAndPath;
	CchHost = wcslen(Host);

	if (CchDomain == 0 || CchDomain > CchHost) {
		return FALSE;
	}

	if (_wcsnicmp(Host + CchHost - CchDomain, DomainAndPath, CchDomain) != 0) {
		return FALSE;
	}

	if (CchDomain != CchHost && DomainAndPath[0] != '.' && Host[CchHost - CchDomain - 1] != '.') {
		return FALSE;
	}

	CchPath = wcslen(Path);

	if (CchPath > 1 && Path[CchPath - 1] == '/') {
		--CchPath;
	}

	return _wcsnicmp(UrlPath, Path, CchPath) == 0;
}

//
// Reads a cookie file as text. The caller frees the result.
//
STATIC PWSTR ReadCookieFile(
	IN	PCWSTR	FileName)
{
	HANDLE File;
	ULONG Size;
	ULONG Read;
	PSTR Bytes;
	PWSTR Text;
	INT Cch;

	File = CreateFileW(
		FileName,
		GENERIC_READ,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		NULL,
		OPEN_EXISTING,
		0,
		NULL);

	if (File == INVALID_HANDLE_VALUE) {
		return NULL;
	}

	Bytes = NULL;
	Text = NULL;
	Read = 0;
	Size = GetFileSize(File, NULL);

	if (Size != 0 && Size <= COOKIE_FILE_MAX_SIZE) {
		Bytes = SafeAlloc(CHAR, Size);
	}

	if (Bytes != NULL && ReadFile(File, Bytes, Size, &Read, NULL) && Read != 0) {
		Text = SafeAlloc(WCHAR, Read + 1);

		if (Text != NULL) {
			Cch = MultiByteToWideChar(CP_ACP, 0, Bytes, Read, Text, Read);
			Text[Cch] = '\0';
		}
	}

	CloseHandle(File);

	if (Bytes != NULL) {
		SafeFree(Bytes);
	}

	return Text;
}

//
// A cookie file is a list of records of nine lines each: name, value, domain and
// path, flags, expiry time (low and high part), creation time (low and high part)
// and "*". Cookies which have the attributes of one of the records are completed.
//
STATIC VOID ApplyCookieFile(
	IN		PWSTR				Text,
	IN		PCWSTR				Host,
	IN		PCWSTR				UrlPath,
	IN OUT	PINTERNET_COOKIE2	Cookies,
	IN		ULONG				Count)
{
	PWSTR Position;

	Position = Text;

	until (*Position == '\0') {
		PWSTR Line[COOKIE_FILE_LINES];
		ULONG Index;

		for (Index = 0; Index < COOKIE_FILE_LINES; ++Index) {
			PWSTR End;

			if (*Position == '\0') {
				return;
			}

			Line[Index] = Position;
			End = wcschr(Position, '\n');

			if (End == NULL) {
				Position += wcslen(Position);
			} else {
				Position = End + 1;
				*End = '\0';

				if (End > Line[Index] && End[-1] == '\r') {
					End[-1] = '\0';
				}
			}
		}

		if (Line[8][0] != '*' || !CookieAppliesToUrl(Line[2], Host, UrlPath)) {
			continue;
		}

		for (Index = 0; Index < Count; ++Index) {
			PINTERNET_COOKIE2 Cookie;
			PWSTR Path;
			SIZE_T CchLocation;

			Cookie = &Cookies[Index];

			if (Cookie->fExpiresSet ||
				!StringEqual(Cookie->pwszName ? Cookie->pwszName : L"", Line[0]) ||
				!StringEqual(Cookie->pwszValue ? Cookie->pwszValue : L"", Line[1])) {
				continue;
			}

			// The domain and the path go into one allocation: "domain\0/path\0".
			CchLocation = wcslen(Line[2]);
			Cookie->pwszDomain = SafeAlloc(WCHAR, CchLocation + 2);

			if (Cookie->pwszDomain == NULL) {
				return;
			}

			Path = wcschr(Line[2], '/');
			CopyMemory(Cookie->pwszDomain, Line[2], (Path - Line[2]) * sizeof(WCHAR));
			Cookie->pwszDomain[Path - Line[2]] = '\0';
			Cookie->pwszPath = Cookie->pwszDomain + (Path - Line[2]) + 1;
			CopyMemory(Cookie->pwszPath, Path, (wcslen(Path) + 1) * sizeof(WCHAR));

			Cookie->dwFlags &= ~COOKIE_IS_SESSION;
			Cookie->dwFlags |= wcstoul(Line[3], NULL, 10) & COOKIE_FILE_FLAGS;
			Cookie->ftExpires.dwLowDateTime = wcstoul(Line[4], NULL, 10);
			Cookie->ftExpires.dwHighDateTime = wcstoul(Line[5], NULL, 10);
			Cookie->fExpiresSet = TRUE;
			break;
		}
	}
}

STATIC VOID AddAttributesFromFiles(
	IN		PCWSTR				Url,
	IN OUT	PINTERNET_COOKIE2	Cookies,
	IN		ULONG				Count)
{
	WCHAR Host[INTERNET_MAX_HOST_NAME_LENGTH + 1];
	WCHAR UrlPath[INTERNET_MAX_PATH_LENGTH + 1];
	URL_COMPONENTSW Components;
	LPINTERNET_CACHE_ENTRY_INFOW Entry;
	HANDLE Find;
	ULONG Allocated;

	ZeroMemory(&Components, sizeof(Components));
	Components.dwStructSize = sizeof(Components);
	Components.lpszHostName = Host;
	Components.dwHostNameLength = ARRAYSIZE(Host);
	Components.lpszUrlPath = UrlPath;
	Components.dwUrlPathLength = ARRAYSIZE(UrlPath);

	if (!InternetCrackUrlW(Url, 0, 0, &Components)) {
		return;
	}

	if (UrlPath[0] == '\0') {
		StringCchCopy(UrlPath, ARRAYSIZE(UrlPath), L"/");
	}

	Allocated = 8192;
	Entry = (LPINTERNET_CACHE_ENTRY_INFOW) SafeAlloc(BYTE, Allocated);
	Find = NULL;

	while (Entry != NULL) {
		ULONG Size;
		BOOL Success;

		Size = Allocated;
		Entry->dwStructSize = sizeof(*Entry);

		if (Find == NULL) {
			Find = FindFirstUrlCacheEntryW(L"cookie:", Entry, &Size);
			Success = (Find != NULL);
		} else {
			Success = FindNextUrlCacheEntryW(Find, Entry, &Size);
		}

		if (Success) {
			if (Entry->lpszLocalFileName != NULL) {
				PWSTR Text;

				Text = ReadCookieFile(Entry->lpszLocalFileName);

				if (Text != NULL) {
					ApplyCookieFile(Text, Host, UrlPath, Cookies, Count);
					SafeFree(Text);
				}
			}
		} else {
			if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || Size <= Allocated) {
				break;
			}

			SafeFree(Entry);
			Allocated = Size;
			Entry = (LPINTERNET_CACHE_ENTRY_INFOW) SafeAlloc(BYTE, Allocated);
		}
	}

	if (Find != NULL) {
		FindCloseUrlCache(Find);
	}

	if (Entry != NULL) {
		SafeFree(Entry);
	}
}

KXINETAPI VOID WINAPI InternetFreeCookies(
	IN	PINTERNET_COOKIE2	Cookies OPTIONAL,
	IN	ULONG				Count)
{
	ULONG Index;

	if (Cookies == NULL) {
		return;
	}

	for (Index = 0; Index < Count; ++Index) {
		// The value is in the allocation of the name, and the path is in that of
		// the domain. A cookie without a name has only a value.
		PWSTR NameAndValue;

		NameAndValue = Cookies[Index].pwszName ? Cookies[Index].pwszName : Cookies[Index].pwszValue;

		if (NameAndValue != NULL) {
			SafeFree(NameAndValue);
		}

		if (Cookies[Index].pwszDomain != NULL) {
			SafeFree(Cookies[Index].pwszDomain);
		}
	}

	SafeFree(Cookies);
}

KXINETAPI ULONG WINAPI InternetGetCookieEx2(
	IN	PCWSTR				Url,
	IN	PCWSTR				CookieName OPTIONAL,
	IN	ULONG				Flags,
	OUT	PINTERNET_COOKIE2	*Cookies,
	OUT	PULONG				CookieCount)
{
	PINTERNET_COOKIE2 Array;
	PWSTR ScriptData;
	PWSTR AllData;
	PWSTR Position;
	PWSTR Item;
	ULONG QueryFlags;
	ULONG Capacity;
	ULONG Count;
	ULONG Error;

	if (Cookies != NULL) {
		*Cookies = NULL;
	}

	if (CookieCount != NULL) {
		*CookieCount = 0;
	}

	if (Url == NULL || Cookies == NULL || CookieCount == NULL) {
		return ERROR_INVALID_PARAMETER;
	}

	// SameSite cookies are not known to WinINet in Windows 7, so the flag which
	// excludes them makes no difference.
	QueryFlags = Flags & (COOKIE_THIRD_PARTY | COOKIE_RESTRICTED_ZONE);
	AllData = NULL;

	Error = GetCookieData(Url, CookieName, QueryFlags, &ScriptData);
	if (Error != ERROR_SUCCESS && Error != ERROR_NO_MORE_ITEMS) {
		return Error;
	}

	if (Flags & COOKIE_NON_SCRIPT) {
		// This returns the HTTP-only cookies and the others.
		Error = GetCookieData(Url, CookieName, QueryFlags | COOKIE_HTTPONLY, &AllData);

		if (Error != ERROR_SUCCESS && Error != ERROR_NO_MORE_ITEMS) {
			if (ScriptData != NULL) {
				SafeFree(ScriptData);
			}

			return Error;
		}
	}

	Error = ERROR_SUCCESS;
	Array = NULL;
	Count = 0;
	Capacity = 1;
	Position = AllData ? AllData : ScriptData;

	if (Position == NULL) {
		// No cookies.
		return ERROR_SUCCESS;
	}

	for (Item = Position; *Item != '\0'; ++Item) {
		if (*Item == ';') {
			++Capacity;
		}
	}

	Array = SafeAlloc(INTERNET_COOKIE2, Capacity);
	if (Array == NULL) {
		Error = ERROR_NOT_ENOUGH_MEMORY;
		goto Exit;
	}

	ZeroMemory(Array, Capacity * sizeof(*Array));

	while ((Item = NextCookie(&Position)) != NULL) {
		PWSTR Copy;
		PWSTR Equals;
		SIZE_T Cch;

		Cch = wcslen(Item) + 1;
		Copy = SafeAlloc(WCHAR, Cch);
		if (Copy == NULL) {
			Error = ERROR_NOT_ENOUGH_MEMORY;
			goto Exit;
		}

		CopyMemory(Copy, Item, Cch * sizeof(WCHAR));
		Array[Count].dwFlags = COOKIE_IS_SESSION;

		if (AllData != NULL && !ContainsCookie(ScriptData, Item)) {
			Array[Count].dwFlags |= COOKIE_HTTPONLY;
		}

		Equals = wcschr(Copy, '=');

		if (Equals == NULL) {
			Array[Count].pwszValue = Copy;
		} else {
			*Equals = '\0';
			Array[Count].pwszName = Copy;
			Array[Count].pwszValue = Equals + 1;
		}

		++Count;
	}

	if (Count != 0) {
		AddAttributesFromFiles(Url, Array, Count);
		*Cookies = Array;
		*CookieCount = Count;
		Array = NULL;
	}

Exit:
	if (Array != NULL) {
		InternetFreeCookies(Array, Count);
	}

	if (AllData != NULL) {
		SafeFree(AllData);
	}

	if (ScriptData != NULL) {
		SafeFree(ScriptData);
	}

	return Error;
}
