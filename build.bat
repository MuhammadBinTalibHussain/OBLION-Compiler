@echo off
REM ==========================================================================
REM  Build the OBLION compiler with g++ (MinGW-w64 / WinLibs) on Windows.
REM  Result: oblionc.exe in this folder.
REM ==========================================================================
setlocal
cd /d "%~dp0"
echo Building oblionc.exe ...
g++ -std=c++17 -O2 -Wall -Wextra -o oblionc.exe ^
    src\main.cpp src\lexer.cpp src\parser.cpp src\semantic.cpp src\sdd.cpp ^
    src\tac.cpp src\optimizer.cpp src\loopopt.cpp src\codegen.cpp src\vm.cpp ^
    src\grammar.cpp src\lr.cpp src\report1.cpp src\report2.cpp
if errorlevel 1 (
    echo BUILD FAILED
    exit /b 1
)
echo Done: oblionc.exe
echo Try:  oblionc examples\demo.on
endlocal
