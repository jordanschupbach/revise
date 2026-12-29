@echo off
rem Builds rcc and r++ on Windows with whichever compiler is available:
rem   build.bat [cl, gcc or tcc] [test]
if not exist build mkdir build
set CC=%1
if "%CC%"=="" (where cl >nul 2>nul && set CC=cl)
if "%CC%"=="" (where gcc >nul 2>nul && set CC=gcc)
if "%CC%"=="" set CC=tcc
rem templates can nest deeply
set STACK=
if "%CC%"=="gcc" set STACK=-DRCC_STACK=6000000 -Wl,--stack,8388608
if "%CC%"=="cl" (
  cl /nologo /O2 /D_CRT_SECURE_NO_WARNINGS src\rcc.c /Fe:build\rcc.exe /Fo:build\ || exit /b 1
  cl /nologo /D_CRT_SECURE_NO_WARNINGS tools\test.c /Fe:build\runtests.exe /Fo:build\ || exit /b 1
  if exist rxx cl /nologo /O2 /D_CRT_SECURE_NO_WARNINGS /DRCC_STACK=6000000 rxx\rxx.c /Fe:build\r++.exe /Fo:build\ /link /STACK:8388608 || exit /b 1
) else (
  %CC% src\rcc.c -o build\rcc.exe || exit /b 1
  %CC% tools\test.c -o build\runtests.exe || exit /b 1
  if exist rxx %CC% rxx\rxx.c -o build\r++.exe %STACK% || exit /b 1
)
if not "%2"=="test" exit /b 0
for %%f in (tests\run\*.c) do build\runtests.exe -rcc build\rcc.exe tests/run/%%~nxf || exit /b 1
for %%f in (tests\errors\*.c) do build\runtests.exe -rcc build\rcc.exe tests/errors/%%~nxf || exit /b 1
if not exist rxx exit /b 0
if not exist build\cxx mkdir build\cxx
for %%f in (tests\cxx\*.cpp) do build\runtests.exe -rcc build\r++.exe -tmp build/cxx tests/cxx/%%~nxf || exit /b 1
for %%f in (tests\cxxerrors\*.cpp) do build\runtests.exe -rcc build\r++.exe -tmp build/cxx tests/cxxerrors/%%~nxf || exit /b 1
