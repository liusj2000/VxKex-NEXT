@echo off
rem Builds VxKex (Release), then builds and runs win7-missing-api-test,
rem win7-pdf-test, win7-taskdlg-test, webview2-api-test,
rem win7-token-test, win7-apiset-test and skydive-api-test.
rem
rem Usage: win7-missing-api-build.cmd [all ^| test ^| project folder names...]
rem   all    build the whole solution first (default)
rem   test   build only the test program
rem   names  build only these projects, for example: KexDll KxBase KxUser
rem
rem Start it through WMI (Win32_Process.Create). Otherwise the installed VxKex
rem is injected into the compiler and the test process.
rem Results are written to test\win7-missing-api\.

setlocal
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "OUT=%ROOT%\test\win7-missing-api"
set "WHAT=%*"
if "%WHAT%"=="" set "WHAT=all"
if not exist "%OUT%" mkdir "%OUT%"
del /q "%OUT%\*.log" "%OUT%\*.exit" "%OUT%\done.txt" 2>nul
cd /d "%ROOT%"
call :platform x64 x64 "%ROOT%\x64\Release"
if errorlevel 1 goto failed
call :platform x86 Win32 "%ROOT%\Release"
if errorlevel 1 goto failed
echo success> "%OUT%\done.txt"
exit /b 0

:failed
echo failed> "%OUT%\done.txt"
exit /b 1

:platform
setlocal
call "C:\Program Files\Microsoft SDKs\Windows\v7.1\Bin\SetEnv.cmd" /%1 /Release > "%OUT%\env-%2.log" 2>&1
set VxKex_NEXT_Platform_Toolset=Windows7.1SDK
set _CL_=/MP1
set "MSB=C:\Windows\Microsoft.NET\Framework64\v4.0.30319\MSBuild.exe"
set "OPTS=/p:Configuration=Release /p:Platform=%2 /p:PlatformToolset=Windows7.1SDK /p:TrackFileAccess=false /m:1 /nologo /v:n"
if /i "%WHAT%"=="test" goto test
if /i "%WHAT%"=="all" goto all
for %%P in (%WHAT%) do (
	set "PROJECT=01-Extended DLLs\%%P\%%P.vcxproj"
	if exist "%%P\%%P.vcxproj" set "PROJECT=%%P\%%P.vcxproj"
	call :project %2
	if errorlevel 1 exit /b 1
)
goto test
:project
"%MSB%" "%PROJECT%" "/p:SolutionDir=%ROOT%\\" %OPTS% < nul >> "%OUT%\build-%1.log" 2>&1
exit /b %errorlevel%
:all
"%MSB%" VxKex.sln %OPTS% < nul > "%OUT%\build-%2.log" 2>&1
if errorlevel 1 exit /b 1
:test
cl /nologo /W3 /MT /D_UNICODE /DUNICODE /Fo"%OUT%\test-%2.obj" /Fe"%OUT%\test-%2.exe" test\win7-missing-api-test.c user32.lib advapi32.lib ole32.lib uuid.lib > "%OUT%\compile-%2.log" 2>&1
if errorlevel 1 exit /b 1
"%OUT%\test-%2.exe" %3 > "%OUT%\test-%2.log" 2>&1
> "%OUT%\test-%2.exit" echo %errorlevel%
rem Windows.Data.Pdf loads the PDF engine from the directory of KxPdf.dll.
if "%2"=="x64" (set "BITS=x64") else (set "BITS=x86")
copy /y "02-Prebuilt DLLs\%BITS%\kexpdfium.dll" %3 >nul
if errorlevel 1 exit /b 1
cl /nologo /W3 /MT /D_UNICODE /DUNICODE /Fo"%OUT%\pdf-%2.obj" /Fe"%OUT%\pdf-%2.exe" test\win7-pdf-test.c user32.lib advapi32.lib ole32.lib uuid.lib d2d1.lib windowscodecs.lib psapi.lib > "%OUT%\compile-pdf-%2.log" 2>&1
if errorlevel 1 exit /b 1
"%OUT%\pdf-%2.exe" %3 %VXKEX_TEST_PDF% > "%OUT%\pdf-%2.log" 2>&1
> "%OUT%\pdf-%2.exit" echo %errorlevel%
call :taskdlg %2 %3 > "%OUT%\compile-taskdlg-%2.log" 2>&1
if errorlevel 1 exit /b 1
"%OUT%\taskdlg-%2\taskdlg.exe" %3 > "%OUT%\taskdlg-%2.log" 2>&1
> "%OUT%\taskdlg-%2.exit" echo %errorlevel%
cl /nologo /W3 /MT /D_UNICODE /DUNICODE /Fo"%OUT%\webview2-%2.obj" /Fe"%OUT%\webview2-%2.exe" test\webview2-api-test.c user32.lib wininet.lib ncrypt.lib powrprof.lib > "%OUT%\compile-webview2-%2.log" 2>&1
if errorlevel 1 exit /b 1
rem A program in a directory with a low integrity label (see icacls) runs with few
rem rights: it can't change the power plan, write to %%TEMP%% or start a logon.
copy /y "%OUT%\webview2-%2.exe" "%TEMP%\webview2-api-test-%2.exe" >nul
"%TEMP%\webview2-api-test-%2.exe" %3 > "%OUT%\webview2-%2.log" 2>&1
> "%OUT%\webview2-%2.exit" echo %errorlevel%
del "%TEMP%\webview2-api-test-%2.exe"
cl /nologo /W3 /MT /D_UNICODE /DUNICODE /Fo"%OUT%\token-%2.obj" /Fe"%OUT%\token-%2.exe" test\win7-token-test.c user32.lib advapi32.lib > "%OUT%\compile-token-%2.log" 2>&1
if errorlevel 1 exit /b 1
"%OUT%\token-%2.exe" %3 > "%OUT%\token-%2.log" 2>&1
> "%OUT%\token-%2.exit" echo %errorlevel%
cl /nologo /W3 /MT /D_UNICODE /DUNICODE /Fo"%OUT%\apiset-%2.obj" /Fe"%OUT%\apiset-%2.exe" test\win7-apiset-test.cpp user32.lib advapi32.lib > "%OUT%\compile-apiset-%2.log" 2>&1
if errorlevel 1 exit /b 1
copy /y "%OUT%\apiset-%2.exe" "%TEMP%\win7-apiset-test-%2.exe" >nul
"%TEMP%\win7-apiset-test-%2.exe" %3 > "%OUT%\apiset-%2.log" 2>&1
> "%OUT%\apiset-%2.exit" echo %errorlevel%
del "%TEMP%\win7-apiset-test-%2.exe"
cl /nologo /W3 /MT /D_UNICODE /DUNICODE /Fo"%OUT%\skydive-%2.obj" /Fe"%OUT%\skydive-%2.exe" test\skydive-api-test.c user32.lib gdi32.lib ole32.lib mfplat.lib mfuuid.lib > "%OUT%\compile-skydive-%2.log" 2>&1
if errorlevel 1 exit /b 1
"%OUT%\skydive-%2.exe" %3 > "%OUT%\skydive-%2.log" 2>&1
> "%OUT%\skydive-%2.exit" echo %errorlevel%
rem The same for a console program without user32.
cl /nologo /W3 /MT /DCONSOLE_ONLY /D_UNICODE /DUNICODE /Fo"%OUT%\skydive-console-%2.obj" /Fe"%OUT%\skydive-console-%2.exe" test\skydive-api-test.c > "%OUT%\compile-skydive-console-%2.log" 2>&1
if errorlevel 1 exit /b 1
"%OUT%\skydive-console-%2.exe" %3 > "%OUT%\skydive-console-%2.log" 2>&1
> "%OUT%\skydive-console-%2.exit" echo %errorlevel%
exit /b 0
:taskdlg
rem The test program, and helper files which import TaskDialog in various ways.
set "DLG=%OUT%\taskdlg-%1"
if not exist "%DLG%" mkdir "%DLG%"
set "CC=cl /nologo /W3 /MT /D_UNICODE /DUNICODE /Fo%DLG%\ test\win7-taskdlg-test.c"
set "MANIFEST=01-Extended DLLs\KxCctl\comctl6.manifest"
copy /y "%MANIFEST%" "%DLG%\comctl6.manifest" >nul
echo 2 24 "comctl6.manifest"> "%DLG%\manifest2.rc"
rc /nologo /fo "%DLG%\manifest2.res" "%DLG%\manifest2.rc" || exit /b 1
%CC% /Fe"%DLG%\taskdlg.exe" user32.lib gdi32.lib || exit /b 1
%CC% /DHELPER_EXE /Fe"%DLG%\plain.exe" user32.lib comctl32.lib /link /MANIFEST:NO || exit /b 1
%CC% /DHELPER_DLL /LD /Fe"%DLG%\plain.dll" user32.lib comctl32.lib /link /MANIFEST:NO || exit /b 1
%CC% /DHELPER_DLL /LD /Fe"%DLG%\with-manifest.dll" user32.lib comctl32.lib "%DLG%\manifest2.res" /link /MANIFEST:NO || exit /b 1
%CC% /DHELPER_DLL /DNO_TASKDIALOG /LD /Fe"%DLG%\unrelated.dll" user32.lib comctl32.lib /link /MANIFEST:NO || exit /b 1
exit /b 0
