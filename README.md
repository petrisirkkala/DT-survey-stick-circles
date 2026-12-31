# Survey Stick Circles 0.8.1

Use the cyan ruler to space grade sticks along a road, turn a square corner
or lay out a pad. Adjustable orange and yellow rings help you repeat a gap
in any direction. The pause map shows where each group of sticks is.

**Public Steam branch** · [Installation](#installation) · [Nexus Mods](https://www.nexusmods.com/dirttown/mods/867?tab=files)

![Grade sticks arranged in a circle on a pad, with overlapping orange and yellow rings and a cyan ruler marked in metres](docs/placement-guides.png)

## Place sticks 3 m apart and turn a corner

1. Equip **Grade sticks** in single player. Place a stick, or aim at an
   existing one and tap **F** to use it as your starting point.
2. Follow a cyan line to **3 m** and place the next stick. Short marks are
   **25 cm** apart. Longer marks show whole metres. The nearest line extends
   as you walk, with metre labels near you.
3. For a straight road, keep following the same line. For a **90° turn**,
   follow either side line to the next 3 m mark.

The first stick in a group uses compass directions. After that, the last two
sticks you placed or opened for editing in that group set the direction.
This works in both Road and Pad modes. The guides are visual aids. You place
each stick yourself.

Each line starts at 2.27 m. The nearest one extends to your distance from
the starting stick plus 4 m, up to 100 m. Metre labels appear within 6 m
of you, on the far side of the line.

## Controls

| While you are… | Action | Keyboard | Xbox |
| --- | --- | --- | --- |
| Placing sticks | Show or hide the ruler and preview rings | Caps Lock | Hold Back |
| Editing a stick | Toggle that stick’s two circles | Tap Space | Tap Back |
| Editing a stick | Adjust the radii | Hold Space | Hold Back |
| Using the tool | Show or hide all guides for this session | Ctrl+Alt+C | — |

Hold for half a second. If **Back** is bound to Grade grid, tapping it during
placement switches the grid on release. Holding it leaves the grid unchanged.
Expand **F1** to see the shortcuts for your current input device.

## Repeat a spacing pattern

The orange and yellow circles start at **1.5 m** and **3 m**. The preview
repeats those gaps from the same centre, so the next rings are at **4.5 m**
and **6 m**. For alternating gaps of 1 m and 1.5 m, set the radii to **1 m**
and **2.5 m**. The rings then fall at **1, 2.5, 3.5, 5, 6 and 7.5 m**.

![Distance Guides panel and orange and yellow guide circles at Flower Hill](docs/distance-guides-flower-hill.png)

While editing a stick, hold **Space** or **Back** to open **Distance Guides**.

- Drag a slider, enter a value in metres or use left and right for 0.10 m steps.
- Choose **Apply** to change the selected stick. Tick **Apply to group** first
  to change every stick in the group, including those with circles turned off.
- Move focus with the D-pad, arrow keys or **Tab**. Press **A**, **Enter** or
  **Space** to activate a checkbox or button. **Esc** or **B** cancels.

New sticks follow your last circle toggle, starting with circles off. The last
radii you applied become the defaults for new sticks and for sticks without
saved radii. These defaults carry across sites until you close the game.

Only the selected group’s guides appear. Each stick’s own circles sit at
its grade mark. Road sticks have full circles. On a Pad with triangles, the
guides follow the angles of the triangles meeting at each stick. A Pad with
only one or two sticks uses full circles.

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
its own group visibility settings. Removing a group clears its hidden state. Older single-player saves with hidden empty groups are repaired automatically.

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

## Installation

Tested with Dirt Town 0.2.0 build `8bc760ee0dcf` on Windows x64. The native
integration is tied to this game build and uses Community Loader 4.0.12.

1. Install [Dirt Town Community Loader 4.0.12](https://github.com/Fabinext/DirtTownCommunityLoader/releases/tag/v4.0.12)
   in the Dirt Town installation folder.
2. Close Dirt Town and extract the [stable mod ZIP](https://github.com/petrisirkkala/DT-survey-stick-circles/releases/latest) into the game's `mods` folder.
   In Steam, **Manage → Browse local files** opens the game folder. Check
   that `mods/stick_circles/` contains `mod.toml` and `stick_circles.dll`.
3. Start the game. Check for **Survey Stick Circles** in **Loader Mods**, or
   look for `0.8.1 ready` in `mods/modloader.log`.

To update the mod, close the game before replacing its files. The loader
keeps the previous DLL loaded until the game exits.

## Credits

- **Petri Sirkkala** designed the mod and tested it in Dirt Town.
- **OpenAI Codex** implemented the mod and wrote its automated tests.
- Thanks to **veilednet**, **Fabinext** and the Community Loader contributors
  for the loader, code-mod SDK and paper UI helpers. [Loader license](loader-license.txt) · [SDK license](sdk/LICENSE)
- Thanks to **Omar Cornut** and the Dear ImGui contributors. [Dear ImGui license](third_party/imgui-1.92.9-docking/LICENSE.txt)
- Survey and topology code builds on the earlier Grade Subdivision work in this project. [Project license](LICENSE)

## Development

Run `build_survey.cmd` with Visual Studio 2022 Build Tools and the x64 C++
toolchain. The output folder is `stick_circles`. Run `test_native.cmd` to
build the DLL and exercise the native submission path with a mock site.

The **Build Survey Stick Circles** workflow builds and runs the native tests
on Windows for pushes and pull requests targeting `main`. You can also run it
manually from **Actions**. Download the `survey-stick-circles-windows-x64`
artifact and extract it to get the installable ZIP.

Push a tag that matches the version in `stick_circles/mod.toml`, such as
`v0.8.1`, to attach that build's ZIP to a draft GitHub Release. Review the
draft in **Releases** and publish it when ready.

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
