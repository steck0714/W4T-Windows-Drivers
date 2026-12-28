@echo off
rem Makes Windows treat keyboards as Japanese 106/109 (half/full-width key switches the IME, symbols match the keycaps).
rem Run as administrator, then restart.  "Set-JapaneseKeyboard.cmd us" puts the US 101/102 layout back.
rem Registry values: Microsoft KB927824.
net session >nul 2>&1 || (echo Run this as administrator. & pause & exit /b 1)
set K=HKLM\SYSTEM\CurrentControlSet\Services\i8042prt\Parameters
echo Before:
reg query "%K%" /v "LayerDriver JPN" 2>nul
set DLL=kbd106.dll
set ID=PCAT_106KEY
set SUB=2
if /i "%~1"=="us" (set DLL=kbd101.dll& set ID=PCAT_101KEY& set SUB=0)
reg add "%K%" /v "LayerDriver JPN" /t REG_SZ /d %DLL% /f || goto :fail
reg add "%K%" /v OverrideKeyboardIdentifier /t REG_SZ /d %ID% /f || goto :fail
reg add "%K%" /v OverrideKeyboardType /t REG_DWORD /d 7 /f || goto :fail
reg add "%K%" /v OverrideKeyboardSubtype /t REG_DWORD /d %SUB% /f || goto :fail
echo Done (%DLL%). Restart Windows.
pause
exit /b 0
:fail
echo Failed.
pause
exit /b 1
