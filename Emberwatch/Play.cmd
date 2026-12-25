@echo off
setlocal
if not defined UE_ROOT set "UE_ROOT=D:\Unreal\UE_5.9"
set "ENGINE=%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe"
if not exist "%ENGINE%" (
    echo Set UE_ROOT to your Unreal Engine 5.9 installation.
    pause
    exit /b 1
)
for %%F in ("%~dp0..\AINPC.uproject") do set "PROJECT=%%~fF"
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File "%~dp0Play.ps1" %*
exit /b %errorlevel%
