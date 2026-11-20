@echo off
rem Packages Chaos Carnival for Windows (Win64). Run on a Windows PC with Unreal Engine 5.8
rem and Visual Studio 2022 ("Game development with C++" workload). Unreal cannot build
rem Windows executables from a Mac.
rem
rem Usage: scripts\package\package-windows.bat [Shipping|Development]   (default: Shipping)
rem Set UE_ROOT if the engine is not in the default Epic Games Launcher location.
rem Output: Packaged\<Config>\Windows\ChaosCarnival.exe
setlocal

set "CONFIG=%~1"
if "%CONFIG%"=="" set "CONFIG=Shipping"
if /i not "%CONFIG%"=="Shipping" if /i not "%CONFIG%"=="Development" (
	echo Unknown configuration "%CONFIG%". Use Shipping or Development.
	set "RESULT=1"
	goto done
)

if not defined UE_ROOT set "UE_ROOT=C:\Program Files\Epic Games\UE_5.8"
for %%I in ("%~dp0..\..") do set "PROJECT_DIR=%%~fI"
set "UAT=%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat"

if not exist "%UAT%" (
	echo Could not find "%UAT%". Set UE_ROOT to your Unreal Engine 5.8 folder.
	set "RESULT=1"
	goto done
)

call "%UAT%" BuildCookRun ^
	-project="%PROJECT_DIR%\ChaosCarnival.uproject" ^
	-noP4 -utf8output ^
	-platform=Win64 -clientconfig=%CONFIG% ^
	-build -cook -stage -pak -iostore -prereqs -package ^
	-archive -archivedirectory="%PROJECT_DIR%\Packaged\%CONFIG%"
set "RESULT=%ERRORLEVEL%"

:done
rem Keep the window open when the script was started by double-clicking it.
echo %cmdcmdline% | find /i "%~nx0" >nul && pause
exit /b %RESULT%
