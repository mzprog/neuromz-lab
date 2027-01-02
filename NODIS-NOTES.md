# Notes for Nodis

What NeuroMZ Lab needs that Nodis lacks, and what does not work in it. Nodis is not changed for them here.
Seen with Nodis 0.1.0, commit 04a127b; from note 24 on, commit f1dd15f; notes 35 to 44 with commit 2903898. The notes that Nodis has answered since say so
at their end; the rest is open.

Each note says: its kind (bug, missing feature, unclear API), where, what Lab tried to do, what it expected and
what happened, the steps to see it, and whether it blocks Lab (and what Lab does meanwhile).

## 1. Buttons cannot show icons

- **Kind:** missing feature
- **Where:** the "button" widget
- **Tried:** the collapsed side menu, a narrow strip with an icon for each page.
- **Expected:** a button with an icon, alone or before its text.
- **Actual:** a button draws only its "text".
- **Steps:** create a "button"; no prop takes an icon.
- **Blocking:** no. Lab showed each page's first letter, and its name as a tooltip (Train and Try were both "T").
- **Fixed in Nodis:** 02a18a9, "icon" and "icon_size". Lab uses them in the side menu.

## 2. A button's text is always centred

- **Kind:** missing feature
- **Where:** the "button" widget
- **Tried:** the side menu's entries: wide buttons whose texts all start at the left.
- **Expected:** a prop that aligns the text.
- **Actual:** the text is centred; "align" is only for the children.
- **Steps:** create a "button" with "text" "Home" and "width" 184.
- **Blocking:** no. Lab put a label in a button without a text.
- **Fixed in Nodis:** ce50ce5, "text_align". Lab uses it in the side menu.

## 3. A button pressed on its child does not look pressed

- **Kind:** missing feature
- **Where:** the "button" widget; NODIS_STATE_PRESSED
- **Tried:** buttons with something in them: the side menu's entries (a label), the avatar (its dot).
- **Expected:** the button is darker while it is pressed, wherever the mouse is on it, as it is while hovered.
- **Actual:** only the deepest node under the mouse gets NODIS_STATE_PRESSED (as nodis.h says), so the button keeps
  its hover look. The click does reach it.
- **Steps:** a "button" with a "label" child that has "grow" 1; press on the label and hold.
- **Blocking:** no, and no workaround: the look is only a little less lively.
- **Fixed in Nodis:** 5067aed, the ancestors are pressed too.

## 4. A menu has no lines that are only to read

- **Kind:** missing feature
- **Where:** the "menu" widget
- **Tried:** the header of the avatar's menu: user@server, and under it the role and the profile.
- **Expected:** a header or a label among a menu's items, in the normal or the muted text colour.
- **Actual:** a menu shows only "menuitem", "separator" and "menu" children. A disabled item cannot be chosen, but
  is fainter than text_muted, hard to read for a name that matters.
- **Steps:** a "menu" with a "label" and a "menuitem"; open it: the label is not there.
- **Blocking:** no. Lab used two disabled items.
- **Fixed in Nodis:** bd0dc22, a "label" in a menu is a line to read. Lab uses labels.

## 5. A background shows through the edge of its own border

- **Kind:** bug
- **Where:** drawing "background" with "border_width", "border_color" and "radius"
- **Tried:** the avatar's status dot: a green circle with a 2 px border in the bar's colour.
- **Expected:** green inside the border only.
- **Actual:** a faint green fringe around the border: both are smoothed at the same outer edge, so some of the
  background stays visible there. With the GPU and in software.
- **Steps:** a node of 12 × 12, "radius" 6, "background" #22C55E, "border_width" 2, "border_color" #181B21, on
  #181B21; look at it enlarged.
- **Blocking:** no. Lab drew a circle in a larger circle, without a border.
- **Fixed in Nodis:** 8755b0b, a background ends under its border. Lab's dot is one node with a border.

## 6. Small circles are uneven in software

- **Kind:** bug
- **Where:** drawing a "background" with a "radius", with SDL's software renderer
- **Tried:** the status bar's dot, 8 px across.
- **Expected:** a round dot.
- **Actual:** a lumpy one, and larger circles have small bumps. With OpenGL it is round. Perhaps the cause that
  DESIGN.md gives for thin steep lines: that renderer moves every point to a whole pixel.
- **Steps:** a node of 8 × 8 with "radius" 4 and a "background"; run with SDL_RENDER_DRIVER=software.
- **Blocking:** no, and no workaround: it matters only without a graphics driver.
- **In Nodis:** postponed (DESIGN.md, 8755b0b).

## 7. An application that uses SDL too must find it again

- **Kind:** unclear API (the CMake build)
- **Where:** cmake/NodisDependencies.cmake, with add_subdirectory
- **Tried:** linking SDL3::SDL3 in Lab as well: SDL_GetBasePath for the folder of the fonts, and the key codes that
  nodis.h refers to.
- **Expected:** SDL3::SDL3 is there after add_subdirectory(nodis).
- **Actual:** it is when Nodis fetched SDL3, but an installed SDL3 is known in Nodis's folder only: "Target links to
  SDL3::SDL3 but the target was not found".
- **Steps:** with SDL3 installed, add_subdirectory(nodis), then link SDL3::SDL3 to a target of the application.
- **Blocking:** no. Lab called find_package(SDL3) if the target was not there.
- **Fixed in Nodis:** 413e70a, the targets are there for the application, with CMake 3.24. Lab needs that version now,
  and links SDL3::SDL3 directly.

## 8. An open tooltip keeps its old text

- **Kind:** missing feature
- **Where:** the "tooltip" prop
- **Tried:** the status bar's tooltip, "Checked 5 s ago", with the prop changed while the tooltip shows.
- **Expected:** the tooltip shows the new text.
- **Actual:** it shows the text it had when it appeared, until the mouse leaves and comes back.
- **Steps:** a node with "tooltip" "one"; rest the mouse on it; when the tooltip shows, set the prop to "two".
- **Blocking:** no. Lab set the text when the mouse entered the node, so it was right when the tooltip appeared.
- **Fixed in Nodis:** f9ab525, an open tooltip follows its text. Lab's counts the seconds while it shows.

## 9. A long tooltip is cut at the window's edge

- **Kind:** missing feature
- **Where:** the "tooltip" prop
- **Tried:** the reason why there is no connection, in the status bar's tooltip: some messages have 200 characters.
- **Expected:** the text wraps at some width, at most the window's.
- **Actual:** it is one line, and what does not fit in the window is not seen.
- **Steps:** in a window 1280 wide, a node with a "tooltip" of 330 characters; rest the mouse on it.
- **Blocking:** no, but the end of a long error could not be read. The usual ones fit in Lab's first window size.
- **Fixed in Nodis:** f9ab525, a long tooltip wraps. Lab sets the whole error as the tooltip.

## 10. No timer

- **Kind:** missing feature
- **Where:** the window's loop
- **Tried:** something to do later or every second on the loop, such as a text that counts seconds.
- **Expected:** a call like nodis_window_post that runs the callback after a delay.
- **Actual:** only nodis_window_post, so waiting takes a thread of the application's.
- **Steps:** look for one in nodis.h.
- **Blocking:** no. The checks every 30 s have a thread anyway.
- **Fixed in Nodis:** 8af549d, nodis_window_set_timer. Lab uses it for the seconds in the connection's tooltip.

## 11. A row does not wrap

- **Kind:** missing feature
- **Where:** the layout, "direction" "row"
- **Tried:** the cards of the Home page: as many next to each other as fit, the others below.
- **Expected:** a prop that lets a row continue on a new line.
- **Actual:** a row is one line: its children shrink or run out of it.
- **Steps:** a "row" 700 wide with six children of "min_width" 320.
- **Blocking:** no. Lab counts how many cards fit next to each other and puts them into rows itself. In a row they
  share the width and have the same height, but the cards in a row of two are wider than those in a row of three.
- **Fixed in Nodis:** 895c925, "flex_wrap". Resolved: Lab uses it for the cards on Home and the panels of Settings, and
  arranges nothing itself any more.

## 12. A label does not wrap

- **Kind:** missing feature
- **Where:** the "label" widget
- **Tried:** the reason why a server cannot be reached, or a GPU not used: often 100 to 300 characters.
- **Expected:** a prop that wraps the text at the label's width.
- **Actual:** it is one line, cut where its parent ends. nodis.h has nothing that says how wide a text is drawn.
- **Steps:** a "label" with 200 characters in a node 300 wide.
- **Blocking:** no. Lab cuts the text after a number of characters, into a label for each line. It does not know the
  width of a character, so the lines are shorter than they could be, and it cuts them again for each new width.
- **Fixed in Nodis:** ce50ce5, a text that does not fit ends in "…"; f445322, "wrap", and nodis_window_measure_text for
  the size of a text. Resolved: Lab uses "wrap" for every long text, and cuts none any more.

## 13. Nothing says that a node or the window has a new size

- **Kind:** missing feature
- **Where:** nodis.h, the events
- **Tried:** another number of columns for the cards when the user resizes the window (note 11).
- **Expected:** an event when the size of a node or of the window changes, with the size in the layout's units.
- **Actual:** there is none. nodis_node_rect has the size after the layout only.
- **Steps:** look for one among the NODIS_EVENT_ names.
- **Blocking:** no. Lab watched SDL's event of the window, and posted a function that read the size afterwards.
- **Fixed in Nodis:** 04c0edf, NODIS_EVENT_TYPE_RESIZE. Lab does not need it any more, since the rows wrap (note 11).

## 14. A modal does not say that Escape closed it

- **Kind:** missing feature
- **Where:** a modal that the application opens
- **Tried:** the "New project" dialog, with what the user typed and a request that may be on its way.
- **Expected:** an event or a callback when it closes, and a way to refuse.
- **Actual:** Escape closes it without a word to the application, which still believes that it is open.
- **Steps:** open a modal of your own with an "input" in it; press Escape.
- **Blocking:** no. Lab took the key itself, with a handler on the node above the dialog.
- **Fixed in Nodis:** 7d6ce3e, NODIS_EVENT_TYPE_CLOSE, also for a press beside the modal. Lab uses it in its dialogs.

## 15. A menu item has one line of text

- **Kind:** missing feature
- **Where:** the "menuitem" in a "menu"
- **Tried:** the list of profiles: the name, under it a small muted line with the host, and "current" at the right.
- **Expected:** an item with a second line and a word at its right, highlighted and clicked as one.
- **Actual:** an item has one line. A "label" after it shows the second line, but is a row of its own: it is not
  highlighted with the item, and a click on it does nothing. At the right only a "shortcut" shows, which is for keys.
- **Steps:** a "menu" with a "menuitem" and a "label" under it; open it and click the label.
- **Blocking:** no. Lab uses a label under each item, with "current" in it, a tick and separators between the profiles.
- **Fixed in Nodis:** 467bbdd, a "menuitem" may have children, and is one item with them. Lab uses it in "Switch
  profile": the name and the line under it.

## 16. A border is on all four sides

- **Kind:** missing feature
- **Where:** drawing "border_width" and "border_color"
- **Tried:** a line under the top bar, one at the right of the side menu, and one above the status bar.
- **Expected:** a border on one side, as "padding_top" is a padding on one.
- **Actual:** a border goes around the whole node.
- **Steps:** look for a prop for one side in nodis.h.
- **Blocking:** no. Lab puts a node 1 pixel wide or high, with a background, between the parts.
- **Fixed in Nodis:** 952eb15, "border_top" and the like. Resolved: the three bars, and the list of projects on Home,
  have their line as a border on one side. No node is a line any more.

## 17. An application cannot give a node the focus

- **Kind:** missing feature
- **Where:** nodis.h, the focus
- **Tried:** "Add profile": the caret should be in the field "Name" of the form that opens, so that the user can type.
- **Expected:** a function that moves the focus to a node, as a click on it does.
- **Actual:** only the user moves it, with the mouse or Tab. Opening a modal gives it to the first node in the modal,
  but a page that shows gets none.
- **Steps:** look for a function that sets the focus in nodis.h.
- **Blocking:** no. The user clicks the field first.
- **Fixed in Nodis:** 2e66046, nodis_node_focus. Resolved: "Add profile" gives the focus to "Name", and "New project"
  and the password dialog give it to their field.

## 18. The message of a confirm does not wrap

- **Kind:** missing feature
- **Where:** nodis_window_confirm and nodis_window_alert
- **Tried:** "NAME will be removed from client.conf. This cannot be undone.", with the longest name (63 characters),
  in a window 820 wide.
- **Expected:** the message goes on in a new row, as a label with "wrap" (note 12).
- **Actual:** it is one line, as nodis.h says: the dialog is as wide as the window, and the text ends in "…".
- **Steps:** nodis_window_confirm with a message of 120 characters in a window 820 wide.
- **Blocking:** no. Lab keeps its messages short, with the name first.
- **Fixed in Nodis:** f286009, a long message wraps. Resolved: the question shows whole, with the longest name too.

## 19. A scroll cannot be scrolled with the keyboard

- **Kind:** missing feature (a known limit of Nodis)
- **Where:** the "scroll" widget
- **Tried:** Home with more projects than fit in the window, without a mouse.
- **Expected:** Page Up, Page Down, Home, End and the arrows move the scroll, when what has the focus does not take
  them.
- **Actual:** nothing moves. Tab goes from "Refresh" at the top to "New project" at the bottom, and the scroll follows
  it: what is between them, and has nothing to focus, never shows.
- **Steps:** a "scroll" with a button, 80 labels and a button; press Tab, Page Down and Tab.
- **Blocking:** no. The mouse's wheel and the scrollbar work, and `neuromz project list` says the same.
- **Fixed in Nodis:** c2691c3, a scroll takes these keys, and Space. Lab has nothing to do for it.

## 20. A window has no least size

- **Kind:** missing feature
- **Where:** `nodis_window_desc` and the window's functions
- **Tried:** a window that the user cannot make so small that a page is cut.
- **Expected:** a least width and height in logical pixels, as those the window is created with, kept when the
  window goes to a display with another scale.
- **Actual:** there is none, and the window goes down to a pixel.
- **Steps:** open a window and drag its corner to the opposite one.
- **Blocking:** no. Lab found the window with `SDL_GetWindows`, as in note 7, turned the size into SDL's units with the
  display's scale, and called `SDL_SetWindowMinimumSize`, again after each new size of the root.
- **Fixed in Nodis:** cb158bc, `nodis_window_set_min_size`. Lab uses it.

## 21. A node has no largest width

- **Kind:** missing feature
- **Where:** the layout props
- **Tried:** the message box in the middle of Home: 640 wide, and less where the page has less room.
- **Expected:** "max_width" and "max_height", beside "min_width" and "min_height": the node grows, or fits its content,
  up to that.
- **Actual:** "width" does not shrink, and "grow" has no end.
- **Steps:** a node with "width" 640 in a window 500 wide; the same with "grow" 1 in a window 1600 wide.
- **Blocking:** no. Lab set "width" anew in a handler of the page's NODIS_EVENT_TYPE_RESIZE.
- **Fixed in Nodis:** cb751ec, "max_width" and "max_height". Lab uses it.

## 22. A table's cells hold only text

- **Kind:** missing feature
- **Where:** the "table" widget
- **Tried:** the models of a project in a table: a checkbox in each row, a button for its menu, and a row that opens to
  show the saved versions under it.
- **Expected:** a cell that can be a checkbox, a button or an icon, or be drawn from a node of the application; rows
  that can be under another one, as in a "tree"; and a column that takes the width that the others leave.
- **Actual:** the application gives a text for a cell and nothing else, all rows are alike, and each column has a fixed
  width.
- **Steps:** a "table" whose first column shall be a checkbox.
- **Blocking:** no. Lab shows 50 rows at a time, made of ordinary nodes (`src/table.c`), and works out the widths itself
  in a handler of NODIS_EVENT_TYPE_RESIZE.
- **Fixed in Nodis:** 62dd580, nodis_table_set_rows: a cell is a node, and rows can come and go with
  nodis_table_refresh; and 638c8f7, "selection", behind selected rows. Lab uses it for all its tables. The widths of
  the columns are resolved too: see note 26.

## 23. A chart's ticks for whole numbers, and for values close together

- **Kind:** missing feature, and a wrong label
- **Where:** the "chart" widget, the texts at its axes
- **Tried:** the loss of each stage of a plan: x is the stage's number, 1, 2, 3; the losses are close together.
- **Expected:** a prop that keeps the ticks of an axis on whole numbers; and labels with as many digits as it takes to
  tell two ticks apart.
- **Actual:** with two or three stages the x axis says 1.0, 1.1, 1.2, …. When the values differ only after the sixth
  digit, all labels of the y axis are the same: "0.125022" five times.
- **Steps:** a chart with the points (1, 0.1250222) and (2, 0.1250219).
- **Blocking:** no. The table under the chart has the exact numbers, and hovering tells the values of a point.
- **Fixed in Nodis:** a5f85bb, labels that never read the same; and 7419f22, "x_integer_ticks" and "y_integer_ticks".
  Resolved: the plan monitor's chart over the stages uses the first, and reads 1, 2, 3.

## 24. The wheel over a table that has nothing to scroll does nothing

- **Kind:** bug
- **Where:** the "table" and "list" widgets in a "scroll"
- **Tried:** a table as high as its 50 rows, on a page that scrolls.
- **Expected:** a table that shows all its rows leaves the wheel to the scroll around it; and so does one at its end, as
  nested scrolls do elsewhere.
- **Actual:** the table takes the wheel and nothing moves: the page can be scrolled only beside the table.
- **Steps:** a "scroll" 300 high with a "table" 1000 high in it; turn the wheel over the rows.
- **Blocking:** no. Lab moves "offset_y" of the scroll in a handler of NODIS_EVENT_TYPE_SCROLL on the table, and stops
  the event.
- **Fixed in Nodis:** fff66c1, the wheel goes on to what is around a widget at its end. Resolved: Lab has no handler for
  the wheel.

## 25. The current row of a table does not come into view in the scroll around it

- **Kind:** missing feature
- **Where:** the "table" and "list" widgets in a "scroll"
- **Tried:** End, Page Down and the arrow keys in a table that is higher than the window, on a page that scrolls.
- **Expected:** the scroll follows the current row, as the table does by itself when it is lower than its rows.
- **Actual:** the current row moves out of the window, and the page stays. When such a table gets the focus, the page
  goes to its top, wherever the current row is.
- **Steps:** as in note 24; click a row, then press End.
- **Blocking:** no. Lab works out where the row is, and moves "offset_y" itself one pass later.
- **Fixed in Nodis:** edd8c62, what comes into view does so in every scroll around it. Resolved: Lab moves no page
  itself for the keys, and asks nodis_list_scroll_to for a row that it goes back to.

## 26. A table's columns cannot be hidden, removed or share the width

- **Kind:** missing feature
- **Where:** the "table" widget
- **Tried:** a table that shows fewer columns in a narrow window, and whose columns take all of its width.
- **Expected:** a way to hide or remove a column, and a column that grows ("grow", as a node).
- **Actual:** there is only nodis_table_add_column, with a fixed width.
- **Steps:** make a window with a table of eight columns narrower.
- **Blocking:** no. Lab makes a new table when other columns shall show, and sets each width when the table's changes.
- **Fixed in Nodis:** c888e2b, nodis_table_set_column_visible and nodis_table_set_column_grow. Resolved: a table has all
  its columns from the start, hides those that it is too narrow for, and is never made anew.

## 27. A table's header has only titles, and only for the mouse

- **Kind:** missing feature
- **Where:** the "table" widget
- **Tried:** a checkbox in the header, for all rows; and to sort with the keyboard.
- **Expected:** a header cell that can be a node, and a header that the Tab key reaches.
- **Actual:** a header cell is a text, and only a click sorts by it.
- **Steps:** a "table" with sorting; use it without a mouse.
- **Blocking:** no. Lab has a checkbox "All on this page" above the table. It has no sorting with the keyboard now.
- **Fixed in Nodis:** 7272fa9, nodis_table_set_header, and the header is a stop for Tab. Resolved: the checkbox for all
  on the page is in the header, and the keys sort.

## 28. A table is not as high as its rows

- **Kind:** missing feature
- **Where:** the "table" and "list" widgets
- **Tried:** tables with 4 or 50 rows on a page that scrolls, each as high as what is in it.
- **Expected:** a table without "height" fits its rows, as other nodes fit their content.
- **Actual:** its height has to be told, and the application has to know the height of the header and of the bar at the
  bottom, and how Nodis rounds a row's height at each scale.
- **Steps:** a "table" with four rows and no "height" in a "scroll".
- **Blocking:** no. Lab works the height out.
- **Fixed in Nodis:** 90b1aac, "fit_rows". Resolved: every table has it. None has a "max_height": a page of a table has
  100 rows at most.

## 29. A list's keys do nothing while a node in one of its rows has the focus

- **Kind:** unclear API
- **Where:** the "table" and "list" widgets with rows made of nodes
- **Tried:** a click on a row's checkbox, then Ctrl+A.
- **Expected:** all rows are selected: what a checkbox does not use itself goes to the list.
- **Actual:** nothing happens until the list itself has the focus.
- **Steps:** a "multi" list with a checkbox in each row; click one, then press Ctrl+A.
- **Blocking:** no. Lab does it in a handler of NODIS_EVENT_TYPE_KEY_DOWN on the table.
- **Fixed in Nodis:** e133983, the list's keys work from a node in a row. Resolved: Lab passes no key on.

## 30. The button of a dangerous question looks as any other

- **Kind:** missing feature
- **Where:** nodis_window_confirm
- **Tried:** "Delete the model xor?", with a red "Delete".
- **Expected:** a way to say that the answer deletes something, for a button in the theme's "danger".
- **Actual:** the button is always in the accent colour.
- **Steps:** nodis_window_confirm with the button "Delete".
- **Blocking:** no. Lab colours the node after the one that has the focus: it relies on the order of the two buttons.
- **Fixed in Nodis:** 34c2ab2, NODIS_CONFIRM_DANGER, and "variant" for buttons. Resolved: every question that deletes
  something has the first, and the buttons beside the main one the second, instead of colours of their own.

## 31. A window that closes while an input has the focus reads freed memory

- **Kind:** bug
- **Where:** nodis_window_free, seen with commit fff66c1; 34c2ab2 has the same code
- **Tried:** closing the window with the focus in an input, and with a timer of the application that has not fired.
- **Expected:** all is freed.
- **Actual:** the nodes are freed first, with the timer of the caret still in the window's list. Then
  nodis__user_timers_free stops the application's timer, which was set before that one, and goes through the freed one
  to find it (AddressSanitizer: heap-use-after-free in nodis__timer_stop).
- **Steps:** nodis_window_set_timer with a second; focus an input, also one in a modal; close the window in that second.
- **Blocking:** no. Lab cancels its timers before it frees the window.
- **Fixed in Nodis:** 52f70bd, a window can be freed whatever is still going on in it. Resolved: Lab leaves its timers
  to the window when that closes.

## 32. The theme has no colour for a red text

- **Kind:** missing feature
- **Where:** nodis_theme, seen with commit 34c2ab2
- **Tried:** what went wrong as a red text on the theme's surfaces, some of it small, and "failed" in a selected row.
- **Expected:** a colour for that with a contrast of 4.5:1 on "background", "surface", "surface_alt" and "selection".
- **Actual:** "danger" is as dark as white text on it needs: as a text itself it has 4.1:1, 3.8:1, 3.4:1 and 2.9:1.
- **Steps:** a "label" with the "color" of the theme's danger, on a "panel".
- **Blocking:** no. Lab has a red of its own, #F87171, for texts and dots.
- **Fixed in Nodis:** 3a14b20, the theme has "danger_text", "warning_text" and "success_text" for that. Resolved:
  Lab has no red of its own; its texts and the dots beside them have these, its backgrounds and lines the others.

## 33. A node cannot be scrolled into view without the focus

- **Kind:** missing feature
- **Where:** nodis_node and the "scroll" node, seen with commit 3a14b20
- **Tried:** when a run starts, scroll its page to the results under a long form, while the focus stays on "Run".
- **Expected:** a function that scrolls the scrolls around a node until it shows, as nodis_list_scroll_to does for a
  row; or else the window's display scale, to work out "offset_y" from two nodes' rectangles.
- **Actual:** only what gets the focus comes into view. nodis_node_rect is in window pixels and "offset_y" in logical
  ones, and no function tells the scale between them.
- **Steps:** a scroll with a column higher than it; show its last child from a click on a button outside of it.
- **Blocking:** no. Lab takes the scale from a node whose "height" it has set, by that node's rectangle.
- **Fixed in Nodis:** 40e6465, nodis_node_scroll_into_view shows any node, and fa99730, nodis_window_scale tells the
  scale. Resolved: a run scrolls to its results with the first; Lab works out no offset and no scale of its own.

## 34. The last line of a textview cannot go on

- **Kind:** missing feature
- **Where:** nodis_textview_append, seen with commit 3a14b20
- **Tried:** a text that a model writes, a few characters at a time.
- **Expected:** a function that adds to the last line, with the scroll position and the selection staying as with
  nodis_textview_append.
- **Actual:** nodis_textview_append always begins a line. nodis_textview_set_text shows it right, but copies and wraps
  the whole text for every piece, clears the selection, and goes to the bottom also when the user has scrolled up.
- **Steps:** set the text "a" and scroll up, then set "a" with more after it.
- **Blocking:** no. Lab replaces the last 64 KiB for each piece, until the user scrolls, clicks or presses a key in the
  text: then it stays as it is until the model is done.
- **Fixed in Nodis:** 6890a07, nodis_textview_append goes on in the last line, and a "\n" ends one. Resolved: Lab
  appends each piece as it comes, and the scroll position and the selection stay.

## 35. A table's column is at least 40 wide

- **Kind:** missing feature
- **Where:** nodis_table_add_column and nodis_table_set_column_width, seen with commit 2903898
- **Tried:** a column of checkboxes, only as wide as a checkbox and the room around it.
- **Expected:** a column as narrow as the application asks, or a least width that comes from what its cells hold.
- **Actual:** every column is at least 40 logical pixels wide: a narrower width becomes 40.
- **Steps:** nodis_table_add_column with a width of 24; nodis_table_get_column_width says 40.
- **Blocking:** no. Lab gives its column of checkboxes 40 (CHECK_WIDTH in `src/table.c`), and counts those 40 in the
  least width of each table.

## 36. The window cannot tell how high its screen lets it be

- **Kind:** missing feature
- **Where:** nodis_window, seen with commit 2903898
- **Tried:** the window's least height: all of the side menu; on a screen that is lower than that, as high as fits.
- **Expected:** a function that tells the usable height of the window's display in logical pixels, without the
  taskbars and the window's frame, as nodis_window_create works it out for itself.
- **Actual:** there is none; nodis_window_scale tells only the scale.
- **Steps:** with a display scale of 2 on a screen 1080 pixels high, ask how high the window may be.
- **Blocking:** no. Lab asks SDL itself: SDL_GetWindows for its window, SDL_GetDisplayUsableBounds,
  SDL_GetWindowBordersSize and SDL_GetWindowPixelDensity, with nodis_window_scale (screen_height in `src/app.c`).

## 37. A text that is cut short does not show whole in a tooltip

- **Kind:** missing feature
- **Where:** the "text" prop of labels and buttons, seen with commit 2903898
- **Tried:** the cells of a table, whose texts can be longer than their column: the whole text when the mouse is on
  one that is cut.
- **Expected:** a prop, or the default, that gives a node whose text is cut short a tooltip with all of it.
- **Actual:** the text ends in "…", and nothing tells the application that it was cut, or shows the rest.
- **Steps:** a "label" 60 wide with a text 200 wide; put the mouse on it.
- **Blocking:** no. Lab measures the text of each cell with nodis_window_measure_text against the room of its column,
  and sets "tooltip" to the whole text when it does not fit (write_cell in `src/table.c`).

## 38. A link of a graph cannot be clicked

- **Kind:** missing feature
- **Where:** the "graph" widget's input (`src/widgets/graph/graph_input.c`), seen with commit 2903898
- **Tried:** Lab's network explorer (round 6c): a click on a weight's line shows that weight.
- **Expected:** a click on a link selects it, as a click on a graph node does: a "selected_link" prop and a
  NODIS_EVENT_TYPE_CHANGE, or a function that tells the link at a point (`nodis_graph_link_at(graph, x, y, &link)`).
- **Actual:** only graph nodes are hit; a click on a link is a click on the background (it deselects the node).
- **Steps:** a graph with two nodes and a link between them; click the middle of the link.
- **Blocking:** no. Lab finds the line itself (line_at in `src/netview.c`): it keeps every link's two nodes, and follows
  the curve the graph draws (from the right of one circle to the back of the other's arrowhead, its control points
  pulled out by max(ahead / 2, 40 - ahead / 2)) in 24 straight pieces, at zoom 1. A handler on NODIS_EVENT_TYPE_CLICK
  stops the click when it is on a line, so the node chosen before stays. This depends on how Nodis draws a link today:
  a change there moves what Lab hits.

## 39. A graph node cannot be coloured

- **Kind:** missing feature
- **Where:** the "graph" widget's props and functions, seen with commit 2903898
- **Tried:** the explorer lights each neuron (a circle) up by its activation after a sentence went through the net.
- **Expected:** a value for a graph node, coloured as a link's (`nodis_graph_set_node_value`, with "value_center",
  "value_range", "near_color" and "far_color"), or a fill colour for each graph node.
- **Actual:** every graph node has the theme's colours; only links take a value.
- **Steps:** a graph of circles; try to draw one of them red.
- **Blocking:** no. While a sentence is lit, Lab gives the lines into each neuron that neuron's A as their value (the
  warning colour for the far end), and the neuron's title has its A under its number ("12 · 0.734"). A neuron without
  lines into it in view does not light up.

## 40. The view of a graph cannot be read, and nothing tells it moved

- **Kind:** missing feature
- **Where:** the "graph" widget (pan and zoom are internal), seen with commit 2903898
- **Tried:** the explorer loads only what is near the view: it must know which part of the graph is in view.
- **Expected:** props or a function for the pan and the zoom (`nodis_graph_get_view(graph, &x, &y, &zoom)`), and an
  event when the user pans or zooms.
- **Actual:** the application cannot tell what is in view after a drag of the background or a turn of the wheel.
- **Steps:** a graph larger than its node; drag the background; try to read where the view is.
- **Blocking:** no. Lab keeps the view itself: it places every graph node with nodis_graph_set_node_position, stops
  NODIS_EVENT_TYPE_SCROLL (so the graph never zooms: it stays at 1), and at NODIS_EVENT_TYPE_DRAG_END on the background
  takes the drag's distance from the event's x and y as its own pan and makes the graph again at pan 0 (note 41). During
  the drag the graph pans as usual, and the heads over the columns follow it by the same distance.

## 41. The view of a graph cannot be set by code

- **Kind:** missing feature
- **Where:** the "graph" widget, seen with commit 2903898 (only nodis_graph_fit moves the view)
- **Tried:** the explorer's layer bar: a click on a stage goes there.
- **Expected:** `nodis_graph_set_view(graph, x, y, zoom)`, or a function that brings a graph node into view.
- **Actual:** nodis_graph_fit shows everything; nothing shows one part.
- **Steps:** a graph wider than its node; try to show its right end.
- **Blocking:** no. As in note 40, Lab's own pan decides where each graph node is placed; nodis_graph_clear resets the
  graph's view, and since every node is placed, nothing fits it again, so the view stays at pan 0 and zoom 1.

## 42. One graph node or link cannot be taken out

- **Kind:** missing feature
- **Where:** the "graph" widget's functions, seen with commit 2903898 (only nodis_graph_clear)
- **Tried:** the explorer frees what the view left and adds what came into it as the user walks through the net.
- **Expected:** `nodis_graph_remove_node` (and its links) and `nodis_graph_remove_link`; ideally ids that stay.
- **Actual:** the graph can only be cleared whole.
- **Steps:** a graph of three nodes; try to take the middle one out.
- **Blocking:** no. Lab clears the graph and adds what is in view again after each move (a few hundred circles and a few
  thousand lines on a large window), which also sizes and layers every node again. It is quick enough at that size;
  with a remove and an add of only what changed, a move would cost what changed, not what is in view.

## 43. The zoom of a graph has fixed bounds, and the wheel always zooms

- **Kind:** missing feature
- **Where:** NODIS__GRAPH_ZOOM_MIN and NODIS__GRAPH_ZOOM_MAX (`src/widgets/graph/graph_internal.h`: 0.4 and 4), and
  the wheel in `graph_input.c`, seen with commit 2903898
- **Tried:** the explorer has no zoom out (memory cannot hold millions of numbers), and its wheel scrolls a column.
- **Expected:** "zoom_min" and "zoom_max" props (1 and 1: no zoom), or a prop that gives the wheel to the application.
- **Actual:** the wheel zooms between 0.4 and 4; the application can only stop NODIS_EVENT_TYPE_SCROLL altogether.
- **Steps:** a graph; turn the wheel over it.
- **Blocking:** no. Lab stops NODIS_EVENT_TYPE_SCROLL in a handler on the graph and scrolls the column under the
  mouse itself (with Shift, or a sideways wheel, the columns).

## 44. Text cannot be placed in a graph's coordinates

- **Kind:** missing feature
- **Where:** the "graph" widget, seen with commit 2903898
- **Tried:** the name of each stage over its column of neurons, moving with the view.
- **Expected:** labels that a graph places and pans with its nodes (`nodis_graph_add_label(graph, x, y, text)`), or
  graph nodes without a frame.
- **Actual:** only graph nodes are drawn, each with its frame or circle.
- **Steps:** a graph; try to write a heading over a group of its nodes.
- **Blocking:** no. Lab puts the heads in a "scroll" over the graph, a label as wide as a column each, with scroll_x
  on, the wheel stopped, and "offset_x" set from its own pan (and moved with a drag of the background).

## 45. Nothing says that a frame is laid out: a posted callback may see rectangles of the frame before

- **Kind:** missing feature
- **Where:** the loop (`nodis_window_run`, `nodis_window_post`), seen with commit 2903898
- **Tried:** Lab's tests check what the user sees (a button not cut, in its place) from a callback posted each pass.
- **Expected:** a callback after each frame is laid out and drawn (`nodis_window_on_frame(win, fn, user)`), or a
  posted callback that runs after the next layout (`nodis_window_post_after_layout`).
- **Actual:** the loop runs the events and every posted callback of a pass, one after the other, and lays out only
  after all of them. A callback that another thread posted before the test's one may change the tree: then the test's
  callback sees a node that came back with the rectangle it had before it was detached. (Lab's size-models test failed
  so, now and then, on a busy computer: a "Grow…" button "cut" at the place it had on the page before.)
- **Steps:** post a callback that attaches a node again at another place, and then one that reads its rectangle.
- **Blocking:** no. The test driver goes on to a step only while `nodis_node_dirty(root)` is 0, so what it reads is
  the tree as it is laid out (`tests/scenario.c`).
