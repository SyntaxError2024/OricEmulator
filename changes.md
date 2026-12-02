### list of changes made (update everytime this is a new thing)

- `Makefile`: keep `all` as the default target and create `obj` once per build as a prerequisite for object files and the resource.
- `src/browser.c`: size the file-information panel to one third of the screen and color the active ROM violet; Enter boots the selected TAP subfile or mounts a DSK and types its load command.
- `src/render.c`: position the information panel in the bottom third in both GPU and software rendering.
- `src/common.c`, `src/main.c`, `src/browser.c`, `src/render.c`, `src/snap.c`, and `src/fdc.c`: add English/French UI text (English default), a right-click Settings menu for language and output folders, and copy-on-write disk saves that preserve source images.
