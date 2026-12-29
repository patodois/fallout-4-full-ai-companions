@echo off
rem Run in a x64 Native Tools Command Prompt for VS 2022.
cd /d "%~dp0"
if "%FRAMEWORK_DIR%"=="" set FRAMEWORK_DIR=%~dp0..\ai-companion-framework
if not exist build mkdir build
cl /nologo /std:c++20 /EHsc /utf-8 /W4 /I"%FRAMEWORK_DIR%" /Fobuild\ /Febuild\teste.exe teste.cpp || exit /b 1
cd build
.\teste.exe || exit /b 1
echo TESTS OK
