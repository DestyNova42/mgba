@echo off
chcp 65001 >nul
rem mGBA - mode manette : installation dans C:\mGBA-Manette
set "DEST=C:\mGBA-Manette"
if not exist "%DEST%" mkdir "%DEST%"
echo Telechargement de la derniere version...
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Stop'; [Net.ServicePointManager]::SecurityProtocol='Tls12'; $z=Join-Path $env:TEMP 'mgba-manette.zip'; Invoke-WebRequest 'https://github.com/DestyNova42/mgba/releases/download/manette-latest/mGBA-Manette-Windows.zip' -OutFile $z; Expand-Archive $z -DestinationPath '%DEST%' -Force; Remove-Item $z; $s=(New-Object -ComObject WScript.Shell).CreateShortcut([Environment]::GetFolderPath('Desktop')+'\mGBA Manette.lnk'); $s.TargetPath='%DEST%\mGBA.exe'; $s.WorkingDirectory='%DEST%'; $s.Save()"
if errorlevel 1 (echo Echec de l'installation. & pause & exit /b 1)
if not exist "%DEST%\portable.ini" type nul > "%DEST%\portable.ini"
echo.
echo mGBA mode manette est installe dans %DEST% (raccourci sur le Bureau).
pause
