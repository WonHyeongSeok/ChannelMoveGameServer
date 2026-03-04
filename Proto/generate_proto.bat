@echo off
echo ============================================
echo  GameProtocol.proto -- C++ Code Generator
echo ============================================
echo.

SET PROTO_SRC=%~dp0GameProtocol.proto
SET OUT_DIR=%~dp0Generated
SET PROTOC_PATH=

IF NOT EXIST "%OUT_DIR%" mkdir "%OUT_DIR%"

REM -- 1. Check if protoc is in PATH --
where protoc >nul 2>&1
IF %ERRORLEVEL% EQU 0 (
    SET PROTOC_PATH=protoc
    echo [FOUND] protoc located in PATH
    GOTO :RUN
)

REM -- 2. vcpkg x64 (C drive) --
IF EXIST "C:\vcpkg\installed\x64-windows\tools\protobuf\protoc.exe" (
    SET PROTOC_PATH=C:\vcpkg\installed\x64-windows\tools\protobuf\protoc.exe
    echo [FOUND] vcpkg x64: %PROTOC_PATH%
    GOTO :RUN
)

REM -- 3. vcpkg (D drive) --
IF EXIST "D:\vcpkg\installed\x64-windows\tools\protobuf\protoc.exe" (
    SET PROTOC_PATH=D:\vcpkg\installed\x64-windows\tools\protobuf\protoc.exe
    echo [FOUND] vcpkg D drive: %PROTOC_PATH%
    GOTO :RUN
)

REM -- 4. Local tools folder (Proto\tools\protoc.exe) --
IF EXIST "%~dp0tools\protoc.exe" (
    SET PROTOC_PATH=%~dp0tools\protoc.exe
    echo [FOUND] Local tools folder: %PROTOC_PATH%
    GOTO :RUN
)

REM -- 5. C:\protoc\bin --
IF EXIST "C:\protoc\bin\protoc.exe" (
    SET PROTOC_PATH=C:\protoc\bin\protoc.exe
    echo [FOUND] C:\protoc: %PROTOC_PATH%
    GOTO :RUN
)

REM -- protoc not found: show install instructions --
echo.
echo [ERROR] protoc.exe was not found.
echo.
echo -- Quickest fix (manual download) ---------------------------------
echo   Download protoc-*.zip from the URL below and extract it here:
echo   https://github.com/protocolbuffers/protobuf/releases
echo   (e.g. protoc-25.3-win64.zip)
echo.
echo   After extracting, the layout must be:
echo     Proto\
echo       tools\
echo         protoc.exe       ^<-- place here for auto-detection
echo         include\
echo           google\
echo             protobuf\
echo.
echo -- Or install via vcpkg -------------------------------------------
echo   1. git clone https://github.com/microsoft/vcpkg C:\vcpkg
echo   2. C:\vcpkg\bootstrap-vcpkg.bat
echo   3. C:\vcpkg\vcpkg install protobuf:x64-windows
echo   4. Re-run this batch file
echo.
set /p OPEN_BROWSER=Open the download page in a browser? (Y/N):
IF /I "%OPEN_BROWSER%"=="Y" (
    start https://github.com/protocolbuffers/protobuf/releases/tag/v25.3
)
pause
exit /b 1

:RUN
echo.
echo [Proto] Compiling: %PROTO_SRC%

REM -- Change to the Proto folder so relative paths avoid the trailing-backslash quoting bug --
PUSHD "%~dp0"
"%PROTOC_PATH%" --proto_path=. --cpp_out=Generated GameProtocol.proto
SET PROTO_RESULT=%ERRORLEVEL%
POPD

IF %PROTO_RESULT% EQU 0 (
    echo.
    echo ============================================
    echo  [SUCCESS] Files generated successfully!
    echo ============================================
    echo.
    echo  Output location: %OUT_DIR%
    echo    - GameProtocol.pb.h
    echo    - GameProtocol.pb.cc
    echo.
    echo  If Visual Studio is already open:
    echo    Solution Explorer -^> right-click project -^> Reload Project
    echo  (Files are already registered in vcxproj; no manual add needed^)
    echo.
) ELSE (
    echo.
    echo [ERROR] protoc execution failed. Check the error message above.
    echo   - Possible .proto syntax error
    echo   - protoc version may be too old (recommended: v23 or later)
    echo   - Make sure Proto\tools\protoc.exe exists
)
pause
