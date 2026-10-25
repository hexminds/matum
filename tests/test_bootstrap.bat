@echo off
REM ============================================================
REM matum bootstrapping test
REM Compiles and runs the bootstrap test program.
REM ============================================================

setlocal enabledelayedexpansion

echo ============================================================
echo matum bootstrapping test
echo ============================================================

cd /d "%~dp0.."

REM Stage 1: build matumc if needed
echo [1/3] Building matumc...
make 2>nul
if not exist matumc.exe (
    echo ERROR: failed to build matumc.exe
    exit /b 1
)
echo       matumc.exe ready.

REM Stage 2: compile and link with matumc
echo [2/3] Compiling bootstrap_test.mtm...
matumc tests\bootstrap_test.mtm -o tests\bootstrap_test.exe 2>&1
if errorlevel 1 (
    echo ERROR: matumc failed to compile bootstrap_test.mtm
    exit /b 1
)
echo       tests\bootstrap_test.exe built.

REM Stage 3: run tests
echo [3/3] Running tests...
echo.
tests\bootstrap_test.exe
if errorlevel 1 (
    echo.
    echo ============================================================
    echo SOME TESTS FAILED
    echo ============================================================
    exit /b 1
)

echo.
echo ============================================================
echo ALL TESTS PASSED
echo ============================================================
exit /b 0
