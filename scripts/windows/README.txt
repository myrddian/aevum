CONS-32 for Windows x64

Extract all files together. Double-click Start Desktop.cmd for the graphical
desktop or Start Shell.cmd for the console. Type help at the /> prompt.

The launchers use SDL software rendering unless SDL_RENDER_DRIVER is already
set. They skip the pacing delays during the first two seconds of silent guest
boot. Sound or opening the debugger ends fast boot early. Remove --fast-boot
from a launcher to retain normal pacing from the first frame.

Each launcher copies its initial disk on first use. Desktop sessions use
gui-work.img and shell sessions use system-work.img. Close the window normally
to finish saving. Open only one session per working disk.

Rebuilding keeps existing work images. To use a new system disk, close the
emulator and move the old work image to a safe backup location first.

The optional Unix socket debugger attachment is unavailable on Windows.
Source and build instructions are at https://github.com/myrddian/fantasy-os
See LICENSE, COPYING.LESSER and SDL2-LICENSE.txt.
