@echo off
rem Builds win7-redirect-test.c for x64 and Win32.
rem Start it through WMI (Win32_Process.Create), like win7-missing-api-build.cmd.
rem Results are written to test\win7-missing-api\redirect-x64 and redirect-Win32.
rem Run the programs from a program for which VxKex is enabled. Their names must not
rem contain "install": Windows would ask for administrator rights for the 32-bit one.

setlocal
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "OUT=%ROOT%\test\win7-missing-api"
if not exist "%OUT%" mkdir "%OUT%"
del /q "%OUT%\redirect-done.txt" 2>nul
cd /d "%ROOT%"
call :platform x64 x64
if errorlevel 1 goto failed
call :platform x86 Win32
if errorlevel 1 goto failed
echo success> "%OUT%\redirect-done.txt"
exit /b 0

:failed
echo failed> "%OUT%\redirect-done.txt"
exit /b 1

:platform
setlocal
call "C:\Program Files\Microsoft SDKs\Windows\v7.1\Bin\SetEnv.cmd" /%1 /Release > nul 2>&1
set "DIR=%OUT%\redirect-%2"
rem The stubs have the names of system DLLs, so they must not lie beside the program.
if not exist "%DIR%\stubs" mkdir "%DIR%\stubs"
call :build > "%DIR%\compile.log" 2>&1
exit /b %errorlevel%

:build
call :stub KERNEL32 kernel32 IsNativeVhdBoot GetDiskSpaceInformationW CheckTokenCapability || exit /b 1
call :stub USER32 user32 SetThreadDpiHostingBehavior GetThreadDpiHostingBehavior GetWindowDpiHostingBehavior SetDialogDpiChangeBehavior GetDialogDpiChangeBehavior InheritWindowMonitor || exit /b 1
call :stub SHCORE shcore CreateRandomAccessStreamOnFile || exit /b 1
call :stub PDF windows.data.pdf PdfCreateRenderer || exit /b 1
set "S=%DIR%\stubs"
cl /nologo /W3 /MT /D_UNICODE /DUNICODE /Fo"%DIR%\test.obj" /Fe"%DIR%\redirect.exe" test\win7-redirect-test.c "%S%\kernel32.lib" "%S%\user32.lib" "%S%\shcore.lib" "%S%\windows.data.pdf.lib" d3d11.lib comctl32.lib ole32.lib advapi32.lib uuid.lib user32.lib kernel32.lib /link /MANIFEST:NO
exit /b %errorlevel%

:stub
set "DEF=%DIR%\stubs\%2.def"
> "%DEF%" echo EXPORTS
set "DEFINE=%1"
set "NAME=%2"
:export
if not "%3"=="" (
	>> "%DEF%" echo %3
	shift /3
	goto export
)
cl /nologo /W3 /LD /MT /DSTUB_%DEFINE% /Fo"%DIR%\stubs\%NAME%.obj" /Fe"%DIR%\stubs\%NAME%.dll" test\win7-redirect-test.c /link /DEF:"%DEF%" /IMPLIB:"%DIR%\stubs\%NAME%.lib" /MANIFEST:NO
exit /b %errorlevel%
