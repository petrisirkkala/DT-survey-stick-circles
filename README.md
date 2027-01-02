# Survey Stick Circles 0.8.1-staging5

Use the cyan ruler to space grade sticks along a road, turn a square corner
or lay out a pad. Adjustable orange and yellow rings help you repeat a gap
in any direction. The pause map shows where each group of sticks is.

**Steam staging5** · [Installation](#install-on-staging5) · [Nexus Mods](https://www.nexusmods.com/dirttown/mods/867?tab=files)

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
of you, on the far side of the line. The crosshair follows the ground
height beneath the player with a short, frame-rate-independent smoothing
period. Its distances remain horizontal.

The default preview is **To stick**. Cycle the placement preview to choose:

- **Off**: hide temporary guides.
- **Crosshair**: horizontal ruler and dashed spacing rings.
- **From stick**: 3D distance measured from the selected stick toward its
  directly connected Road or Pad neighbours.
- **To stick**: reverse each ruler so its zero is at the neighbouring stick.

The two stick-to-stick modes measure along the actual sloping grade segment.
When no stick is being edited, the live placement ghost becomes the measuring
point. In Pad mode it measures to up to six nearby sticks in distinct directions;
in Road mode it uses the nearest road segment's endpoints. These preview
neighbours are estimates, not a prediction of the final grading network.
When two neighbouring directions differ by less than 15 degrees, the closer
stick has priority. Exact total distances are labelled to the nearest centimetre
near the destination end. Overlapping text is omitted, prioritising angles
and then exact total distances. Labels face the camera for readability.
The game's own grade lines and manually enabled circles are unaffected.

### Turn and grade-change angles

Adjacent measurement rays show a horizontal angle (phi) and signed grade
change (theta), rounded to whole degrees. A positive grade change indicates
a valley, a negative change a crest; zero means the longitudinal grade
continues unchanged. A square marker appears within one degree of a
horizontal right angle, and a double marker near 180 degrees. The marker
connects the sloping rulers visually; it is not a 3D angle protractor.

![Edit mode showing a 90 degree corner and a second 41 degree angle, with separate horizontal and grade-change readings](docs/angle-guides-edit.png)

![Live ghost stick placement on a pad, with multiple distance rulers, turn angles, and grade-change readings](docs/ghost-angle-guides.png)

## Controls

| While you are… | Action | Keyboard | Xbox |
| --- | --- | --- | --- |
| Placing sticks | Cycle stick preview modes | Hold Caps Lock | Hold Back |
| Editing a stick | Toggle that stick’s two circles | Tap R | Tap A |
| Editing a stick | Adjust the radii | Hold R | Hold A |
| Using the tool | Show or hide all guides for this session | Ctrl+Alt+C | — |

Hold for half a second on all three input types to cycle preview modes. If **Back** is bound to Grade grid, tapping it during
placement switches the grid on release. Holding it leaves the grid unchanged.
Expand **F1** to see the shortcuts for your current input device.
Open **Distance Guides > Settings > Key bindings** to change the three
keyboard shortcuts, gamepad buttons and joystick buttons in a single table. Defaults are shown above; Interact follows the game's binding. The mod loader stores these preferences in `mod_configs/stick_circles.ini`.

![Key Bindings showing keyboard, gamepad and joystick assignments with advisory warnings](docs/key-bindings.png)

## Repeat a spacing pattern

The orange and yellow circles start at **1.5 m** and **3 m**. The preview
repeats those gaps from the same centre, so the next rings are at **4.5 m**
and **6 m**. For alternating gaps of 1 m and 1.5 m, set the radii to **1 m**
and **2.5 m**. The rings then fall at **1, 2.5, 3.5, 5, 6 and 7.5 m**.
Temporary preview rings use approximately 20 cm dashes at every radius; saved stick circles are solid.
The order of the two radii does not matter; each retains its selected
colour. Equal radii repeat as a single ring at that spacing.

![Distance Guides panel and orange and yellow guide circles at Flower Hill](docs/distance-guides-flower-hill.png)

While editing a stick, hold **R** or **A** to open **Distance Guides**.

- Drag a slider, enter a value in metres or use left and right for 0.05 m steps.
  Set a radius to **0** to disable just that ring.
- Changes to the selected stick are saved automatically. Tick **Apply to all red sticks** (or the current colour)
  to preview the same radii on the other sticks. Unticking restores the others'
  previous radii; closing while checked saves the radii for the entire group,
  including sticks with circles turned off.
- Move focus with the D-pad, arrow keys or **Tab**. Press **A**, **Enter** or
  **Space** to activate a checkbox or button. **Esc** or **B** closes.

New sticks follow your last circle toggle, starting with circles off. The last
radii you applied become the defaults for new sticks and for sticks without
saved radii. These defaults carry across sites until you close the game.

Only the selected group’s guides appear. Each stick’s own circles sit at
its grade mark. Both Road and Pad sticks have full circles, including Pad boundary sticks.

## Personalise the distance guides

Open **Distance Guides** while editing a stick (hold **R** or **A**),
then choose **Settings**. Use the independent switches for placement preview
rings, the ruler and crosshair, and the ability to hide stick groups.
Manually enabled stick circles are not affected by the preview switch.

Choose default radii, individual colour swatches for the first ring, second
ring and ruler, line opacity and an optional dark ruler outline. Changes take effect immediately and are saved automatically
for future sessions; **Reset defaults** restores the original defaults.
Optionally enable **Interact toggles stick editing** to finish editing by
tapping the same Interact binding again; it is off by default.
If group hiding is disabled, hidden sticks are shown without erasing their
saved preferences. Re-enabling the feature restores those preferences.
Existing per-stick radii and saved circle visibility are unchanged.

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
   [Survey-Stick-Circles-0.8.1-staging5.zip](https://github.com/petrisirkkala/DT-survey-stick-circles/releases/download/v0.8.1-staging5/Survey-Stick-Circles-0.8.1-staging5.zip)
4. Start the game. In `mods/modloader.log`, check for game ID
   `d92831bb5c11` and the line `0.8.1-staging5 ready`.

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
`v0.8.1-staging5`, to attach that build's ZIP to a draft GitHub prerelease.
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

### Binding conflicts (experimental)

The Key Bindings view lists each action with keyboard, XInput gamepad and DirectInput joystick buttons side by side. X clears a binding and the circular arrow restores its default. Keep at least one Adjust radii binding; R is a recovery key if the configured controller is unavailable. Warnings are advisory: duplicate mod bindings and observed staging5 game defaults may be shown, but custom game bindings and other mods are not checked. Joystick warnings compare device instance and button, not axes. A hold binding may also trigger an existing game action; for example, LB can switch the grade group. Only the original Back / Grade grid special case separates the short game press and the mod hold. The native action wheel can still open on its assigned button during capture; avoid using that button for mod shortcuts.
