@echo off
setlocal
where cl >nul 2>nul
if errorlevel 1 (
  echo Run this script from an x64 Native Tools Command Prompt for Visual Studio.
  exit /b 1
)
rem NoiseSoldierBehaviorTests links the Debug x64 build outputs. Build FinalFrame.sln first.
set "ROOT=%~dp0.."
set "OBJ=%ROOT%\generated\obj\FinalFrame\Debug"
set "INC=/I"%ROOT%\application" /I"%ROOT%" /I"%ROOT%\engine" /I"%ROOT%\engine\externals" /I"%ROOT%\engine\externals\ImGui" /I"%ROOT%\engine\externals\assimp\include""
if not exist "%ROOT%\generated\behavior-tests" mkdir "%ROOT%\generated\behavior-tests"
pushd "%ROOT%\generated\behavior-tests"
cl /nologo /std:c++20 /EHsc /utf-8 /W3 %INC% "%~dp0BehaviorGraphTests.cpp" "%ROOT%\application\combat\behavior\BehaviorGraph.cpp" "%ROOT%\application\combat\behavior\BehaviorRunner.cpp" "%ROOT%\engine\base\PathManager.cpp" /Fe:BehaviorGraphTests.exe
if errorlevel 1 goto failed
.\BehaviorGraphTests.exe "%ROOT%\application\Resources"
if errorlevel 1 goto failed
rem Link every application object except main.obj
if exist objects.rsp del objects.rsp
for %%F in ("%OBJ%\*.obj") do if /i not "%%~nxF"=="main.obj" echo "%%~fF">>objects.rsp
cl /nologo /std:c++20 /EHsc /utf-8 /MTd /D_DEBUG /DUSE_IMGUI /DNOMINMAX /Zc:enumTypes- %INC% "%~dp0NoiseSoldierBehaviorTests.cpp" @objects.rsp /Fe:NoiseSoldierBehaviorTests.exe /link /SUBSYSTEM:CONSOLE /LIBPATH:"%ROOT%\generated\outputs\Debug" /LIBPATH:"%ROOT%\engine\externals\assimp\lib\Debug" KentoCompoEngine.lib ImGui.lib DirectXTex.lib Mfplat.lib Mfreadwrite.lib Mfuuid.lib assimp-vc143-mtd.lib user32.lib gdi32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib advapi32.lib comdlg32.lib /ignore:4049 /ignore:4098 /ignore:4099
if errorlevel 1 goto failed
copy /y "%ROOT%\generated\outputs\Debug\*.dll" . >nul 2>nul
.\NoiseSoldierBehaviorTests.exe "%ROOT%\application\Resources"
if errorlevel 1 goto failed
popd
exit /b 0
:failed
popd
exit /b 1
