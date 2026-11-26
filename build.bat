@echo off
setlocal
where gcc >nul 2>&1
if %ERRORLEVEL% equ 0 (
    echo Building taskview.exe with gcc...
    gcc -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 ^
        src/main.c src/tui.c src/proc_info.c src/perf_info.c src/startup_info.c src/ui.c ^
        -o taskview.exe -lpsapi -lversion -ladvapi32 -luser32 -lpdh -liphlpapi -lws2_32
    if %ERRORLEVEL% neq 0 exit /b %ERRORLEVEL%
    echo Build succeeded: taskview.exe
    exit /b 0
)

where clang >nul 2>&1
if %ERRORLEVEL% equ 0 (
    echo Building taskview.exe with clang...
    clang -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 ^
        src/main.c src/tui.c src/proc_info.c src/perf_info.c src/startup_info.c src/ui.c ^
        -o taskview.exe -lpsapi -lversion -ladvapi32 -luser32 -lpdh -liphlpapi -lws2_32
    if %ERRORLEVEL% neq 0 exit /b %ERRORLEVEL%
    echo Build succeeded: taskview.exe
    exit /b 0
)

echo Error: Neither gcc nor clang found in PATH.
exit /b 1
