///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     ftol2.c
//
// Abstract:
//
//     The x86 compiler calls _ftol2_sse to convert floating point numbers to
//     integers. It is a part of the C runtime library, which isn't linked.
//     MSVCRT.DLL exports _ftol2, which has the same calling convention and
//     gives the same results; the other one is merely faster.
//
//     The compiler doesn't allow this function to be defined in a file that is
//     compiled with /GL, so this file is compiled without it.
//
///////////////////////////////////////////////////////////////////////////////

#ifdef _M_IX86

extern void __cdecl _ftol2(
	void);

__declspec(naked) void __cdecl _ftol2_sse(
	void)
{
	__asm {
		jmp	_ftol2
	}
}

#endif
