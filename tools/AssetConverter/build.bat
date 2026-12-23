@echo off
setlocal
echo ========================================================
echo   Building PTV_Remastered_v2 AssetConverter (C++20 x64)
echo ========================================================

call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] Failed initializing Visual Studio x64 environment.
    exit /b 1
)

set "ROOT=%~dp0"
set "SRC=%ROOT%src"
set "TESTS=%ROOT%tests"
set "OBJ=%ROOT%obj"
set "BIN=%ROOT%bin"

if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%BIN%" mkdir "%BIN%"

set "CFLAGS=/nologo /std:c++20 /EHsc /O2 /W4 /WX /D_CRT_SECURE_NO_WARNINGS /I"%SRC%""
set "LIBS=ole32.lib windowscodecs.lib shlwapi.lib"

echo [1/2] Compiling ptv_asset_converter.exe ...
cl %CFLAGS% /Fo"%OBJ%\\" ^
    "%SRC%\SmdParser.cpp" ^
    "%SRC%\InxParser.cpp" ^
    "%SRC%\ImageDecoder.cpp" ^
    "%SRC%\GltfExporter.cpp" ^
    "%SRC%\GltfValidator.cpp" ^
    "%SRC%\main.cpp" ^
    /Fe:"%BIN%\ptv_asset_converter.exe" /link %LIBS%
if %ERRORLEVEL% NEQ 0 (
    echo [FAIL] Build failed for ptv_asset_converter.exe
    exit /b 1
)

echo [2/2] Compiling ptv_converter_tests.exe ...
cl %CFLAGS% /Fo"%OBJ%\\" ^
    "%SRC%\SmdParser.cpp" ^
    "%SRC%\InxParser.cpp" ^
    "%SRC%\ImageDecoder.cpp" ^
    "%SRC%\GltfExporter.cpp" ^
    "%SRC%\GltfValidator.cpp" ^
    "%TESTS%\ConverterTests.cpp" ^
    /Fe:"%BIN%\ptv_converter_tests.exe" /link %LIBS%
if %ERRORLEVEL% NEQ 0 (
    echo [FAIL] Build failed for ptv_converter_tests.exe
    exit /b 1
)

echo [OK] Build completed with 0 errors, 0 warnings (/W4 /WX).
exit /b 0

