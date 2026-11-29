@echo off
rem Written by Winx-Install.cmd item H as Windows\Setup\Scripts\SetupComplete.cmd.
rem Runs once at the end of OOBE. Leaves the state flags that Rescue reads.
if not exist "%SystemDrive%\SwitchWOA\state\" mkdir "%SystemDrive%\SwitchWOA\state"
echo %DATE% %TIME%>"%SystemDrive%\SwitchWOA\state\oobe.done"
rem Every boot: clear the flag first, then set it again after 2 quiet minutes.
schtasks /create /tn "SwitchWOA-Arm" /sc onstart /ru SYSTEM /rl HIGHEST /f /tr "cmd /c del /q %SystemDrive%\SwitchWOA\state\healthy.flag"
schtasks /create /tn "SwitchWOA-Healthy" /sc onstart /delay 0002:00 /ru SYSTEM /rl HIGHEST /f /tr "cmd /c echo %%DATE%% %%TIME%%>%SystemDrive%\SwitchWOA\state\healthy.flag"
exit /b 0
