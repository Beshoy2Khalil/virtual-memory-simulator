@echo off
setlocal
set "ROOT=%~dp0"
if "%VM_BUILD_DIR%"=="" (
  set "BUILD_DIR=%ROOT%build"
) else (
  set "BUILD_DIR=%VM_BUILD_DIR%"
)
set "DIST_DIR=%ROOT%dist"

where gcc >nul 2>nul
if errorlevel 1 (
  echo GCC was not found. Install MinGW-w64 and add gcc to PATH.
  exit /b 1
)
if not exist "%BUILD_DIR%" mkdir "%BUILD_DIR%"

gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -I"%ROOT%engine\src" "%ROOT%engine\src\core\vm.c" "%ROOT%engine\src\algorithms\fifo.c" "%ROOT%engine\src\algorithms\lru.c" "%ROOT%engine\src\algorithms\optimal.c" "%ROOT%engine\src\algorithms\clock.c" "%ROOT%engine\src\main.c" -o "%BUILD_DIR%\vm_sim.exe"
if errorlevel 1 exit /b 1

gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -I"%ROOT%engine\src" "%ROOT%engine\src\core\vm.c" "%ROOT%engine\src\algorithms\fifo.c" "%ROOT%engine\src\algorithms\lru.c" "%ROOT%engine\src\algorithms\optimal.c" "%ROOT%engine\src\algorithms\clock.c" "%ROOT%engine\src\gui_bridge.c" -o "%BUILD_DIR%\vm_gui.exe"
if errorlevel 1 exit /b 1

where pyinstaller >nul 2>nul
if errorlevel 1 (
  echo PyInstaller was not found. The command-line and Python source builds are ready.
  echo Run: python app\main.py
  exit /b 0
)

if not exist "%DIST_DIR%" mkdir "%DIST_DIR%"
set "PYINSTALLER=pyinstaller"
"%PYINSTALLER%" --noconfirm --clean --onefile --windowed --name VirtualMemory --distpath "%DIST_DIR%" --workpath "%BUILD_DIR%\pyinstaller" --specpath "%BUILD_DIR%" --add-binary "%BUILD_DIR%\vm_gui.exe;engine" "%ROOT%app\main.py"
if errorlevel 1 exit /b 1

echo Desktop app: %DIST_DIR%\VirtualMemory.exe
echo CLI simulator: %BUILD_DIR%\vm_sim.exe
endlocal
