@echo off
rem Boots the Release build of the renderer.
rem Usage: RUNME.bat [scene]   (defaults to "snake" -- pass e.g. "chess" or "emu" to override)

setlocal

set ROOT=%~dp0
set EXE=%ROOT%x64\Release\renderer.exe
set SCENE=%~1
if "%SCENE%"=="" set SCENE=snake

if not exist "%EXE%" (
	echo Release build not found at "%EXE%".
	echo Build the Release configuration ^(xtensa.sln^) first.
	pause
	exit /b 1
)

rem Asset/scene paths are resolved relative to xtensa\, so run from there.
pushd "%ROOT%xtensa"
"%EXE%" c_scene=%SCENE%
popd

endlocal
