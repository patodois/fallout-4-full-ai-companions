@echo off
rem Run in a x64 Native Tools Command Prompt for VS 2022, with VCPKG_ROOT set. Any argument goes to CMake.
cd /d "%~dp0"
if "%VCPKG_ROOT%"=="" echo Set VCPKG_ROOT to your vcpkg folder. & exit /b 1
if "%FRAMEWORK_DIR%"=="" set FRAMEWORK_DIR=%~dp0..\ai-companion-framework
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DVCPKG_TARGET_TRIPLET=x64-windows-static-md -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL "-DCMAKE_CXX_FLAGS=/EHsc" "-DFRAMEWORK_DIR=%FRAMEWORK_DIR:\=/%" %* || exit /b 1
cmake --build build || exit /b 1
echo BUILD OK
