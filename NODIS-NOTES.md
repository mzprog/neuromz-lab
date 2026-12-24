# Notes for Nodis

What NeuroMZ Lab needs that Nodis lacks, and what does not work in it. Nodis is not changed for them here.
Seen with Nodis 0.1.0, commit e5aa441.

Each note says: its kind (bug, missing feature, unclear API), where, what Lab tried to do, what it expected and
what happened, the steps to see it, and whether it blocks Lab (and what Lab does meanwhile).

## 1. Buttons cannot show icons

- **Kind:** missing feature
- **Where:** the "button" widget
- **Tried:** the collapsed side menu, a narrow strip with an icon for each page.
- **Expected:** a button with an icon, alone or before its text.
- **Actual:** a button draws only its "text".
- **Steps:** create a "button"; no prop takes an icon.
- **Blocking:** no. Lab shows each page's first letter, and its name as a tooltip (Train and Try are both "T").

## 2. A button's text is always centred

- **Kind:** missing feature
- **Where:** the "button" widget
- **Tried:** the side menu's entries: wide buttons whose texts all start at the left.
- **Expected:** a prop that aligns the text.
- **Actual:** the text is centred; "align" is only for the children.
- **Steps:** create a "button" with "text" "Home" and "width" 184.
- **Blocking:** no. Lab puts a label in a button without a text.

## 3. A button pressed on its child does not look pressed

- **Kind:** missing feature
- **Where:** the "button" widget; NODIS_STATE_PRESSED
- **Tried:** buttons with something in them: the side menu's entries (a label), the avatar (its dot).
- **Expected:** the button is darker while it is pressed, wherever the mouse is on it, as it is while hovered.
- **Actual:** only the deepest node under the mouse gets NODIS_STATE_PRESSED (as nodis.h says), so the button keeps
  its hover look. The click does reach it.
- **Steps:** a "button" with a "label" child that has "grow" 1; press on the label and hold.
- **Blocking:** no, and no workaround: the look is only a little less lively.

## 4. A menu has no lines that are only to read

- **Kind:** missing feature
- **Where:** the "menu" widget
- **Tried:** the header of the avatar's menu: user@server, and under it the role and the profile.
- **Expected:** a header or a label among a menu's items, in the normal or the muted text colour.
- **Actual:** a menu shows only "menuitem", "separator" and "menu" children. A disabled item cannot be chosen, but
  is fainter than text_muted, hard to read for a name that matters.
- **Steps:** a "menu" with a "label" and a "menuitem"; open it: the label is not there.
- **Blocking:** no. Lab uses two disabled items.

## 5. A background shows through the edge of its own border

- **Kind:** bug
- **Where:** drawing "background" with "border_width", "border_color" and "radius"
- **Tried:** the avatar's status dot: a green circle with a 2 px border in the bar's colour.
- **Expected:** green inside the border only.
- **Actual:** a faint green fringe around the border: both are smoothed at the same outer edge, so some of the
  background stays visible there. With the GPU and in software.
- **Steps:** a node of 12 × 12, "radius" 6, "background" #22C55E, "border_width" 2, "border_color" #181B21, on
  #181B21; look at it enlarged.
- **Blocking:** no. Lab draws a circle in a larger circle, without a border.

## 6. Small circles are uneven in software

- **Kind:** bug
- **Where:** drawing a "background" with a "radius", with SDL's software renderer
- **Tried:** the status bar's dot, 8 px across.
- **Expected:** a round dot.
- **Actual:** a lumpy one, and larger circles have small bumps. With OpenGL it is round. Perhaps the cause that
  DESIGN.md gives for thin steep lines: that renderer moves every point to a whole pixel.
- **Steps:** a node of 8 × 8 with "radius" 4 and a "background"; run with SDL_RENDER_DRIVER=software.
- **Blocking:** no, and no workaround: it matters only without a graphics driver.

## 7. An application that uses SDL too must find it again

- **Kind:** unclear API (the CMake build)
- **Where:** cmake/NodisDependencies.cmake, with add_subdirectory
- **Tried:** linking SDL3::SDL3 in Lab as well: SDL_GetBasePath for the folder of the fonts, and the key codes that
  nodis.h refers to.
- **Expected:** SDL3::SDL3 is there after add_subdirectory(nodis).
- **Actual:** it is when Nodis fetched SDL3, but an installed SDL3 is known in Nodis's folder only: "Target links to
  SDL3::SDL3 but the target was not found".
- **Steps:** with SDL3 installed, add_subdirectory(nodis), then link SDL3::SDL3 to a target of the application.
- **Blocking:** no. Lab calls find_package(SDL3) if the target is not there.
