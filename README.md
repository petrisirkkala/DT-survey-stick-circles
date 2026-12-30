# Survey Stick Circles 0.7.4-staging5

Adds two adjustable horizontal distance guides to grade sticks in Dirt Town.
The game renders them alongside its green grade lines, using the same camera
and visibility rules. Each guide stays level at the stick's grade mark.

The pause screen lets you show or hide stick groups in the world and preview
their locations on the map.

![Distance Guides panel and orange and yellow guide circles at Flower Hill](docs/distance-guides-flower-hill.png)

## Set distance guides

1. Equip Grade sticks in single player. Aim at an existing stick and tap
   **F** to edit its height.
2. Tap **Space** or **Xbox Back** to toggle both guides for that stick.
   The initial radii are 1.5 m in orange and 3 m in yellow. Back controls
   the game's Grade grid outside stick editing.
3. Hold either button for half a second to preview and edit that stick's radii.
   Drag either slider, enter its radius in metres, or use left and right
   to adjust the focused slider by 0.10 m. Enable **Apply to group** to set
   the same radii on every existing stick in the current group, including
   sticks with hidden guides.
   Use the D-pad, arrow keys or **Tab** to move focus. **A**, **Enter** or
   **Space** activates the focused checkbox or button. **Esc** or **B**
   cancels from anywhere in the panel. New or unchanged sticks use the
   default radii in the mod configuration.
4. Finish editing with the game's Done action. **Ctrl+Alt+C** temporarily
   hides or shows all guides for the current session.

The expanded **F1** controls show the tap and hold shortcuts while a stick
is being edited. The game selects the keyboard or controller labels.

Road sticks have full circles. On a triangulated Pad, arcs follow the angles
of the incident triangles. A Pad with only one or two sticks uses full circles.
Guides are drawn for the selected grade-stick group. Switching groups keeps
each stick's guide visibility and radii for when you switch back.

## Hide stick groups and preview them on the map

1. Open the pause screen with **Esc** and find the **Grade sticks** list.
2. Select **Hide** beside a group to hide its 3D sticks. Select **Show**
   to bring them back. A hidden group keeps its grade lines and distance
   guides. Its sticks cannot be highlighted or edited in the world, and
   placing new sticks in that group is disabled until you show it again.
3. Hover over **Remove**, **Hide** or **Show**, or focus the button with a
   controller, to preview that group's sticks as coloured dots on the map.
   This works with hidden groups too. The dots follow focus without
   requiring a button press.

In multiplayer, the Show/Hide preference is local to each player and is
remembered by group colour across sessions. Each single-player save keeps
its own group visibility settings.

![Valley pause screen with the pointer over the green group's highlighted Hide button and its sticks marked on the map](docs/grade-stick-groups-valley.png)

## Saved settings

Applying radii or toggling a stick's circles writes the per-stick settings
to a `.save.stick-circles.tsv` file next to the active save. Loading that slot
restores the radii and visibility for sticks with the same group, ID and position.
The same file stores which groups are hidden in the world.
Files from version 0.6.0 restore their radii with circles initially hidden.
Deleting a save in Dirt Town removes its matching TSV after the game
successfully deletes the save. When moving a save externally, move both
files to keep the guide and group settings.

## Install on staging5

This prerelease targets Dirt Town staging5 build `d92831bb5c11`
(Steam build `27700264`) on Windows x64. For the public Steam branch, use
the [stable release](https://github.com/petrisirkkala/DT-survey-stick-circles/releases/latest).

1. Close Dirt Town. In Steam, open the game's **Properties → Game Versions
   & Betas**, select **staging5**, and let Steam finish updating.
2. Open **Manage → Browse local files** in Steam. Download
   `DirtTownModLoader_4.1.7.zip` from the loader release and put its
   `version.dll` next to `dirttown.exe`. If you already use Community Loader,
   keep a copy of its `version.dll` outside the game folder so you can restore
   it when returning to the public branch. [Dirt Town Mod Loader 4.1.7](https://github.com/veilednet/DirtTownModLoader/releases/tag/v4.1.7)
3. Extract the mod ZIP into the game's `mods` folder. If upgrading, replace
   the files in the existing `mods/stick_circles/` folder. Check that this
   folder contains `mod.toml` and `stick_circles.dll`.
   [Survey-Stick-Circles-0.7.4-staging5.zip](https://github.com/petrisirkkala/DT-survey-stick-circles/releases/download/v0.7.4-staging5/Survey-Stick-Circles-0.7.4-staging5.zip)
4. Start the game. In `mods/modloader.log`, check for game ID
   `d92831bb5c11` and the line `0.7.4-staging5 ready`.

If Steam updates staging5 to another game build, the loader skips this
release until a compatible mod build is available.

## Credits

- **Petri Sirkkala** designed the mod and tested it in Dirt Town.
- **OpenAI Codex** implemented the mod and wrote its automated tests.
- Thanks to **veilednet**, **Darkwiiyou**, **Fabinext** and the loader contributors
  for the loader, code-mod SDK and paper UI helpers. [Loader license](loader-license.txt) · [SDK license](sdk/LICENSE)
- Thanks to **Omar Cornut** and the Dear ImGui contributors. [Dear ImGui license](third_party/imgui-1.92.9-docking/LICENSE.txt)
- Survey and topology code builds on the earlier Grade Subdivision work in this project. [Project license](LICENSE)

## Development

Run `build_survey.cmd` with Visual Studio 2022 Build Tools and the x64 C++
toolchain. The output folder is `stick_circles`. Run `test_native.cmd` to
build the DLL and exercise the native submission path with a mock site.

The **Build Survey Stick Circles** workflow builds and runs the native tests
on Windows for pushes and pull requests targeting `staging5`. You can also run it
manually from **Actions**. Download the `survey-stick-circles-windows-x64`
artifact and extract it to get the installable ZIP.

Push a tag that matches the version in `stick_circles/mod.toml`, such as
`v0.7.4-staging5`, to attach that build's ZIP to a draft GitHub prerelease.
Review the draft in **Releases** and publish it when ready.

`ML_TICK` copies the validated survey. `ML_FRAME` reads the editor selection
and publishes world-space segments when the selection or survey changes.
The Loader hook in `src/native.h` calls the original grade builder first,
then appends the cached segments to its per-frame line buffer. The engine
owns that storage and handles camera transformation and GPU submission.
The mod adds transient draw data and keeps its settings in its own files.

Before supporting a new build, recheck the grade builder call site,
buffer layout, aligned allocation functions and renderer against that build.
Test Road and Pad in game with sticks of different heights. Check that the
player occludes the guides and that toggling twice restores the original lines.
