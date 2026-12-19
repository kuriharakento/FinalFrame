@echo off
setlocal
where cl >nul 2>nul
if errorlevel 1 (
  echo Run this script from an x64 Native Tools Command Prompt for Visual Studio.
  exit /b 1
)
if not exist "%~dp0..\generated\ui-tests" mkdir "%~dp0..\generated\ui-tests"
pushd "%~dp0..\generated\ui-tests"
cl /nologo /std:c++20 /EHsc /utf-8 /I"%~dp0..\engine" /I"%~dp0..\engine\externals" "%~dp0UIWidgetDescTests.cpp" "%~dp0..\engine\ui\UIWidgetDesc.cpp" /Fe:UIWidgetDescTests.exe
if errorlevel 1 goto failed
.\UIWidgetDescTests.exe
if errorlevel 1 goto failed
for %%T in (UIRectTests UIFocusTests UIRectEditTests) do (
  cl /nologo /std:c++20 /EHsc /utf-8 /I"%~dp0..\engine" "%~dp0%%T.cpp" /Fe:%%T.exe
  if errorlevel 1 goto failed
  .\%%T.exe
  if errorlevel 1 goto failed
)
cl /nologo /std:c++20 /EHsc /utf-8 /I"%~dp0..\engine" /I"%~dp0..\engine\externals" "%~dp0UICanvasTests.cpp" "%~dp0..\engine\ui\UIElement.cpp" "%~dp0..\engine\ui\UICanvas.cpp" "%~dp0..\engine\ui\UIMotion.cpp" /Fe:UICanvasTests.exe
if errorlevel 1 goto failed
.\UICanvasTests.exe
if errorlevel 1 goto failed
cl /nologo /std:c++20 /EHsc /utf-8 /I"%~dp0..\engine" "%~dp0UIAnimationTests.cpp" "%~dp0..\engine\ui\UIElement.cpp" /Fe:UIAnimationTests.exe
if errorlevel 1 goto failed
.\UIAnimationTests.exe
if errorlevel 1 goto failed
cl /nologo /std:c++20 /EHsc /utf-8 /I"%~dp0..\engine" /I"%~dp0..\engine\externals" "%~dp0UIMotionTests.cpp" "%~dp0..\engine\ui\UIElement.cpp" "%~dp0..\engine\ui\UIMotion.cpp" "%~dp0..\engine\ui\UIWidgetDesc.cpp" /Fe:UIMotionTests.exe
if errorlevel 1 goto failed
.\UIMotionTests.exe
if errorlevel 1 goto failed
popd
exit /b 0
:failed
popd
exit /b 1
