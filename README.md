# Survey Stick Circles 0.7.1

Adds two adjustable horizontal distance guides to grade sticks in Dirt Town.
The game renders them alongside its green grade lines, using the same camera
and visibility rules. Each guide stays level at the stick's grade mark.

## Use

1. Equip Grade sticks in single player. Aim at an existing stick and tap
   **F** to edit its height.
2. Tap **Space** or **Xbox Back** to toggle both guides for that stick.
   The initial radii are 1 m in orange and 2 m in yellow. Back controls
   the game's Grade grid outside stick editing.
3. Hold either button for half a second to preview and edit that stick's radii.
   Drag either slider, enter its radius in metres, or use left and right
   to adjust the focused slider by 0.10 m. Enable **Apply to group** to set the same radii on every
   existing stick in the current group, including those with hidden guides.
   Use the D-pad, arrow keys or **Tab** to move focus. **A**, **Enter** or
   **Space** activates the focused checkbox or button. **Esc** or **B**
   cancels from anywhere in the panel. New or unchanged sticks use the
   default radii in the mod configuration.
4. Finish editing with the game's Done action. **Ctrl+Alt+C** hides or shows
   the guides together. The selection of sticks lasts for the session.

The expanded **F1** controls show the tap and hold shortcuts while a stick
is being edited. The game selects the keyboard or controller labels.

The pause screen's **Grade sticks** rows have a **Hide** or **Show** button.
Hiding a group omits its stick models and disables targeting those sticks
or placing new ones in that group. Grade lines and distance guides still
show the design. In multiplayer this is a local preference by group colour
on each player's machine. Single-player saves keep their own group settings.
Hover or focus **Remove**, **Hide** or **Show** to preview that group's
stick positions on the pause map. The preview includes hidden sticks.

Applying radii or toggling a stick's circles writes the per-stick settings
to a `.save.stick-circles.tsv` file next to the active save. Loading that slot
restores the radii and visibility for sticks with the same group, ID and position.
Files from version 0.6.0 restore their radii with circles initially hidden.
The global Ctrl+Alt+C hide/show shortcut applies to the current session.
Deleting a save in Dirt Town removes its matching TSV after
the game successfully deletes the save. When moving a save externally,
move both files to keep its radii.

Road sticks have full circles. On a triangulated Pad, arcs follow the angles
of the incident triangles. A Pad with only one or two sticks uses full circles.

## Installation

Tested with Dirt Town 0.2.0 build `8bc760ee0dcf` and Community Loader 4.0.12
on Windows x64. The native integration is tied to this game build.

Close Dirt Town and extract the archive into the game's `mods` directory.
Check for `mods/stick_circles/mod.toml` and `mods/stick_circles/stick_circles.dll`.
Start the game. Look for `0.7.1 ready` in
`mods/modloader.log`. Community Loader keeps a DLL that used `HookCall`
loaded until exit. Restart the game after replacing this version.

## Development

Run `build_survey.cmd` with Visual Studio 2022 Build Tools and the x64 C++
toolchain. The output folder is `stick_circles`. Run `test_native.cmd` to
build the DLL and exercise the native submission path with a mock site.

`ML_TICK` copies the validated survey. `ML_FRAME` reads the editor selection
and publishes world-space segments when the selection or survey changes.
The Loader hook in `src/native.h` calls the original grade builder first,
then appends the cached segments to its per-frame line buffer. The engine
owns that storage and handles camera transformation and GPU submission.
The mod only changes transient draw data.

Before supporting a new build, recheck the grade builder call site,
buffer layout, aligned allocation functions and renderer against that build.
Test Road and Pad in game with sticks of different heights. Check that the
player occludes the guides and that toggling twice restores the original lines.
