# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Run the LIBKIT probe on the shell image (an in-memory canvas, no desktop) and read its verdicts, then
run it as a desktop client: first its window host checks, then theme WORK must reach it as the
theme-changed event."""

from pathlib import Path
import shutil
import subprocess
import tempfile

from lisp_demos import Machine
from workspace import Client

EXPECTED = ["create_unknown", "register_create", "query_default", "query_custom",
            "query_null", "query_none", "helper_wrong_class", "fill_clips", "bevel_edges", "text_clips",
            "text_cut", "icon_draws",
            "decode_words", "theme_no_desktop", "stack_layout", "split_ratio", "split_min", "tabs_switch",
            "tabs_close", "tabs_remove_cases", "tabs_remove_last", "split_unset", "tabs_route", "theme_redraw",
            "iconbar_click", "iconbar_disabled", "tooltip_delay", "scrollbar_drag", "scrollbar_icons",
            "status_fields", "button_click", "tree_expand", "tree_activate_double",
            "tree_single_no_activate", "list_scroll", "text_edit", "text_overflow",
            "text_set_before_place", "empty_keys", "pointer_leave", "press_after_relayout", "decode_wheel",
            "split_replace_hover", "focus_set", "tiny_place", "record_styled_smooth",
            "record_styled_slots", "record_styled_fonts", "styled_pixel_classic", "theme_text_map", "table_keys", "table_empty", "table_press",
            "table_twist_context", "table_heading", "table_drag", "table_draws"]
THEME_EXPECTED = ["theme_load", "theme_event"]
WINDOW_EXPECTED = ["window_relayout", "window_overlay", "window_leave", "window_timer", "window_wheel",
                   "window_scoped", "window_close", "window_expose", "damage_exact", "damage_contained", "damage_owner",
                   "scroll_exact", "scroll_band", "record_identity", "record_shapes", "record_split", "record_stock", "lists_restart",
                   "lists_retry", "lists_fifth_scroll", "lists_resize", "lists_refused",
                   "popup_press", "popup_keys"]
DIALOGS_EXPECTED = ["dialog_modal", "dialog_buttons", "dialog_centre", "file_list", "file_enter_up",
                    "file_empty_folder", "file_missing", "dialog_theme", "file_save_new", "file_save_label",
                    "file_path_127", "file_join_long", "file_root_dotdot", "file_dirlist_error", "file_many"]
SIZING_EXPECTED = ["open_rounded", "resize_storm", "theme_mid_resize", "resize_retry",
                   "resize_invalid", "theme_failure"]
LIVE_EXPECTED = ["dialog_live"]
POLL_EXPECTED = ["theme_poll"]
F10 = 0x01010043


def verdicts(lines, expected):
    failed = [line for line in lines if line.startswith("FAIL")]
    missing = [name for name in expected if f"PASS {name}" not in lines]
    return failed, missing


def console(machine, number):
    return [line for line in machine.tool("console_cells", id=number)["lines"] if line]


def wait_for(machine, text, steps=40):
    for _ in range(steps):
        machine.step(10_000_000)
        if any(text in line for line in console(machine, 3)):
            return
    raise RuntimeError((text, console(machine, 1), console(machine, 3)))


def install_fixtures(image, directory):
    """The file dialog's folders: /WORK/FD with A.SPR, B.MUS and SUB; /WORK/MANY with 130 files; and
    the 122 byte deep folder of the probe's LONG_DIR, holding Q.TXT."""
    small = Path(directory) / "small.txt"
    small.write_text("x\n")
    deep = "/WORK"
    commands = [["mkdir", "/WORK/FD"], ["put", "build/kit-probe", "/WORK/FD/A.SPR"],
                ["put", "build/kit-probe", "/WORK/FD/B.MUS"], ["mkdir", "/WORK/FD/SUB"], ["mkdir", "/WORK/MANY"]]
    commands += [["put", str(small), f"/WORK/MANY/F{i:03d}"] for i in range(130)]
    for level in range(1, 14):
        deep += f"/L{level:07x}"
        commands.append(["mkdir", deep])
    commands.append(["put", str(small), deep + "/Q.TXT"])
    for command in commands:
        subprocess.run(["build/aevum-disk", image, *command], check=True)


def theme_run(directory):
    image = str(Path(directory) / "gui.img")
    shutil.copyfile("build/gui-v2.img", image)
    subprocess.run(["build/aevum-disk", image, "put", "build/kit-probe", "/WORK/KITPROBE"], check=True)
    install_fixtures(image, directory)
    with Machine("build/aevum-mcp", "build/kernel.c32n", image, "--graphics", "emulator_2",
                 "--disk-volatile") as machine:
        for _ in range(3):
            machine.step(50_000_000)
        machine.tool("console_send", id=3, text="run /WORK/KITPROBE window\n")
        wait_for(machine, "WINDOW DONE", steps=120)
        failed, missing = verdicts(console(machine, 3), WINDOW_EXPECTED)
        if failed or missing:
            raise RuntimeError((console(machine, 3), failed, missing))
        machine.tool("console_send", id=3, text="run /WORK/KITPROBE dialogs\n")
        wait_for(machine, "DIALOGS DONE", steps=120)
        failed, missing = verdicts(console(machine, 3), DIALOGS_EXPECTED)
        if failed or missing:
            raise RuntimeError((console(machine, 3), failed, missing))
        machine.tool("console_send", id=3, text="run /WORK/KITPROBE sizing\n")
        wait_for(machine, "SIZING DONE", steps=120)
        failed, missing = verdicts(console(machine, 3), SIZING_EXPECTED)
        if failed or missing:
            raise RuntimeError((console(machine, 3), failed, missing))
        machine.tool("console_send", id=3, text="run /WORK/KITPROBE theme\n")
        wait_for(machine, "READY")
        keys = [F10] + [0x07000000 | ord(ch) for ch in "theme WORK\n"]
        machine.tool("console_send", id=1, events=keys)
        wait_for(machine, "theme_event")
        lines = console(machine, 3)
        machine.tool("console_send", id=3, text="run /WORK/KITPROBE dialogtheme\n")
        wait_for(machine, "DLGTHEME READY")
        keys = [F10] + [0x07000000 | ord(ch) for ch in "theme FRIENDLY\n"]
        machine.tool("console_send", id=1, events=keys)
        wait_for(machine, "DLGTHEME DONE", steps=120)
        live = console(machine, 3)
        machine.tool("console_send", id=3, text="run /WORK/KITPROBE themepoll\n")
        wait_for(machine, "POLL READY")
        keys = [F10] + [0x07000000 | ord(ch) for ch in "theme WORK\n"]
        machine.tool("console_send", id=1, events=keys)
        wait_for(machine, "theme_poll", steps=120)
        polled = console(machine, 3)
    failed, missing = verdicts(polled, POLL_EXPECTED)
    if failed or missing:
        raise RuntimeError((polled, failed, missing))
    failed, missing = verdicts(live, LIVE_EXPECTED)
    if failed or missing:
        raise RuntimeError((live, failed, missing))
    failed, missing = verdicts(lines, THEME_EXPECTED)
    if failed or missing:
        raise RuntimeError((lines, failed, missing))


def main():
    with tempfile.TemporaryDirectory() as directory:
        image = Path(directory) / "kit.img"
        shutil.copyfile("build/shell.img", image)
        subprocess.run(["build/aevum-disk", str(image), "mkdir", "/TST"], check=True)
        subprocess.run(["build/aevum-disk", str(image), "put", "build/kit-probe", "/TST/KITPROBE"], check=True)
        with Client("build/aevum-mcp", "build/kernel.c32n", "--disk", str(image)) as client:
            client.wait_for_prompt()
            result = client.tool("guest.run", path="/TST/KITPROBE", timeoutMs=60000)
        failed, missing = verdicts(result["output"].splitlines(), EXPECTED)
        if result["exitCode"] != 0 or failed or missing:
            raise RuntimeError((result, failed, missing))
        theme_run(directory)
    print(f"LIBKIT {len(EXPECTED) + len(SIZING_EXPECTED) + len(THEME_EXPECTED) + len(WINDOW_EXPECTED) + len(DIALOGS_EXPECTED) + len(LIVE_EXPECTED) + len(POLL_EXPECTED)} probes passed")


main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
