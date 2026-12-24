@echo off
rem Builds VxKex (Release), then builds and runs win7-missing-api-test and
rem win7-pdf-test.
rem
rem Usage: win7-missing-api-build.cmd [all ^| test ^| project folder names...]
rem   all    build the whole solution first (default)
rem   test   build only the test program
rem   names  build only these projects, for example: KxBase KxUser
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
	"%MSB%" "01-Extended DLLs\%%P\%%P.vcxproj" "/p:SolutionDir=%ROOT%\\" %OPTS% < nul >> "%OUT%\build-%2.log" 2>&1
	if errorlevel 1 exit /b 1
)
goto test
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
exit /b 0