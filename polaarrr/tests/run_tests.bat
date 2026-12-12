@echo off
setlocal

for %%i in ("%~dp0..") do set "ROOT=%%~fi"
set "SRC=%ROOT%\source"
set "OUT=%~dp0bin"

if not exist "%OUT%" mkdir "%OUT%"

call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || (
    echo could not find the visual studio build environment
    exit /b 1
)

pushd "%OUT%"

echo == building fake_target.exe ==
cl /nologo /EHsc /std:c++20 /MT /I"%SRC%" /I"%SRC%\vendors" ^
   "%~dp0fake_target.cpp" /Fe:fake_target.exe /link /SUBSYSTEM:CONSOLE || goto :error

echo == building selftest.exe ==
cl /nologo /EHsc /std:c++20 /MT /I"%SRC%" /I"%SRC%\vendors" ^
   "%~dp0selftest.cpp" ^
   "%SRC%\engine\resources\instance.cpp" ^
   "%SRC%\engine\resources\datamodel.cpp" ^
   "%SRC%\engine\resources\visual_engine.cpp" ^
   "%SRC%\memory\memory.cpp" ^
   "%SRC%\utilities\console\console.cpp" ^
   "%SRC%\utilities\globals\globals.cpp" ^
   "%SRC%\utilities\cache\cache.cpp" ^
   /Fe:selftest.exe /link /SUBSYSTEM:CONSOLE user32.lib || goto :error

echo == building mathtest.exe ==
cl /nologo /EHsc /std:c++20 /MT /I"%SRC%" /I"%SRC%\vendors" ^
   "%~dp0mathtest.cpp" ^
   "%SRC%\memory\memory.cpp" ^
   "%SRC%\utilities\console\console.cpp" ^
   "%SRC%\utilities\globals\globals.cpp" ^
   "%SRC%\engine\resources\visual_engine.cpp" ^
   /Fe:mathtest.exe /link /SUBSYSTEM:CONSOLE user32.lib || goto :error

echo == building raycasttest.exe ==
cl /nologo /EHsc /std:c++20 /MT /I"%SRC%" /I"%SRC%\vendors" ^
   "%~dp0raycasttest.cpp" ^
   "%SRC%\modules\tracking\raycast_silent.cpp" ^
   "%SRC%\memory\memory.cpp" ^
   "%SRC%\utilities\console\console.cpp" ^
   /Fe:raycasttest.exe /link /SUBSYSTEM:CONSOLE user32.lib || goto :error

echo.
echo == running mathtest.exe ==
mathtest.exe || goto :error

echo.
echo == running raycasttest.exe ==
raycasttest.exe || goto :error

echo.
echo == running selftest.exe ==
selftest.exe || goto :error

popd
echo.
echo all tests passed
exit /b 0

:error
popd
echo.
echo TESTS FAILED
exit /b 1
