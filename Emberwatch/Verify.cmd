@echo off
setlocal
if not defined UE_ROOT set "UE_ROOT=D:\Unreal\UE_5.9"
for %%F in ("%~dp0..\AINPC.uproject") do set "PROJECT=%%~fF"
call :run "EmberwatchVerify" "-VillageSoak" "AINPC."
if not "%ERRORLEVEL%"=="0" goto failed
call :run "VillageSchedule" "-VillageScheduleQA" "AINPC.Village.Schedule"
if not "%ERRORLEVEL%"=="0" goto failed
call :run "VillageEmotion" "-VillageEmotionQA" "AINPC.Village.Emotion"
if not "%ERRORLEVEL%"=="0" goto failed
call :run "VillageDanger" "-VillageDangerQA" "AINPC.Village.Danger"
if not "%ERRORLEVEL%"=="0" goto failed
call :run "VillageInteractions" "-VillageMealQA" "AINPC.Village.Interactions"
if not "%ERRORLEVEL%"=="0" goto failed
call :run "VillageRelay" "-VillageRelayQA" "AINPC.Village.Relay"
if not "%ERRORLEVEL%"=="0" goto failed
call :run "VillageFuel" "-VillageRelayQA -VillageFuelQA" "AINPC.Village.Relay"
if not "%ERRORLEVEL%"=="0" goto failed
for %%F in ("%~dp0..\Saved\Logs\VillageChatLauncher.log") do set "LOG=%%~fF"
"%UE_ROOT%\Engine\Binaries\ThirdParty\Python3\3.13\Win64\python.exe" "%~dp0VerifyChat.py"
if not "%ERRORLEVEL%"=="0" goto failed
echo Village, schedule, emotion, threat, interactions, delivery and chat tests passed.
if /i not "%~1"=="-quiet" pause
exit /b 0
:failed
echo Verification failed. Inspect "%LOG%".
if /i not "%~1"=="-quiet" pause
exit /b 1

:run
for %%F in ("%~dp0..\Saved\Logs\%~1.log") do set "LOG=%%~fF"
"%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJECT%" /Game/ThirdPerson/Lvl_ThirdPerson -game -Emberwatch -NoAINPCLLM -EmberwatchQA %~2 -NullRHI -benchmark -deterministic -fps=12 -unattended -nosound -nosplash -NoP4 -NoCrashDialog -LogCmds="LogAINPCTargetSelection Error,LogAINPCUtility Error" -ExecCmds="Automation RunTests %~3;Quit" -TestExit="Automation Test Queue Empty" -abslog="%LOG%"
if not "%ERRORLEVEL%"=="0" exit /b 1
rem UE 5.9 can flush the shutdown status without the final banner. Result text is localized.
findstr /L /C:"Test Completed. Result={" "%LOG%" | findstr /L /C:"Path={%~3" >nul
if not "%ERRORLEVEL%"=="0" exit /b 1
findstr /L /C:"TEST COMPLETE. EXIT CODE: 0" /C:"LogAutomationCommandLine: Shutting down. ExitCode=0 GIsCriticalError=0" "%LOG%" >nul
exit /b %ERRORLEVEL%
