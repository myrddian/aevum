<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# GUI object toolkit and the CREATE studio

Status: design, 2026-12-17. Covers the first two steps of the desktop work the owner
ordered: (1) an object model and toolkit for the V2 desktop, and (2) CREATE rebuilt on
it as the reference application. Music and Pixel move onto the toolkit next, under their
own plan. The folder window, object menus, a shared component loader and embedding come
after that, each with its own design.

## Why

A screenshot review of the V2 desktop on 2026-12-17 found that every application draws
its own controls. LIBGUI is only a window protocol and a clipboard (about 450 lines), and
`system/gui/paint.HC` offers `Box`, `Border` and `Text`. On top of that, Music, Pixel and
CREATE each hand-write a `Button()` with fixed palette indices, while Logo has its own
menu bar, coloured buttons and a slider. The result has at least three control styles,
mixed title case and no shared menus, toolbars, lists or file picker.

The owner's goal for the desktop is OS/2 Workplace Shell 2.1 behaviour (objects, a
central launcher, extensibility) with an SGI 4Dwm / Amiga look. The owner picked the
editors, CREATE above all, as the place where uniformity matters most. CREATE should
feel like the original Visual C++ Developer Studio, which was slick for its time. The
current CREATE hides commands as tabs (`F5 RUN`, `F6 SAVE`), shows one view at a time,
keeps compiler errors on a separate tab, imports art by typing a path, and uses about half
the screen.

The owner also wants the GUI to become an object server, with the toolkit as the first
set of object classes it serves. Workplace Shell was built on IBM's SOM for the same
reason: it makes the desktop extensible by anyone who writes a class.

## Decisions the owner made

These are settled. Change them only with the owner.

- **Two tiers.** Logo keeps its own style, because it runs both in a desktop window and
  full screen and is meant for children. The editors (CREATE, Music, Pixel) become one
  uniform family.
- **One menu bar for the whole screen.** The bar at the top of the screen shows the
  focused application's menus, as on the Macintosh. Applications that use the toolkit
  have no menu bar of their own.
- **System Settings in the top-right corner.** The `Logo` launcher button that sits
  there now goes away.
- **No windows inside windows.** Inside an application, documents are tabs, and a tab
  area can be split so two documents tile side by side. Whether an application opens a
  document as a separate desktop window instead is the application's choice.
- **Icons, not words, on toolbars.**
- **The current theme.** The toolkit keeps the existing 4Dwm/Amiga look of the desktop:
  periwinkle bevelled frames, blue-grey bars, dark navy panes, and drop shadows. Some
  tweaks to the theme are expected.
- **The application draws (approach A).** Toolkit objects run inside the application
  and draw into the application's window image, as applications already do. The desktop
  draws only the window frames, the global menu bar with its drop-downs, and the system
  corner.
- **The GUI is an object server, and the toolkit is its first set of classes.** Objects
  follow one COM-style interface. This round builds only in-process objects. Later,
  embedding a whole editor (for example Pixel inside CREATE) runs the object out of
  process, in a host task of its own, which need not be the GUI.
- **Desktop only.** CREATE, Music and Pixel run in the desktop and need not run full
  screen without it. Logo remains the only application that does both.
- **DESKTOP mode only.** The toolkit, the global menu bar and the system corner work in
  the floating DESKTOP frame, where the 4Dwm look and the window frames live. They are
  not required in the tiled MAIN frames.
- **Toolkit windows resize.** Moving the sizing control or zooming a toolkit window
  re-lays out its contents.

The approved visual target is the version 4 mockup,
[2026-12-17-create-mockup.html](2026-12-17-create-mockup.html).

## Goals

1. A COM-style object interface for GUI objects, usable from C99 and HolyC32.
2. A class registry: the GUI announces object classes, and applications create objects
   by class name.
3. The first classes: the controls CREATE needs (listed under Toolkit classes).
4. Theme roles so that every class draws in the theme's colours, never in fixed indices.
5. A global menu bar drawn by the desktop for the focused window, with keyboard access.
6. A system corner in the top-right that opens System Settings items.
7. CREATE rebuilt in the Developer Studio layout on the toolkit, with no loss of current
   function.

## Non-goals for this round

- Porting Music and Pixel. They follow under their own plan, reusing these classes.
- The folder window, right-click object menus and a central launcher.
- A loader for shared code. Every application links the toolkit statically, as it links
  LIBGUI today.
- Out-of-process objects and embedding. The interface must allow them, and nothing
  implements them.
- Any change to Logo beyond removing its launcher from the corner.
- The future of the tiled MAIN mode. The owner questioned its value on 2026-12-17. A
  tiling command inside the desktop might replace it, but that is a separate decision.
- Asynchronous builds and a Stop command.
- Editing a project's sprites or score in place in Pixel or Music. That belongs with
  embedding.
- Any change to the ISA, machine timing, kernel ABI or the game cart runtime.

## Anti-goals

The work fails, even if it runs, if any of these happen:

- Toolbars carry words instead of icons, or CREATE keeps a menu bar inside its window.
- Child windows appear inside an application window (MDI).
- A toolkit class draws with a fixed palette index instead of a theme role.
- Logo's ability to run full screen without the desktop breaks.
- Application-specific drawing code is added to the toolkit or to `paint.HC`.
- A file or routine is packed to pass `make check` instead of being split.
- CREATE loses a feature that works today: C, HolyC32 and Lisp projects, the map editor,
  art and music import, building, running with Q or Escape to return, stamps checked
  before saving, undo.

## How things work today

- **Windows.** `gui_open` creates a shared memory range holding a 4-byte header and two
  8-bit indexed images of the window size (`system/libgui/client.c`). The application
  draws into `gui_pixels()` and calls `gui_present()` or `gui_present_rect()`. Windows are
  at most 1,024 × 768, with a width that is a multiple of 4.
- **Events.** The GUI sends each event to the application's port as a message whose type
  is the event word. `gui_poll` returns it. Mouse motion is `0x02000000 | y << 10 | x` and
  button changes are `0x03000000 | pressed << 16 | button`, as the desktop host encodes
  them (`simulator/desktop/input.odin`).
- **Protocol.** The `gui.v1` service carries open, present, present-rect, close, console
  panes and the clipboard (`system/libgui/protocol.h`). The clipboard already carries
  typed parts (`TEXT`, `PXL8`).
- **Palette.** Themes own entries 0 to 15 (`/SYS/THEMES/*.THM`). The desktop chrome
  uses a 32-colour workstation palette generated by `system/gui/workstation.py`, drawn at
  indices 64 and above. Logo loads its own 16 colours at entries 240 to 255.
- **Chrome colours** sampled from the running desktop: frame face `#9097d7`, light bevel
  `#b3bcf5`, dark bevel `#7073b7`, bars `#aebbc9`, light chips `#d1dae4`, ink `#101427`,
  panes `#1d2b53`, status strip `#282f48`. Window shadows darken the wallpaper with a hard
  offset.
- **Desktop objects.** Desktop items are `.OBJ` files with `CLASS`, `TARGET` and `ICON`
  (`system/gui/objects.HC`). That model is the Workplace Shell side. It is related to but
  separate from the GUI object classes in this design, which are in-application controls.
- **CREATE.** A project holds one source file (C, HolyC32 or Lisp, at most 8,192 bytes)
  and `WORLD.DAT`, which embeds the map, four sprite banks, sixteen tiles and a score
  ([CREATE v1](../../../spec/tools/create-v1.md)). F5 saves, builds and lends the display
  to the game on a private virtual console.

## Approaches considered

| Approach | Trade-off | Outcome |
| --- | --- | --- |
| A. Applications draw toolkit objects into their own window image | Matches how every application works today. Custom editor panes mix freely with controls. Hover and press feedback stays local. Applications redraw when the theme changes, and each carries a copy of the toolkit. | **Chosen** |
| B. The desktop draws controls that applications describe | Consistency is enforced and theme changes are instant. The protocol grows large, every hover becomes a message, and editor panes still need application images. | Rejected |
| C. User interfaces described in Lisp for the object desktop | The editors are C and HolyC32. | Dropped |

The owner then extended A: the GUI is an object server with a COM-style interface, so the
same classes can later be loaded once, or run out of process for embedding.

## The object model

Every GUI object is a pointer to a structure whose first field points to a table of
functions, in the COM manner. The table is the class's interface. Calls go through it, so
code that hosts an object does not know whether the object is a button or a whole editor.

```c
typedef struct GuiObject GuiObject;

typedef struct GuiClassTable {
    uint32_t version;                       /* GUI_OBJECT_V1 */
    const char *name;                       /* "Button", "Tree" ... */
    void (*destroy)(GuiObject *self);
    void (*measure)(GuiObject *self, GuiSize *wanted);
    void (*place)(GuiObject *self, GuiRect area);
    void (*draw)(GuiObject *self, GuiCanvas *canvas);
    int32_t (*event)(GuiObject *self, const GuiEvent *event);
    int32_t (*get)(GuiObject *self, uint32_t property, GuiValue *out);
    int32_t (*set)(GuiObject *self, uint32_t property, const GuiValue *value);
} GuiClassTable;

struct GuiObject {
    const GuiClassTable *table;
};
```

This listing shows the shape, not final names. The builder settles names and the exact
set of entries.

- **Canvas.** `draw` receives a canvas: the window image, its width, a clip rectangle and
  the theme roles. An object never draws outside its clip.
- **Events.** `event` receives a decoded event (pointer motion, button, key, wheel, focus,
  timer, theme changed) and returns whether it consumed it. An object reports results to
  its owner through a notification callback that the owner supplies at creation, for
  example `clicked`, `selected`, `changed` or `activated`, with the object and an
  application-chosen command number.
- **Properties.** `get` and `set` with numbered properties and a small tagged value type
  (integer, string pointer, icon number). This keeps the table the same for every class
  and gives out-of-process objects something they can marshal later.
- **Containers.** A container class (Split, Tabs, Stack) owns children and forwards
  measure, place, draw and events to them. The application holds one root object per
  window.
- **Lifetime.** The creator owns an object and destroys it. There is no reference counting
  this round. The builder may add it if embedding needs it.
- **HolyC32.** The interface is a C99 header. HolyC32 applications already include C
  runtime headers (`cons32_gui.h`), so they use the same header.

### Class registry

- The application asks for an object by class name:
  `gui_object_create("Button", owner, notify)`. This round, the name resolves in a class
  table linked into the application with the toolkit.
- The GUI keeps the registry of classes it serves and answers a new `gui.v1` query that
  lists class names, versions and where each runs. This round every entry says
  "in the application". The out-of-process and shared-loader cases appear here later
  without changing applications.
- *Claude's call:* this round the GUI's registry lists only the built-in toolkit classes.
  Applications do not register their own classes over `gui.v1`, and
  `gui_object_create` never contacts the GUI. CREATE's document views are classes in
  CREATE's own linked table. Registration by applications arrives with the shared loader.
- A class name is unique and versioned through its table's `version` field.

## Theme roles

Toolkit classes draw only with theme roles. Each role names a palette entry. Proposed
roles and their current values:

| Role | Use | Current colour |
| --- | --- | --- |
| `ink` | text on faces and bars | `#101427` |
| `face` | control and frame face | `#9097d7` |
| `light` | top-left bevel edge | `#b3bcf5` |
| `dark` | bottom-right bevel edge | `#7073b7` |
| `bar` | menu bar, toolbar, tab strip | `#aebbc9` |
| `chip` | raised areas on bars, active tab | `#d1dae4` |
| `pane` | content pane background | `#1d2b53` |
| `pane_ink` | text in panes | `#c2c3c7` |
| `select` | selection and highlight | to be chosen with the owner |
| `status` | status strip | `#282f48` |
| `error` | error line marker | `#7e2553` |
| `go`, `stop`, `accent` | coloured commands where an application asks | theme entries |

- **Where roles live.** Add a role table to the `.THM` format. Each role is a palette
  index, so a theme maps roles onto its 16 colours or onto the workstation range. The
  existing themes (FRIENDLY, WORK) get role tables that reproduce today's look.
- *Claude's call:* the 4Dwm look today exists only where the desktop's `Workstation()`
  test holds (FRIENDLY on the compact display). WORK has only black and white in entries
  0 to 15. Under WORK, roles may share an index: faces and panes are black, ink and edges
  white, and a bevel draws as a one-pixel line. The role table allows this, and the frame
  check passes when no pixel uses an index outside the theme's roles.
- **Theme changes.** When the theme changes, the GUI sends a theme-changed event to every
  toolkit window. The toolkit redraws, and the application presents again.
- **Shadows** stay a desktop effect on windows and on the drop-down menus that the
  desktop draws. Toolkit objects do not draw shadows inside a window this round, except
  for tooltips if the builder finds they need one to read clearly.
- **Toolbar icons** are 16 × 16 indexed bitmaps that use theme roles or the workstation
  colours, kept in a file generated at build time like the workstation atlas. They are
  not kept in source. The 8 × 8 frame icons in the theme are unchanged.

## Toolkit classes for this round

The set CREATE needs. Music and Pixel use the same set later.

| Class | What it does |
| --- | --- |
| `Split` | Two children side by side or stacked, with a draggable divider |
| `Stack` | Children in a row or column with fixed or flexible sizes |
| `Tabs` | A tab strip over one child per tab. Tabs can close. A Tabs area can be split in two by its owner |
| `IconBar` | A toolbar of 16 × 16 icon buttons with separators, pressed and disabled states, and tooltips |
| `Tooltip` | A short label shown near the pointer after a hover delay. It names the command and its key, for example `Run (F5)` |
| `Button` | A text button in the theme, for dialogs |
| `Tree` | An expandable tree with icons, selection, and activation by double-click or Enter |
| `List` | A selectable list with an optional icon per row and a header |
| `ScrollBar` | Vertical or horizontal, with arrows drawn as icons, not `^` and `v` characters |
| `TextField` | A single-line editable field |
| `Label` | Static text |
| `StatusLine` | A message on the left and fields on the right (line, column, mode) |
| `Dialog` | A modal panel within the application window with a title, content and buttons |
| `FileDialog` | Open and save: a path field, a list of the folder's entries, and OK and Cancel. It is the first file picker on the machine and replaces typed paths in CREATE |

The code editor, map editor and other document views stay application code. They become
classes inside CREATE so the Tabs and Split containers can host them, but they are not
part of the shared toolkit this round.

## The global menu bar and the system corner

- **Menus as data.** An application describes its menus to the desktop with a new
  `gui.v1` message carrying a menu tree in shared memory: for each item, a command
  number, a label, an optional key label (`Ctrl+S`), and enabled, checked and separator
  flags. The application sends it on open and again whenever an item's state changes.
- **Drawing.** The desktop shows the focused window's menus in the top bar, left of
  centre, starting with the application's name in bold. Drop-downs open on click, use the
  theme's bar colours and bevels, and cast the window shadow.
- **Choosing.** Choosing an item sends the application an event carrying the command
  number. The builder picks an unused event kind for it and documents it.
- **Keyboard.** *Claude's call:* F10 stays with the desktop command line
  (`route.HC`, `cmdline.HC`). Alt with a menu's underlined letter opens that menu (Alt+F
  for File), arrows move, Enter chooses and Escape closes. The GUI takes only Alt+letter
  combinations that match a menu title. Applications see every other Alt combination.
  Key labels in menus are text only: applications still handle their own shortcut keys.
- **No toolkit window focused.** When the shell or another window without menus has
  focus, the bar shows the desktop's own menus. The builder proposes what those contain.
- **System corner.** The right end of the bar shows a gear for System Settings in place of
  the `Logo` button. This round it opens a drop-down with the theme choice and an About
  entry. The full Settings notebook belongs to the Workplace Shell work. Logo remains
  reachable as a desktop object.
- **Workspace switch.** The `MAIN` and `DESKTOP` switch moves from the top bar into the
  taskbar, so the top bar is free for menus.
- **MAIN frames.** The global bar applies to the DESKTOP frame. *Claude's call:* a
  toolkit application started from MAIN opens its window in the DESKTOP frame and switches
  to it, so it never runs as a frameless tiled pane.

## Resizable windows

Toolkit windows must re-lay out when the desktop resizes or zooms them. LIBGUI fixes the
image size at `gui_open` today, so `gui.v1` gains:

- **A resize event** from the GUI giving the new content width and height, sent when the
  user releases the sizing control or zooms.
- **A way to replace the shared image.** The application creates and maps a new shared
  range of the new size and tells the GUI to use it, then frees the old one. Until the
  GUI accepts the new range, it keeps showing the old image, scaled or clipped.
- **Limits.** Each application states a minimum size when it opens, and the desktop
  stops the sizing control there. Widths stay a multiple of 4.
- **The toolkit** handles the event for the application: it calls `place` on the root
  object with the new area and redraws. Splits keep the proportion of their divider.

Windows that do not use the toolkit keep today's behaviour, and the builder documents what
the sizing control does for them. Both changes go in `spec/` with the protocol.

## CREATE as a Developer Studio

```
+----------------------------------------------------------------------------------+
| Create  File  Edit  View  Project  Build  Help                       14:02  (*)  |  global bar
+----------------------------------------------------------------------------------+
| +-[ GEMRUN ]-----------------------------------------------------------------+   |
| | [new][open][save] | [cut][copy][paste][undo][find] | [build][run] | [split]
| | +-------------+ +-GAME.C--+-HERO.SPR-+--------+ +-WORLD MAP---------------+  |
| | | - GEMRUN    | | 14  int dx = tap(RIGHT) - ... | |                         |  |
| | |   - Source  | | 15  int dy = tap(DOWN) - ...  | |   map editor            |  |
| | |     GAME.C  | |>16  int next = tile(x+dx ... | |                         |  |
| | |   - World   | |                               | +-------------------------+  |
| | |     Map     | +-Build-------------------------------------------------------+ |
| | |     Sprites | | GAME.C(16): error: expected ';' after declaration           | |
| | |     Tiles   | | Build failed: 1 error                                       | |
| | |     Music   | +-------------------------------------------------------------+ |
| | +-------------+ | Saves the current file                        Ln 16, Col 41 | |
| +-----------------------------------------------------------------------------+  |
| [MAIN][DESKTOP]  [SHELL][Create]                                                 |  taskbar
+----------------------------------------------------------------------------------+
```

- **Window.** CREATE opens one large window, sized to fill the desktop area between the
  top bar and the taskbar. The window title is the project name.
- **Project tree** on the left: the source file, and `WORLD.DAT` shown as its parts (Map,
  Sprites 0 to 3, Tiles, Music), as Developer Studio's resource view showed the parts of a
  resource file. Double-click opens a part as a tab.
- **Documents** are tabs in the centre. The Split command divides the area so two tabs
  show side by side, for example the code next to the map. Closing a tab does not close
  the project.
- **Document views:**
  - *Code:* the current editor, now with a vertical scrollbar, a clickable caret and the
    error line marked from the last build.
  - *Map:* the current map editor with its tile palette.
  - *Sprites and Tiles:* the current previews. Import uses the FileDialog instead of a
    typed path. Art is still made in Pixel and imported, as today.
  - *Music:* the score's name and length with Import and Clear. Scores are still made in
    Music and imported.
  - *Claude's call:* there is no "Edit in Pixel" or "Edit in Music" this round. Imported
    art is copied into `WORLD.DAT` without its source path, so editing it in place needs
    either a format change or embedding. Both are out of scope.
- **Output pane** at the bottom with a Build tab. It shows the compiler, linker or Lisp
  diagnostics. Double-clicking a line of the form `FILE(LINE)` opens the file and moves
  the caret there. The current F4 Log tab goes away.
- **Toolbar** (icons with tooltips): New project, Open project, Save, Cut, Copy, Paste,
  Undo, Find, Build, Run, Split. Run and Save are commands, not tabs. *Claude's call:*
  no Stop. Builds run synchronously in CREATE's task, and a running game holds the display
  until Q or Escape, so a Stop button could never be clicked.
- **Menus:**
  - *File:* New Project, Open Project, Save, Save All, Close Tab, Quit CREATE.
  - *Edit:* Undo, Cut, Copy, Paste, Select All, Find.
  - *View:* Split, Project Tree, Output.
  - *Project:* Import Sprite, Import Tiles, Import Music, Clear Music.
  - *Build:* Build, Run.
  - *Help:* the CREATE guide.
- **Keys kept:** F5 runs, Ctrl+S saves, the editor keys in CREATE v1 stay, and Q or
  Escape still returns from a running game. Escape no longer closes CREATE; Quit does.
- **Status line:** a description of the hovered command or the last result on the left,
  line and column on the right.
- **Unchanged:** the project formats, the 8,192-byte source limit, building, the private
  console for running games, stamp checks before saving, and the three languages.

## Code layout

- The toolkit goes in a new library directory beside LIBGUI (for example
  `system/libgui/` gaining `object.c`, `theme.c` and one file per class, or a sibling
  `system/libkit/`). The builder chooses. Each file owns one class or one service and
  stays under the 400-line warning.
- The desktop's menu bar, drop-downs, system corner and registry answer live in
  `system/gui/` in new files such as `menubar.HC` and `registry.HC`, not in existing large
  files.
- CREATE's document views become separate files in `system/create/`, one per view, plus
  a file for the window layout and one for the menus and commands.

## Verification

- `make test` passes, with unit tests for the object interface, the containers' layout
  and each class's event handling, run against a memory canvas.
- An MCP-driven desktop test opens CREATE, checks that the global bar shows CREATE's
  menus, chooses Build from the Build menu, double-clicks the diagnostic and checks the
  caret line. `make test-create-desktop` is the existing precedent in `make/gui.mk`.
- A frame check finds no fixed-index chrome pixels in a CREATE window under both themes.
- Logo still opens in a window and full screen.
- The existing CREATE tests (`test-create-c`, `test-create-hc`, `test-create-lisp`) run
  on `gui-v2.img` in a tiled frame today. Move them to the desktop image, and keep their
  build and play checks.
- A resize test: shrink and zoom the CREATE window and check that the tree, tabs, Output
  pane and status line re-lay out and stay above the minimum size.
- A screenshot review against the approved mockup,
  [2026-12-17-create-mockup.html](2026-12-17-create-mockup.html) (version 4: the global
  bar, icon toolbar, tabbed and tiled documents, and the theme colours).

## Left to the builder

- Exact names, header layout, property numbers and event structure for the object model.
- Encoding of the menu message and the menu event, within `gui.v1` and documented in
  `spec/`.
- The tooltip delay, icon artwork and the `select` role colour (show the owner).
- The desktop's own menus when no toolkit window is focused.
- How the toolkit library is split into files and where it lives.
- Whether the Find command ships this round or is left disabled.
- The exact encoding of the resize event and the image-replacement message.
