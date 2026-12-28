@echo off
rem Short press = sleep, 3 s hold = shut down (switchpwrbtn sends Sleep / Power Down). Run once per Windows install.
rem Run as administrator.
net session >nul 2>&1 || (echo Run this as administrator. & pause & exit /b 1)
for %%M in (ac dc) do (
  powercfg /set%%Mvalueindex SCHEME_CURRENT SUB_BUTTONS PBUTTONACTION 3
  powercfg /set%%Mvalueindex SCHEME_CURRENT SUB_BUTTONS SBUTTONACTION 1
)
powercfg /setactive SCHEME_CURRENT
echo.
echo Sleep states of this Windows:
powercfg /a
pause
