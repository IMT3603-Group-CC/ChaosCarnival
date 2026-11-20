@echo off
rem Packages Chaos Carnival for Linux (x86_64) from a Windows PC by cross-compiling.
rem Requirements:
rem   - Unreal Engine 5.8 with Linux target support (Epic Games Launcher: UE 5.8 > Options > Linux)
rem   - Visual Studio 2022 ("Game development with C++" workload)
rem   - Epic's Linux cross-compile toolchain for UE 5.8. Its installer sets LINUX_MULTIARCH_ROOT;
rem     open a new terminal afterwards so the variable is visible.
rem
rem Usage: scripts\package\package-linux-from-windows.bat [Shipping|Development]   (default: Shipping)
rem Set UE_ROOT if the engine is not in the default Epic Games Launcher location.
rem Output: Packaged\<Config>\Linux\ChaosCarnival.sh
setlocal

set "CONFIG=%~1"
if "%CONFIG%"=="" set "CONFIG=Shipping"
if /i not "%CONFIG%"=="Shipping" if /i not "%CONFIG%"=="Development" (
	echo Unknown configuration "%CONFIG%". Use Shipping or Development.
	set "RESULT=1"
	goto done
)

if not defined LINUX_MULTIARCH_ROOT (
	echo LINUX_MULTIARCH_ROOT is not set. Install Epic's Linux cross-compile toolchain for UE 5.8
	echo and open a new terminal. See the Packaging section of README.md.
	set "RESULT=1"
	goto done
)
if not exist "%LINUX_MULTIARCH_ROOT%\x86_64-unknown-linux-gnu" (
	echo "%LINUX_MULTIARCH_ROOT%" does not contain the x86_64-unknown-linux-gnu toolchain.
	echo Reinstall Epic's Linux cross-compile toolchain for UE 5.8.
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
	-platform=Linux -clientconfig=%CONFIG% ^
	-build -cook -stage -pak -iostore -package ^
	-archive -archivedirectory="%PROJECT_DIR%\Packaged\%CONFIG%"
set "RESULT=%ERRORLEVEL%"

:done
rem Keep the window open when the script was started by double-clicking it.
echo %cmdcmdline% | find /i "%~nx0" >nul && pause
exit /b %RESULT%
