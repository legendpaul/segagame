@echo off
rem Builds the SELFTEST variant of SPRITE TEST (scripted joypad input,
rem VDP state dumped to cart SRAM - see docs/AI_EMULATOR_DRIVING.md).
rem Produces out_st\rom_selftest.bin. This build is a dev tool only and
rem is never shipped; the shipping ROM comes from build.bat.

setlocal
set GDK=C:\SGDK
set PATH=%GDK%\bin;%PATH%
cd /d %~dp0

"%GDK%\bin\make" -f "%GDK%\makefile.gen" release OUT=out_st EXTRA_FLAGS=-DSELFTEST %*

if exist out_st\rom.bin (
    copy /y out_st\rom.bin out_st\rom_selftest.bin >nul
    echo.
    echo Build OK: out_st\rom_selftest.bin
) else (
    echo.
    echo Build FAILED - see errors above.
)
endlocal
