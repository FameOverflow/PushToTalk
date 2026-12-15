@echo off
setlocal
pushd "%~dp0.."

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo vswhere.exe not found. Run this from a Developer Command Prompt or install Visual Studio.
    goto :fail
)

set "VSINSTALL="
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"
if not defined VSINSTALL (
    echo Visual Studio with MSVC tools not found.
    goto :fail
)
call "%VSINSTALL%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
if errorlevel 1 goto :fail

echo [1/5] Building PushToTalk x64 Release...
msbuild PushToTalk.sln /p:Configuration=Release /p:Platform=x64 /m /v:minimal /nologo || goto :fail

if not exist tests\out mkdir tests\out

echo [2/5] Compiling KeyBindingTests...
cl /nologo /EHsc /std:c++17 /utf-8 /W3 /DUNICODE /D_UNICODE /Fe:tests\out\KeyBindingTests.exe /Fo:tests\out\ tests\KeyBindingTests.cpp KeyBinding.cpp user32.lib || goto :fail
echo [3/5] Compiling BindingStorageTests...
cl /nologo /EHsc /std:c++17 /utf-8 /W3 /DUNICODE /D_UNICODE /Fe:tests\out\BindingStorageTests.exe /Fo:tests\out\ tests\BindingStorageTests.cpp BindingStorage.cpp KeyBinding.cpp user32.lib || goto :fail
echo [4/5] Compiling HookProbe...
cl /nologo /EHsc /std:c++17 /utf-8 /W3 /DUNICODE /D_UNICODE /Fe:tests\out\HookProbe.exe /Fo:tests\out\ tests\HookProbe.cpp KeyBinding.cpp user32.lib || goto :fail
echo [5/5] Compiling AppEndToEndProbe...
cl /nologo /EHsc /std:c++17 /utf-8 /W3 /DUNICODE /D_UNICODE /Fe:tests\out\AppEndToEndProbe.exe /Fo:tests\out\ tests\AppEndToEndProbe.cpp ole32.lib user32.lib || goto :fail

rem Some sandbox workspaces mark files as Low integrity; run generated executables at Medium.
icacls tests\out\*.exe /grant "%USERDOMAIN%\%USERNAME%:(F)" >nul 2>nul
icacls tests\out\*.exe /setintegritylevel Medium >nul 2>nul
icacls x64\Release\PushToTalk.exe /grant "%USERDOMAIN%\%USERNAME%:(F)" >nul 2>nul
icacls x64\Release\PushToTalk.exe /setintegritylevel Medium >nul 2>nul

echo.
echo Running KeyBindingTests...
tests\out\KeyBindingTests.exe || goto :fail
echo.
echo Running BindingStorageTests...
tests\out\BindingStorageTests.exe || goto :fail
echo.
echo Running HookProbe...
tests\out\HookProbe.exe || goto :fail

if /i "%~1"=="e2e" (
    echo.
    echo Running AppEndToEndProbe...
    echo Warning: this briefly changes the default microphone mute state and restores it.
    tests\out\AppEndToEndProbe.exe || goto :fail
) else (
    echo.
    echo Skipping AppEndToEndProbe. Run "tests\run-tests.cmd e2e" to include it.
)

popd
exit /b 0

:fail
popd
exit /b 1
