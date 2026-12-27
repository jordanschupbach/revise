@echo off
rem Builds rcc on Windows with whichever compiler is available, then tests it.
if not exist build mkdir build
set CC=%1
if "%CC%"=="" (where cl >nul 2>nul && set CC=cl) 
if "%CC%"=="" (where gcc >nul 2>nul && set CC=gcc)
if "%CC%"=="" set CC=tcc
if "%CC%"=="cl" (
  cl /nologo /O2 /D_CRT_SECURE_NO_WARNINGS src\rcc.c /Fe:build\rcc.exe /Fo:build\ || exit /b 1
  cl /nologo /D_CRT_SECURE_NO_WARNINGS tools\test.c /Fe:build\test.exe /Fo:build\ || exit /b 1
) else (
  %CC% src\rcc.c -o build\rcc.exe || exit /b 1
  %CC% tools\test.c -o build\test.exe || exit /b 1
)
if "%2"=="test" (
  for %%f in (tests\run\*.c) do build\test.exe -rcc build\rcc.exe tests/run/%%~nxf || exit /b 1
  for %%f in (tests\errors\*.c) do build\test.exe -rcc build\rcc.exe tests/errors/%%~nxf || exit /b 1
)
