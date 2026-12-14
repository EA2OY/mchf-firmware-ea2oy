@echo off
rem EA2OY fork: run the MSVC host compiler (cl) with all arguments, for PC tests and the UI simulator.
rem Usage (from Git Bash, use DASH options so MSYS does not mangle them):
rem   cmd //c "$(cygpath -w tools/hostcc.bat)" -nologo -std:c11 -W3 file.c -Fe:out.exe
set "PATH=%PATH%;C:\Program Files (x86)\Microsoft Visual Studio\Installer"
call "D:\VS\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl %*
