@echo off
rem SPDX-FileCopyrightText: 2026 Enzo Reyes
rem SPDX-License-Identifier: GPL-3.0-or-later
setlocal
if not defined SDL_RENDER_DRIVER set "SDL_RENDER_DRIVER=software"
pushd "%~dp0" || exit /b 1
if not exist "@IMAGE@-work.img" (
    copy /b /-y "@IMAGE@.img" "@IMAGE@-work.img" >nul || goto failed
)
".\cons32-desktop.exe" --fast-boot --disk "@IMAGE@-work.img" --symbols kernel.o %* kernel.c32n
if errorlevel 1 goto failed
popd
exit /b 0
:failed
echo Could not start or complete the CONS-32 session.
pause
popd
exit /b 1
