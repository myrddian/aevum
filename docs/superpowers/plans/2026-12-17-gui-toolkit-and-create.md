<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# GUI Object Toolkit and CREATE Studio Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Give the V2 desktop a COM-style object toolkit (LIBKIT), a global menu bar, resizable toolkit windows and a System Settings corner, then rebuild CREATE on it as a Developer Studio-style editor.

**Architecture:** LIBKIT is a C99 guest library linked into applications. Its objects draw into the application's existing LIBGUI window image using theme roles. The desktop (`/BIN/GUI`, HolyC32) gains `gui.v1` messages for theme roles, menus, resizing and the class registry, and draws the global menu bar. CREATE (HolyC32) keeps its project, build and cart code and replaces its UI with LIBKIT objects.

**Tech Stack:** C99 guest code (`cons32cc --isa=7`), HolyC32, `cons32-ld`, Python 3 integration tests over `cons32-mcp` (`tests/integration/lisp_demos.Machine`), Make.

**Spec:** [docs/superpowers/specs/2026-12-17-gui-toolkit-and-create-design.md](../specs/2026-12-17-gui-toolkit-and-create-design.md). Visual target: [2026-12-17-create-mockup.html](../specs/2026-12-17-create-mockup.html).

## Global Constraints

- Read `AGENTS.md` and `docs/coding-standard.md` first. Files: 400-line warning, 450 error. Functions: 60 warning, 100 error. 120 columns maximum. `make check` enforces these. Split, never cram.
- Guest C is C99 with no floating point, no `long long`, no VLAs, and only the runtime headers. HolyC32 follows `spec/lang/holyc32-v1.md`.
- New guest library sources are LGPL-3.0-or-later, like `system/libgui/`. Other files carry the GPL header used across the repository.
- Toolkit classes draw only with theme roles. No fixed palette index anywhere in `system/libkit/` except the role defaults table.
- No MDI. No words on toolbars. Toolkit applications have no in-window menu bar.
- Logo keeps working in a window and full screen. `make test-logo` must stay green throughout.
- Run `PATH="/usr/bin:$PATH" make test` before every commit (Homebrew `ar` and Anaconda `jq` on PATH break the build). Run `make test-desktop` when desktop code changes. Run `make test-all` once before offering the branch.
- Update `spec/abi/libgui-v1.md` in the same task as each protocol change, and `spec/tools/create-v1.md` when CREATE's behaviour changes.
- Commit messages end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

1. **A window shrunk below its contents.** The desktop stops at the minimum size, but a zoom-restore or a theme change mid-drag must still never draw outside the image. Pinned by a test in Task 8.
2. **Rapid open and close of the same menu while the application is busy** (building). The desktop must not deliver a command for a menu tree the application has since replaced. Pinned by a test in Task 9.
3. **A theme change while a dialog is open.** Every object, including a modal FileDialog, redraws in the new roles. Pinned by a test in Task 3.
4. **A diagnostic line that names a file the project does not have** (a linker message, a Lisp error with no line). Double-click does nothing and does not crash. Pinned by a test in Task 13.
5. **A FileDialog pointed at a missing or empty folder, or at a name longer than the field.** It shows an empty list with the path still editable. Pinned by a test in Task 7.

---

## File Map

| Path | Responsibility |
| --- | --- |
| `system/libkit/kit.h` | Public interface: object, class table, geometry, canvas, events, values, roles, class names |
| `system/libkit/object.c` | Class table lookup by name, create, destroy, dispatch helpers |
| `system/libkit/canvas.c` | Clipped fill, bevel, text, icon blit into an 8-bit image |
| `system/libkit/event.c` | Decode LIBGUI event words into `KitEvent` |
| `system/libkit/theme.c` | Role table, defaults, `GUI_THEME_GET`, icon atlas loading |
| `system/libkit/stack.c`, `split.c`, `tabs.c` | Containers |
| `system/libkit/label.c`, `button.c`, `iconbar.c`, `tooltip.c`, `scrollbar.c`, `status.c` | Controls |
| `system/libkit/tree.c`, `list.c`, `textfield.c` | Data views |
| `system/libkit/dialog.c`, `filedialog.c` | Modal panels |
| `system/libkit/window.c` | Window host: open, resize, theme change, damage and present |
| `system/libkit/menu.c` | Menu builder and `GUI_MENU_SET` |
| `system/libkit/icons.py` | Generates `build/toolbar.icn` (16 × 16 icons) |
| `system/libgui/protocol.h` | New op codes and payloads |
| `system/gui/menubar.HC`, `menudrop.HC` | Global menu bar and drop-downs |
| `system/gui/syscorner.HC` | System Settings gear and its drop-down |
| `system/gui/surface.HC` | Resize events and surface replacement for pixel panes |
| `system/gui/registry.HC` | `GUI_CLASSES` answer |
| `system/create/studio.HC`, `views.HC`, `codeview.HC`, `mapview.HC`, `artview.HC`, `output.HC`, `commands.HC` | CREATE's new UI |
| `tests/integration/gui/kit_probe.c`, `kit.py` | LIBKIT tests in the guest |
| `make/kit.mk` | LIBKIT build and `test-libkit` |

---

### Task 1: LIBKIT core: interface, objects, canvas, events

**Files:**
- Create: `system/libkit/kit.h`, `system/libkit/object.c`, `system/libkit/canvas.c`, `system/libkit/event.c`, `make/kit.mk`, `tests/integration/gui/kit_probe.c`, `tests/integration/gui/kit.py`
- Modify: `Makefile` (include `make/kit.mk`, add `test-libkit` to `test`, install `/TST/KITPROBE` on `build/shell.img` the way `build/gui-probe` is installed)

**Interfaces:**
- Produces (in `kit.h`):
  - `typedef struct { int32_t x, y, w, h; } KitRect;` `typedef struct { int32_t w, h; } KitSize;`
  - Roles `KIT_ROLE_INK 0, FACE 1, LIGHT 2, DARK 3, BAR 4, CHIP 5, PANE 6, PANE_INK 7, SELECT 8, SELECT_INK 9, STATUS 10, STATUS_INK 11, ERROR 12, GO 13, STOP 14, ACCENT 15` (`KIT_ROLES 16`) and `struct KitTheme { uint8_t role[KIT_ROLES]; uint32_t stamp; const uint8_t *icons; uint32_t icon_count; };`. Task 2 fills it from the desktop. Canvas functions take a role and look up `theme->role[role]`.
  - `typedef struct { uint8_t *pixels; int32_t stride, height; KitRect clip; const struct KitTheme *theme; } KitCanvas;`
  - `typedef enum { KIT_EV_MOTION, KIT_EV_BUTTON, KIT_EV_KEY, KIT_EV_CHAR, KIT_EV_WHEEL, KIT_EV_MENU, KIT_EV_RESIZE, KIT_EV_THEME, KIT_EV_FOCUS, KIT_EV_TIMER } KitEventKind;`
  - `typedef struct { KitEventKind kind; int32_t x, y; uint32_t code; bool pressed; } KitEvent;`
  - `typedef struct { uint32_t type; int32_t number; const char *text; } KitValue;` with `KIT_VALUE_INT`, `KIT_VALUE_TEXT`, `KIT_VALUE_ICON`
  - `typedef struct KitObject KitObject;` `typedef void (*KitNotify)(KitObject *object, uint32_t what, int32_t command, void *owner);`
  - `KitClassTable` with fields `version` (`KIT_OBJECT_V1 = 1`), `name`, `size`, `init`, `destroy`, `measure`, `place`, `draw`, `event`, `get`, `set`, matching the spec's listing plus `size` (bytes of the instance) and `init(KitObject *)`.
  - `struct KitObject { const KitClassTable *table; KitRect area; KitNotify notify; void *owner; int32_t command; uint32_t flags; };` Classes embed this as their first member.
  - Notifications: `KIT_CLICKED 1`, `KIT_SELECTED 2`, `KIT_CHANGED 3`, `KIT_ACTIVATED 4`, `KIT_CLOSED 5`.
  - `KitObject *kit_create(const char *class_name, KitNotify notify, void *owner, int32_t command);` returns NULL for an unknown name or no memory. `void kit_destroy(KitObject *o);` `void kit_place(KitObject *o, KitRect r);` `void kit_draw(KitObject *o, KitCanvas *c);` `bool kit_event(KitObject *o, const KitEvent *e);` `int32_t kit_get(...)`, `int32_t kit_set(...)`.
  - `bool kit_register(const KitClassTable *table);` for application classes (CREATE's views). The table holds at most 48 classes.
  - Canvas: `kit_fill(KitCanvas *, KitRect, uint8_t role)`, `kit_bevel(KitCanvas *, KitRect, bool raised)`, `kit_text(KitCanvas *, int32_t x, int32_t y, const char *s, uint8_t fg_role, uint8_t bg_role)`, `kit_icon(KitCanvas *, int32_t x, int32_t y, uint32_t icon, bool disabled)`. All clip to `clip`. Text uses the 8 × 16 software font (`system/include/software_font.h`).
  - `bool kit_decode(uint32_t word, KitEvent *out);`

- [ ] **Step 1: Write failing probe tests** in `kit_probe.c`, each printing `PASS <name>` or `FAIL <name> <detail>`:
  - `create_unknown`: `kit_create("NoSuchClass", 0, 0, 0) == NULL`.
  - `register_create`: register a test class `Probe` of size 64, create it, check `init` ran and `table->name` is `"Probe"`, destroy it.
  - `fill_clips`: on a 16 × 16 canvas with clip `{4, 4, 8, 8}`, `kit_fill` of the whole canvas changes exactly 64 pixels.
  - `bevel_edges`: raised bevel on `{0, 0, 8, 8}` puts `light` on (0, 0) and `dark` on (7, 7), `face` on (3, 3).
  - `decode_words`: `0x02000000 | 10 << 10 | 20` → motion x 20 y 10. `0x03010001` → button 1 pressed. `0x07000041` → char 'A'. `0x0A000123` → menu command 0x123. `0x0B000000 | 600 << 11 | 400` → resize w 400 h 600. `0x0C000000` → theme.
- [ ] **Step 2: Write `kit.py`**: boot `build/shell.img` with `Machine`, run `/TST/KITPROBE`, fail on any `FAIL` line or a missing `PASS` for each expected name. Run `make test-libkit`. Expected: FAIL (no library).
- [ ] **Step 3: Implement** `object.c`, `canvas.c`, `event.c` and the `make/kit.mk` rules: `build/libkit-%.o` from `system/libkit/%.c` with `cons32cc --isa=7 -I kernel/include -I system/libgui`, and `build/libkit.o` with `cons32-ld --library` exporting the public names. Event kinds 0x0A (menu, command in bits 23:0), 0x0B (resize, width bits 10:0, height bits 20:11) and 0x0C (theme changed) are new. Add `CONS32_EVENT_MENU 10`, `CONS32_EVENT_SURFACE 11` and `CONS32_EVENT_THEME 12` to `compiler/runtime/include/cons32.h`.
- [ ] **Step 4: Run `make test-libkit`.** Expected: every probe prints PASS.
- [ ] **Step 5: Commit** `Add the LIBKIT object core, canvas and event decoding`.

### Task 2: Theme roles in the desktop and the protocol

**Files:**
- Modify: `system/gui/theme.h`, `system/gui/theme.HC`, `system/themes/FRIENDLY.THM`, `system/themes/WORK.THM`, `system/libgui/protocol.h`, `system/gui/service.HC`, `spec/abi/libgui-v1.md`
- Create: `system/libkit/theme.c`, `system/libkit/icons.py`
- Test: `tests/integration/gui/themes.sh` (extend), `tests/integration/gui/kit_probe.c`

**Interfaces:**
- Consumes: the role constants and `struct KitTheme` from Task 1. The desktop's `.THM` role names are the constant names in lower case without the prefix (`role.face`, `role.select_ink`).
- Produces: `GUI_THEME_GET 12` (reply: 16 role bytes then a 32-bit stamp), the `0x0C` event sent to every pixel pane's port after `ThemeSwitch`, and `int32_t kit_theme_load(GuiWindow *w, struct KitTheme *out);`
- Produces: icon numbers `KIT_ICON_NEW 0, OPEN 1, SAVE 2, CUT 3, COPY 4, PASTE 5, UNDO 6, FIND 7, BUILD 8, RUN 9, SPLIT 10, FOLDER 11, FILE 12, ARROW_UP 13, ARROW_DOWN 14, ARROW_LEFT 15, ARROW_RIGHT 16, GEAR 17, CLOSE 18, TREE_OPEN 19, TREE_SHUT 20`. The atlas is `/SYS/ICONS/TOOLBAR.ICN`: a 4-byte count, then 256 bytes per icon (0 transparent, else a palette index).

- [ ] **Step 1: Write failing tests.** In `themes.sh`: after `theme WORK` and `theme FRIENDLY`, a probe client's `GUI_THEME_GET` returns `role.face=75 role.light=76 role.dark=74 role.bar=68 role.chip=69 role.ink=64 role.pane=1 role.pane_ink=6 role.status=65 role.status_ink=69 role.error=2` for FRIENDLY, and only 0 and 15 for WORK. In `kit_probe.c`, `theme_event`: a client receives the `0x0C` event after a theme switch.
- [ ] **Step 2: Run** `make test-gui test-libkit`. Expected: FAIL.
- [ ] **Step 3: Implement** the `role.NAME=INDEX` keys in `ThemeKey`, with defaults that reproduce today's look when a theme omits them. For FRIENDLY, `select` is 75 with `select_ink` 64. Implement the `GUI_THEME_GET` reply in `service.HC`, the event broadcast in `ThemeSwitch`, `kit_theme_load`, and `icons.py`, which draws the 21 icons with the workstation colours as in the mockup. Install the atlas on every desktop image in `make/gui.mk`. Document the message, the event, the keys and the atlas format in `libgui-v1.md`.
- [ ] **Step 4: Run** `make test-gui test-libkit test-logo`. Expected: PASS.
- [ ] **Step 5: Commit** `Give themes toolkit roles and serve them over gui.v1`.

### Task 3: Containers: Stack, Split, Tabs

**Files:** Create `system/libkit/stack.c`, `split.c`, `tabs.c`. Test: `kit_probe.c`.

**Interfaces:**
- Produces classes `"Stack"`, `"Split"`, `"Tabs"` and helpers:
  - `void kit_stack_add(KitObject *stack, KitObject *child, int32_t fixed);` where `fixed > 0` is pixels and 0 means flexible. Set the direction with `kit_set(stack, KIT_PROP_VERTICAL, ...)`.
  - `void kit_split_set(KitObject *split, KitObject *a, KitObject *b, bool vertical, int32_t permille);` keeps the proportion on resize. The divider is 4 px. Dragging it changes the proportion. Each side has a minimum of 48 px.
  - `int32_t kit_tabs_add(KitObject *tabs, const char *label, KitObject *child, bool closable);` `void kit_tabs_select(KitObject *tabs, int32_t index);` `void kit_tabs_remove(KitObject *tabs, int32_t index);` Selecting sends `KIT_SELECTED`, and the close box sends `KIT_CLOSED` with the tab index in `command`.
- Properties used later: `KIT_PROP_VERTICAL 1`, `KIT_PROP_TEXT 2`, `KIT_PROP_ICON 3`, `KIT_PROP_ENABLED 4`, `KIT_PROP_CHECKED 5`, `KIT_PROP_SELECTED 6`, `KIT_PROP_VALUE 7`, `KIT_PROP_RANGE 8`.

- [ ] **Step 1: Write failing probes:** `stack_layout` (fixed 20 + flexible in 100 px gives 20 and 80), `split_ratio` (500 permille in 204 px gives 100 | 4 | 100, and after a re-place at 404 px gives 200 | 4 | 200), `split_min` (dragging the divider to 10 px stops at 48), `tabs_switch` (clicking the second tab label notifies `KIT_SELECTED` and draws only the second child), `tabs_close` (the close box notifies `KIT_CLOSED` 1), `theme_redraw` (Review Focus 3: after the theme stamp changes, a redraw of a Tabs holding a Dialog uses only the new roles' indices).
- [ ] **Step 2: Run** `make test-libkit`. Expected: FAIL.
- [ ] **Step 3: Implement** the three classes. Tab strips use `bar`, `chip` for the active tab, and a raised bevel.
- [ ] **Step 4: Run** `make test-libkit`. Expected: PASS.
- [ ] **Step 5: Commit** `Add LIBKIT Stack, Split and Tabs containers`.

### Task 4: Controls: Label, Button, IconBar, Tooltip, ScrollBar, StatusLine

**Files:** Create `system/libkit/label.c`, `button.c`, `iconbar.c`, `tooltip.c`, `scrollbar.c`, `status.c`. Test: `kit_probe.c`.

**Interfaces:**
- `int32_t kit_iconbar_add(KitObject *bar, uint32_t icon, int32_t command, const char *tip);` with `tip` like `"Run (F5)"`, and `kit_iconbar_separator(KitObject *bar)`. `kit_iconbar_enable(KitObject *bar, int32_t command, bool on)`. Buttons are 24 × 22 with a 16 × 16 icon. A click notifies `KIT_CLICKED` with the command. Hovering 500 ms (two `KIT_EV_TIMER` ticks of 250 ms from the window host) shows the tooltip. Hover also notifies `KIT_CHANGED` with the command so the owner can put a description in the status line.
- ScrollBar: `KIT_PROP_RANGE` packs total and visible as `total << 16 | visible`. `KIT_PROP_VALUE` is the first visible line. Arrows use `KIT_ICON_ARROW_*`, never characters. Changes notify `KIT_CHANGED`.
- StatusLine: `kit_status_text(KitObject *s, const char *left)` and `kit_status_field(KitObject *s, int32_t i, const char *text)`, with up to 3 right-hand fields. It draws in `status` and `status_ink`.

- [ ] **Step 1: Write failing probes:** `iconbar_click`, `iconbar_disabled` (no notify), `tooltip_delay` (no tooltip after one tick, tooltip text drawn after two), `scrollbar_drag` (dragging the thumb from top to bottom of a range of 100 lines with 20 visible gives value 80), `scrollbar_icons` (no `^` or `v` glyph pixels: the arrow cells match the atlas icon), `status_fields`.
- [ ] **Step 2: Run** `make test-libkit`. Expected: FAIL.
- [ ] **Step 3: Implement** the six classes.
- [ ] **Step 4: Run** `make test-libkit`. Expected: PASS.
- [ ] **Step 5: Commit** `Add LIBKIT controls and icon toolbars`.

### Task 5: Data views: Tree, List, TextField

**Files:** Create `system/libkit/tree.c`, `list.c`, `textfield.c`. Test: `kit_probe.c`.

**Interfaces:**
- Tree: `int32_t kit_tree_add(KitObject *t, int32_t parent, const char *label, uint32_t icon, int32_t command);` with parent −1 for the root, at most 64 nodes. `kit_tree_expand(KitObject *t, int32_t node, bool open)`. A single click notifies `KIT_SELECTED`. A double click (two presses within 400 ms on the same row) or Enter notifies `KIT_ACTIVATED` with the node's command. Rows are 16 px with `TREE_OPEN` and `TREE_SHUT` icons.
- List: `kit_list_clear`, `int32_t kit_list_add(KitObject *l, const char *text, uint32_t icon)`, the same select and activate rules, and an integrated ScrollBar when rows overflow.
- TextField: `KIT_PROP_TEXT` gets and sets up to 127 bytes. Enter notifies `KIT_ACTIVATED`. It handles Left, Right, Home, End, Backspace and Delete. Text wider than the field scrolls to keep the caret visible.

- [ ] **Step 1: Write failing probes:** `tree_expand`, `tree_activate_double`, `tree_single_no_activate`, `list_scroll`, `text_edit` (type "ab", Left, "X" gives "aXb"), `text_overflow` (Review Focus 5: 127 characters in a 10-character field keep the caret visible and never write past the field).
- [ ] **Step 2: Run** `make test-libkit`. Expected: FAIL.
- [ ] **Step 3: Implement** the three classes.
- [ ] **Step 4: Run** `make test-libkit`. Expected: PASS.
- [ ] **Step 5: Commit** `Add LIBKIT Tree, List and TextField`.

### Task 6: Window host and resizable surfaces

**Files:**
- Create: `system/libkit/window.c`, `system/gui/surface.HC`
- Modify: `system/libgui/client.c`, `system/libgui/protocol.h`, `system/gui/service.HC`, `system/gui/drag.HC`, `system/gui/windows.HC` (`DeskZoom`), `make/gui.mk` (`LIBGUI_NAMES`), `spec/abi/libgui-v1.md`
- Test: `tests/integration/gui/client.py` (extend), `kit_probe.c`

**Interfaces:**
- Protocol: `GUI_OPEN_KIT 13` takes a `GuiOpenRequest` followed by `int32_t min_w, min_h`. It opens a resizable pixel pane in the DESKTOP frame, and switches to DESKTOP if MAIN is showing. Its reply matches `GUI_OPEN`. `GUI_SURFACE 14` takes `{int32_t old_handle, new_handle, width, height}` and replaces the pane's shared range. Widths are multiples of 4, at most 1024 × 704. When a resizable pane's size changes on release of `[#]`, on zoom or on restore, the GUI posts `0x0B000000 | h << 11 | w` with the new content size. It keeps showing the old image clipped until `GUI_SURFACE` arrives. The sizing gesture stops at the minimum size.
- LIBGUI: `int32_t gui_open_kit(GuiWindow *w, const char *title, int32_t width, int32_t height, int32_t min_w, int32_t min_h);` shares `gui_open`'s validation and shared-range setup. `int32_t gui_resize(GuiWindow *w, int32_t width, int32_t height);` allocates the new range, sends `GUI_SURFACE`, frees the old range on success and updates `w->width` and `w->height`.
- LIBKIT: `typedef struct KitWindow KitWindow;` `KitWindow *kit_window_open(const char *title, int32_t w, int32_t h, int32_t min_w, int32_t min_h);` `void kit_window_root(KitWindow *kw, KitObject *root);` `int32_t kit_window_step(KitWindow *kw);` polls up to 16 events, dispatches them (resize → `gui_resize` then `kit_place` on the root; theme → `kit_theme_load` then full redraw; others → focus or capture routing), sends 250 ms timer ticks, redraws damaged objects and presents with `gui_present_rect` or `gui_present`. It returns 0 to continue or a negative error when the window has closed. `void kit_window_damage(KitWindow *kw, KitRect r);` `const struct KitTheme *kit_window_theme(KitWindow *kw);` `void kit_window_close(KitWindow *kw);`

- [ ] **Step 1: Write failing tests.** In `client.py`: a probe opens 400 × 300 resizable with minimum 320 × 200, the test drags `[#]` to grow the window, and the probe sees `0x0B` with the snapped size, calls `gui_resize`, and the frame shows the new image. Dragging below the minimum stops at 320 × 200 (Review Focus 1). Zoom then restore sends two events. `main_launch`: with MAIN showing, a probe opening with `gui_open_kit` switches the session to DESKTOP. In `kit_probe.c`, `window_relayout`: a Split root re-places after a synthetic resize event.
- [ ] **Step 2: Run** `make test-libgui test-libkit`. Expected: FAIL.
- [ ] **Step 3: Implement.** `surface.HC` holds the pane-side logic: minimum enforcement, the posted event, validation of `GUI_SURFACE` (same task, sizes, an old handle that matches) and remapping. Keep `drag.HC` and `windows.HC` changes to calls into it. Non-resizable pixel panes keep today's behaviour. Document both messages and the event in `libgui-v1.md`.
- [ ] **Step 4: Run** `make test-libgui test-libkit test-gui test-logo`. Expected: PASS.
- [ ] **Step 5: Commit** `Let toolkit windows resize through gui.v1 surface replacement`.

### Task 7: Dialog and FileDialog

**Files:** Create `system/libkit/dialog.c`, `system/libkit/filedialog.c`. Test: `kit_probe.c`, and `tests/integration/gui/kit.py` with a disk fixture.

**Interfaces:**
- `KitObject *kit_dialog_open(KitWindow *kw, const char *title, KitObject *content, const char *ok, const char *cancel);` centres a bevelled panel over the window, captures input until closed, and notifies `KIT_ACTIVATED` (OK) or `KIT_CLOSED` (Cancel or Escape) to the owner given at creation.
- `KitObject *kit_file_dialog(KitWindow *kw, const char *title, const char *start_path, bool save, KitNotify notify, void *owner, int32_t command);` lists entries with `DirList` (as `system/tools/tool.HC` `ToolList` does), folders first with `KIT_ICON_FOLDER`. Double-clicking a folder enters it, and `..` goes up. OK delivers the full path through `kit_get(dialog, KIT_PROP_TEXT)`. Paths are at most 127 bytes.

- [ ] **Step 1: Write failing probes:** `dialog_modal` (clicks outside the panel reach no other object), `file_list` (a fixture folder `/WORK/FD/` with `A.SPR`, `B.MUS` and folder `SUB` lists `SUB` first), `file_enter_up`, `file_missing` (Review Focus 5: start path `/WORK/NOPE` shows an empty list, keeps the path editable, and OK is disabled), `file_empty_folder`.
- [ ] **Step 2: Run** `make test-libkit`. Expected: FAIL.
- [ ] **Step 3: Implement** both classes.
- [ ] **Step 4: Run** `make test-libkit`. Expected: PASS.
- [ ] **Step 5: Commit** `Add LIBKIT dialogs and the first file picker`.

### Task 8: Resize robustness across the toolkit

**Files:** Modify `system/libkit/window.c` and any class whose `place` misbehaves. Test: `kit_probe.c`.

- [ ] **Step 1: Write failing probes:** `tiny_place` (Review Focus 1: placing every class into `{0, 0, 8, 8}` and drawing it on a 400 × 300 canvas changes no pixel outside that rectangle), `resize_storm` (ten resize events in one poll batch end with exactly one `gui_resize` to the last size), `theme_mid_resize` (a theme event between a resize event and its `GUI_SURFACE` reply redraws once at the new size).
- [ ] **Step 2: Run** `make test-libkit`. Expected: FAIL for whichever classes draw outside their area.
- [ ] **Step 3: Fix** by clipping in `kit_draw` to `o->area ∩ canvas clip` and coalescing resize events in `kit_window_step`.
- [ ] **Step 4: Run** `make test-libkit`. Expected: PASS.
- [ ] **Step 5: Commit** `Keep toolkit drawing inside its area under resizes and theme changes`.

### Task 9: Global menu bar

**Files:**
- Create: `system/libkit/menu.c`, `system/gui/menubar.HC`, `system/gui/menudrop.HC`
- Modify: `system/libgui/protocol.h`, `system/gui/service.HC`, `system/gui/route.HC`, `system/gui/desktop.HC`, `system/gui/gui.h`, `spec/abi/libgui-v1.md`
- Test: `tests/integration/gui/menus.py` (new, added to `test-gui-v2`)

**Interfaces:**
- Protocol: `GUI_MENU_SET 15` carries a `KSharedRange` holding `{uint32_t count; GuiMenuItem items[count]}`, with at most 128 items. `typedef struct { uint8_t depth; uint8_t flags; uint16_t key_label; int32_t command; char label[24]; char key[12]; } GuiMenuItem;` Depth 0 is a menu title and depth 1 an item. Flags: `GUI_MENU_DISABLED 1`, `CHECKED 2`, `SEPARATOR 4`. `key_label` is unused (0) in v1. An `&` before a letter in a depth-0 label marks the Alt mnemonic. Each `GUI_MENU_SET` replaces the pane's tree and bumps a generation number.
- Choosing posts `0x0A000000 | command` (24 bits) only if the pane's generation still equals the one the drop-down opened with (Review Focus 2).
- LIBKIT: `KitMenu *kit_menu_begin(void);` `void kit_menu_title(KitMenu *m, const char *label);` `void kit_menu_item(KitMenu *m, const char *label, const char *key, int32_t command, uint32_t flags);` `void kit_menu_separator(KitMenu *m);` `int32_t kit_menu_send(KitWindow *kw, KitMenu *m);` `void kit_menu_enable(KitWindow *kw, int32_t command, bool on);` resends the tree.
- Desktop: in the DESKTOP frame with a workstation theme, row 0 shows the focused pane's application name (its window title up to the first space) in bold, then its menu titles. Without a menu tree the desktop shows its own `Desktop` menu: `New Shell`, `Arrange Windows`, `Show MAIN`. Click opens a drop-down. Alt plus a mnemonic letter opens that menu, and the GUI consumes that letter's key and char events. Arrows move, Enter chooses and Escape closes. F10 is unchanged. Drop-downs use `bar`, the bevels, highlight in `select` and `select_ink`, and the existing window shadow routine. `MAIN` moves from row 0 to the taskbar's left end beside `DESKTOP`.

- [ ] **Step 1: Write failing tests** in `menus.py`, driving a probe client that sends File (`&File`: New, Save `Ctrl+S`, separator, Quit) and Edit:
  - `bar_shows_menus`: `frame_read` row 0 finds the File title, and the glyph text reads `Probe File Edit`.
  - `click_choose`: click File, then Save, and the probe receives `0x0A` with Save's command.
  - `alt_mnemonic`: Alt+F opens File, Down and Enter choose New, and the probe receives no `F` char event.
  - `stale_tree`: open File, have the probe send a new tree, click the old Save position, and no command arrives.
  - `disabled_item`: a disabled item sends nothing.
  - `f10_cmdline`: F10 still focuses the command line.
  - `no_menu_pane`: focusing the shell shows the `Desktop` menu.
- [ ] **Step 2: Run** `make test-gui-v2`. Expected: FAIL.
- [ ] **Step 3: Implement.** Keep drawing in `menubar.HC` and `menudrop.HC` and input in `route.HC` calls. Document the message, the event, the mnemonic rule and the Desktop menu in `libgui-v1.md`.
- [ ] **Step 4: Run** `make test-gui test-libgui test-logo test-create`. Expected: PASS.
- [ ] **Step 5: Commit** `Add the global menu bar for toolkit windows`.

### Task 10: System corner, class registry, Logo object, MAIN launches

**Files:**
- Create: `system/gui/syscorner.HC`, `system/gui/registry.HC`
- Modify: `system/gui/route.HC` (remove the `LogoHit` branch), `system/gui/launcher.HC`, `system/gui/objects.HC` (add `LOGO.OBJ` with `CLASS=program`, `TARGET=/BIN/LOGO` and the logo icon), `system/gui/service.HC` (`ClientOpen`), `system/libgui/protocol.h`, `spec/abi/libgui-v1.md`
- Test: `tests/integration/gui/menus.py`, `tests/integration/gui/objects.py`, `tests/integration/gui/logo.py`

**Interfaces:**
- The gear (`KIT_ICON_GEAR`) is drawn at the right end of row 0. Its drop-down lists every theme in `/SYS/THEMES` (checked = current) and `About CONS-32`, which opens a small text pane with the version line. Choosing a theme runs `ThemeSwitch`.
- `GUI_CLASSES 16` replies with up to 32 entries of `{char name[16]; uint32_t version; uint32_t where;}`, where `GUI_CLASS_IN_APP = 1`. It lists the built-in LIBKIT class names from Tasks 3 to 7.
- [ ] **Step 1: Write failing tests:** `gear_menu` (row 0's right end has the gear, clicking it lists FRIENDLY and WORK, choosing WORK switches theme), `no_logo_button` (no `Logo` text on row 0), `logo_object` (the desktop shows a Logo object and opening it starts Logo in a window, in `objects.py`), `classes_query` (the probe receives `Stack`, `Split`, `Tabs`, `IconBar`, `Tree`, `List`, `TextField`, `Dialog` and `FileDialog`).
- [ ] **Step 2: Run** `make test-gui test-logo`. Expected: FAIL.
- [ ] **Step 3: Implement.** Update `libgui-v1.md`, including the corner and the removal of the Logo button.
- [ ] **Step 4: Run** `make test-gui test-libgui test-logo`. Expected: PASS.
- [ ] **Step 5: Commit** `Replace the Logo corner with System Settings and add the class registry`.

### Task 11: CREATE studio shell on LIBKIT

**Files:**
- Create: `system/create/studio.HC` (window, layout, event loop), `system/create/commands.HC` (menus, toolbar, command dispatch), `system/create/views.HC` (document registry: open, close, split)
- Modify: `system/create/create.HC` (entry point keeps project selection and argument parsing, then calls `StudioRun`), `make/gui.mk` (CREATE links `build/libkit.o`)
- Remove: the tab strip and hint lines from `system/create/render.HC`
- Test: `tests/integration/gui/create.py` (switch `test()` to `build/compat/default.img`, opening CREATE through the desktop)

**Interfaces:**
- The window title is the project name. It opens at 1024 × 704 with a minimum of 640 × 400 and is resizable.
- Layout: a vertical Stack of the IconBar (28 px), a body Split (tree | documents, 200 permille) and the StatusLine (16 px). The documents side is a vertical Split of the documents area (a Tabs, or a horizontal Split of two Tabs when split) and the Output Tabs (780 permille).
- Commands (`CMD_` numbers in `commands.HC`): `NEW_PROJECT 1, OPEN_PROJECT 2, SAVE 3, SAVE_ALL 4, CLOSE_TAB 5, QUIT 6, UNDO 10, CUT 11, COPY 12, PASTE 13, SELECT_ALL 14, FIND 15, SPLIT 20, SHOW_TREE 21, SHOW_OUTPUT 22, IMPORT_SPRITE 30, IMPORT_TILES 31, IMPORT_MUSIC 32, CLEAR_MUSIC 33, BUILD 40, RUN 41, HELP 50`. Menus match the spec. `FIND` ships disabled.
- Toolbar, in order with separators: New project, Open project, Save | Cut, Copy, Paste, Undo, Find | Build, Run | Split. Tooltips: `New Project`, `Open Project`, `Save (Ctrl+S)`, `Cut (Ctrl+X)`, `Copy (Ctrl+C)`, `Paste (Ctrl+V)`, `Undo (Ctrl+Z)`, `Find`, `Build`, `Run (F5)`, `Split`.
- Tree: the project name. `Source` holds the source file. `World` holds `Map`, `Sprites 0` to `Sprites 3`, `Tiles` and `Music`. Activating a node opens or selects its view.
- `views.HC`: `I32 ViewOpen(I32 kind, I32 index)`, where kinds are `VIEW_CODE 0, MAP 1, SPRITES 2, TILES 3, MUSIC 4`. Opening an already-open view selects its tab. `U0 ViewSplit()` toggles the split by moving the selected tab to the second Tabs.
- Escape no longer quits. Quit asks to save when edits are pending (a Dialog with Save, Discard and Cancel).

- [ ] **Step 1: Write failing tests** in `create.py`: `studio_layout` (after launch, row 0 reads `Create File Edit View Project Build Help`, the tree shows the project node and the toolbar has 11 icon buttons), `studio_resize` (shrink the window with `[#]` to 700 × 450, then zoom: each time the tree, tabs, Output pane and status line are re-placed inside the window, and the size never goes below 640 × 400), `quit_prompts` (an edit then Quit shows the Save, Discard and Cancel dialog), and the existing per-language checks, unchanged, through the desktop image.
- [ ] **Step 2: Run** `make test-create`. Expected: FAIL.
- [ ] **Step 3: Implement** the shell with placeholder views that show the view's name, so the layout and command dispatch can be tested before the real views exist.
- [ ] **Step 4: Run** `make test-create test-libkit`. Expected: PASS for the layout and quit tests. The per-language build and play checks still pass, because `project.HC` is unchanged.
- [ ] **Step 5: Commit** `Rebuild CREATE's frame on LIBKIT with a global menu and icon toolbar`.

### Task 12: Code view

**Files:**
- Create: `system/create/codeview.HC` (a `CodeView` class registered with `kit_register`)
- Modify: `system/create/source.HC`, `system/create/syntax.HC` (drawing goes through `KitCanvas` and roles)
- Test: `create.py`

**Interfaces:**
- `CodeView` wraps the existing buffer, caret, undo and syntax colouring. It adds a vertical ScrollBar and a clickable caret, keeps CREATE v1's editor keys, and has `KIT_PROP_VALUE` = caret line. Syntax colours stay in the theme's 16 entries. Background `pane`, text `pane_ink`. The line from the last build's first error is filled with `error`.
- `U0 CodeGoto(I32 line)` moves the caret and scrolls it into view.
- The status line shows `Ln L, Col C`.

- [ ] **Step 1: Write failing tests:** `code_click_caret` (a click on line 5, column 3 makes the status read `Ln 5, Col 3`), `code_scroll` (a 60-line file scrolls with the bar), `code_keys` (Ctrl+Z after a typed letter restores the text).
- [ ] **Step 2: Run** `make test-create`. Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `make test-create`. Expected: PASS.
- [ ] **Step 5: Commit** `Move CREATE's code editor into a toolkit view`.

### Task 13: Output pane and jump to error

**Files:** Create `system/create/output.HC`. Modify `system/create/project.HC` (collect diagnostics into the Output List instead of the Log tab). Test: `create.py`.

**Interfaces:**
- The Output Tabs has one tab, `Build`, holding a List of diagnostic lines and a final summary (`Build succeeded` or `Build failed: N errors`).
- `Bool DiagParse(const U8 *line, U8 *file, I32 *number)` recognises `FILE(LINE)` and `FILE:LINE:`. Activating a line whose file is the project's source opens the code view and calls `CodeGoto`. Other lines, and lines whose file is not in the project, do nothing (Review Focus 4).
- F5 and Run save, build, and on success lend the display as today. On failure they select the Build tab and do not run.

- [ ] **Step 1: Write failing tests:** `build_error_jump` (introduce a syntax error at line 16, Build, double-click the first diagnostic, and the status shows `Ln 16`), `foreign_diag` (a linker line naming `LIBC.O` and a Lisp error with no line do nothing when activated), `run_fails_to_output`.
- [ ] **Step 2: Run** `make test-create`. Expected: FAIL.
- [ ] **Step 3: Implement.** Delete the F4 Log screen.
- [ ] **Step 4: Run** `make test-create`. Expected: PASS.
- [ ] **Step 5: Commit** `Show CREATE build diagnostics in an Output pane that jumps to the line`.

### Task 14: Map, sprite, tile and music views with the file picker

**Files:** Create `system/create/mapview.HC` and `system/create/artview.HC` (Sprites, Tiles, Music). Modify `system/create/assets.HC` (imports take a path argument instead of the typed field). Remove the F2 and F3 screens from `render.HC` and `input.HC`. Test: `create.py`.

**Interfaces:**
- `MapView`: the existing map editor with its 16-swatch palette as a toolkit view. It keeps the 0 to F keys, drag to paint, right drag to erase and Z to undo.
- `ArtView` (`kind` Sprites n, Tiles or Music): the current previews. Buttons `Import…` and, for music, `Clear`. `Import…` opens `kit_file_dialog` starting in `/WORK`, and OK calls the existing import routine with the chosen path. The Project menu's import commands open the same dialog for the selected target.

- [ ] **Step 1: Write failing tests:** `map_paint` (painting in the split map view while the code view shows on the other side changes `WORLD.DAT` after Save), `import_sprite_dialog` (Import Sprite, choose `/WORK/PIXEL.SPR` in the dialog, and Sprites 0 shows the new art), `import_music`, `clear_music`.
- [ ] **Step 2: Run** `make test-create`. Expected: FAIL.
- [ ] **Step 3: Implement.** Delete `render.HC` and `input.HC` once nothing calls them, or reduce them to what the views still share.
- [ ] **Step 4: Run** `make test-create test-pixel test-music`. Expected: PASS.
- [ ] **Step 5: Commit** `Turn CREATE's map and art screens into toolkit views with a file picker`.

### Task 15: Acceptance, documentation and the full suite

**Files:** Modify `spec/tools/create-v1.md` (the Workspace table becomes menus, toolbar, tree, views and Output). Create `tests/integration/gui/kit_frame.py` (added to `test-gui-v2`). Modify `README.md` (CREATE description).

- [ ] **Step 1: Write the frame check** `kit_frame.py`: open CREATE under FRIENDLY and WORK, `frame_read` the whole window in 64 × 64 tiles with `layer: raster`, and fail if any chrome pixel (outside the code, map and art content rectangles) uses an index that is not one of the theme's 16 roles.
- [ ] **Step 2: Run** `make test-gui-v2`. Expected: PASS. Fix any class still drawing a fixed index.
- [ ] **Step 3: Update** `spec/tools/create-v1.md` and the README.
- [ ] **Step 4: Screenshot review.** Capture CREATE with the code and map split and the Output pane showing an error (the session's frame-stitching script approach: `frame_read` tiles into a PPM). Compare it with `docs/superpowers/specs/2026-12-17-create-mockup.html` and send both to the owner.
- [ ] **Step 5: Run** `PATH="/usr/bin:$PATH" make test-all`. Expected: PASS.
- [ ] **Step 6: Commit** `Document the CREATE studio and check toolkit windows use only theme roles`.
