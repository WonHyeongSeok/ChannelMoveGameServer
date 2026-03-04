@echo off
chcp 65001 > nul
title GameServer Launcher

:: ============================================================
::  launch_all.bat
::  Starts: ChannelServer -> GS-A (8080) -> GS-B (8081) -> DummyClient
::  Place this file in the GameServer solution root folder.
:: ============================================================

set BIN=%~dp0Bin\Debug
set GSA=%~dp0Bin\Debug\GS-A
set GSB=%~dp0Bin\Debug\GS-B

:: ── Check executables ─────────────────────────────────────────
if not exist "%BIN%\GameServer.exe" (
    echo [ERROR] GameServer.exe not found in %BIN%
    echo         Please build the solution first ^(Debug x64^).
    pause
    exit /b 1
)
if not exist "%BIN%\ChannelServer.exe" (
    echo [ERROR] ChannelServer.exe not found in %BIN%
    pause
    exit /b 1
)
if not exist "%BIN%\DunmmyClient.exe" (
    echo [ERROR] DunmmyClient.exe not found in %BIN%
    pause
    exit /b 1
)

:: ── Create GS-A / GS-B folders ───────────────────────────────
if not exist "%GSA%" mkdir "%GSA%"
if not exist "%GSB%" mkdir "%GSB%"

:: Copy exe + hiredis dll into each folder
xcopy /Y /D "%BIN%\GameServer.exe"  "%GSA%\" > nul
xcopy /Y /D "%BIN%\GameServer.exe"  "%GSB%\" > nul
if exist "%BIN%\hiredis.dll" (
    xcopy /Y /D "%BIN%\hiredis.dll" "%GSA%\" > nul
    xcopy /Y /D "%BIN%\hiredis.dll" "%GSB%\" > nul
)

:: ── Write server.cfg for GS-A ────────────────────────────────
(
echo [server]
echo server_id    = 1
echo channel_name = Channel A
echo port         = 8080
echo max_players  = 100
echo.
echo [channel_server]
echo ip   = 127.0.0.1
echo port = 9090
echo.
echo [redis]
echo host = 127.0.0.1
echo port = 6379
) > "%GSA%\server.cfg"

:: ── Write server.cfg for GS-B ────────────────────────────────
(
echo [server]
echo server_id    = 2
echo channel_name = Channel B
echo port         = 8081
echo max_players  = 100
echo.
echo [channel_server]
echo ip   = 127.0.0.1
echo port = 9090
echo.
echo [redis]
echo host = 127.0.0.1
echo port = 6379
) > "%GSB%\server.cfg"

:: ── Launch ────────────────────────────────────────────────────
echo.
echo [1/4] Starting ChannelServer (port 9090)...
start "ChannelServer :9090" /D "%BIN%" cmd /k ChannelServer.exe

timeout /t 2 /nobreak > nul

echo [2/4] Starting GS-A (port 8080)...
start "GS-A :8080" /D "%GSA%" cmd /k GameServer.exe

timeout /t 1 /nobreak > nul

echo [3/4] Starting GS-B (port 8081)...
start "GS-B :8081" /D "%GSB%" cmd /k GameServer.exe

echo.
echo Waiting 4 seconds for servers to finish initialization...
timeout /t 4 /nobreak > nul

echo [4/4] Starting DummyClient...
start "DummyClient" /D "%BIN%" cmd /k DunmmyClient.exe

echo.
echo ============================================================
echo  All processes launched!
echo  Windows opened: ChannelServer / GS-A / GS-B / DummyClient
echo ============================================================
