@echo off
setlocal enabledelayedexpansion

set "SCRIPT_DIR=%~dp0"
set "APX_SRC=%SCRIPT_DIR%SendToKeynote.apx"
set "AC_VER=29"
if exist "%SCRIPT_DIR%ac_version.txt" (
  set /p AC_VER=<"%SCRIPT_DIR%ac_version.txt"
)
set "AC_VER=%AC_VER: =%"

echo.
echo   Send to Keynote - Archicad %AC_VER% Installer (Windows)
echo   ---------------------------------------------------
echo.

if not exist "%APX_SRC%" (
  echo Error: SendToKeynote.apx not found next to this installer.
  pause
  exit /b 1
)

tasklist /FI "IMAGENAME eq Archicad.exe" 2>NUL | find /I "Archicad.exe" >NUL
if "%ERRORLEVEL%"=="0" (
  echo Archicad is currently open.
  echo Please close Archicad, then press any key to continue...
  pause >NUL
)

set "TARGET_DIR="
for %%D in (
  "C:\Program Files\GRAPHISOFT\Archicad %AC_VER%\Add-Ons"
  "C:\Program Files\Graphisoft\Archicad %AC_VER%\Add-Ons"
  "C:\Program Files\GRAPHISOFT\ARCHICAD %AC_VER%\Add-Ons"
  "D:\Program Files\GRAPHISOFT\Archicad %AC_VER%\Add-Ons"
  "D:\Archicad %AC_VER%\Add-Ons"
) do (
  if not defined TARGET_DIR if exist "%%~D" set "TARGET_DIR=%%~D"
)

if not defined TARGET_DIR (
  echo Could not find Archicad %AC_VER% Add-Ons folder automatically.
  echo Please select your Archicad %AC_VER% Add-Ons folder in the popup...
  for /f "usebackq delims=" %%P in (`powershell -NoProfile -Command "Add-Type -AssemblyName System.Windows.Forms; $d = New-Object System.Windows.Forms.FolderBrowserDialog; $d.Description = 'Select your Archicad %AC_VER% Add-Ons folder'; if ($d.ShowDialog() -eq 'OK') { Write-Output $d.SelectedPath }"`) do (
    set "TARGET_DIR=%%P"
  )
)

if not defined TARGET_DIR (
  echo Installation cancelled.
  pause
  exit /b 1
)

if not exist "%TARGET_DIR%" (
  echo Error: Selected folder does not exist: %TARGET_DIR%
  pause
  exit /b 1
)

if exist "%TARGET_DIR%\SendToKeynote.apx" (
  echo Removing older SendToKeynote.apx...
  del /F /Q "%TARGET_DIR%\SendToKeynote.apx"
)

echo Installing to: %TARGET_DIR%\SendToKeynote.apx
copy /Y "%APX_SRC%" "%TARGET_DIR%\SendToKeynote.apx" >NUL
if errorlevel 1 (
  echo.
  echo Could not copy to %TARGET_DIR%.
  echo Right-click 'Install SendToKeynote.bat' and choose 'Run as administrator'.
  pause
  exit /b 1
)

echo.
echo Done! Reopen Archicad %AC_VER%.
if "%AC_VER%"=="25" (
  echo Create a Publisher Set named 'Keynote' ^(PDF format^), then click Options -^> Send to Keynote...
) else (
  echo In Publisher, pick a folder of layouts, set Format to 'PowerPoint', and click Publish.
)
echo.
pause
