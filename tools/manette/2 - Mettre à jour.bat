@echo off
chcp 65001 >nul
rem mGBA - mode manette : mise a jour (reglages, sauvegardes et etiquettes conserves)
set "DEST=C:\mGBA-Manette"
taskkill /im mGBA.exe /f >nul 2>&1
if not exist "%DEST%" mkdir "%DEST%"
echo Telechargement de la derniere version...
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Stop'; [Net.ServicePointManager]::SecurityProtocol='Tls12'; $z=Join-Path $env:TEMP 'mgba-manette.zip'; Invoke-WebRequest 'https://github.com/DestyNova42/mgba/releases/download/manette-latest/mGBA-Manette-Windows.zip' -OutFile $z; Expand-Archive $z -DestinationPath '%DEST%' -Force; Remove-Item $z"
if errorlevel 1 (echo Echec de la mise a jour. & pause & exit /b 1)
if not exist "%DEST%\portable.ini" type nul > "%DEST%\portable.ini"
echo.
echo Mise a jour terminee.
pause
