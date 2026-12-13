@echo off
setlocal
set "ROOT=%~dp0..\.."
for %%I in ("%ROOT%") do set "ROOT=%%~fI"

subst P: /D >nul 2>&1
subst P: "%ROOT%"
set "JAVA_HOME=P:\extern\toolchains\android\jdk17"
set "ANDROID_HOME=P:\extern\toolchains\android\sdk"
set "ANDROID_SDK_ROOT=P:\extern\toolchains\android\sdk"
set "GRADLE_USER_HOME=P:\extern\toolchains\android\gradle_home"

cd /d "P:\src\platform\android"
call "P:\extern\toolchains\android\gradle\bin\gradle.bat" assembleRelease --no-daemon --console=plain
if errorlevel 1 exit /b 1

if not exist "P:\build\android" mkdir "P:\build\android"
copy /Y "P:\src\platform\android\app\build\outputs\apk\release\app-release.apk" "P:\build\android\FatalProject-Android-arm64.apk" >nul
echo.
echo APK listo en: %ROOT%\build\android\FatalProject-Android-arm64.apk
