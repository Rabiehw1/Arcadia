# Building the Arcadia game menu and emulator settings

For every new emulator, connect the same native menu to [Helios TV launches and disconnects](helios-emulator-integration.md).

This standard applies to the **in-game menu of every current and future Arcadia emulator**. The emulator renders the menu inside its game window. Arcadia keeps its existing universal settings unchanged.

**Adding a console?** Start with [Future emulator integration](#future-emulator-integration). The seven designs below are examples of the shared standard. Their screenshots describe the target appearance. Check each port’s implementation and test results separately.

Use the same five game actions, tab order, navigation and focus behavior everywhere. Change the artwork, colors, console tab and settings data per emulator. The reference images show **Settings selected and Video open**. They illustrate a single page of options. They do not define defaults or limit which features ship.

![Reality game menu with Settings selected and Video open](menu-references/reality.png)

## Full native settings coverage is required in-game

**Every emulator must expose its complete native settings through its own in-game Settings panel.** This requirement applies only to the in-game menu. Include options unique to a single emulator, game, renderer or accessory. The shared layout determines where players find settings. The emulator determines which settings exist.

- Inventory all user-configurable options, including advanced, experimental, plugin, firmware, peripheral, per-game, profile and configuration-file-only options. Preserve their full choices, ranges, defaults, dependencies, override rules and application timing.
- Place unique settings alongside related controls. For example, Scarab’s PGXP controls belong under Video even if no other emulator supports them. Give an unmatched category a named subpage under the console tab. Add as many groups and subpages as needed.
- Keep conditional options discoverable. Explain what enables them and make them editable when the native prerequisites are met. A disconnected device or inactive renderer does not justify deleting its settings or resetting stored values.
- If an option needs a new control or storage adapter, implement it in the emulator. A raw configuration file, read-only placeholder or link to a legacy window does not count as coverage for an editable option.

## Future emulator integration

Follow these steps for a new emulator, a new console supported by an existing emulator, or a port that already has a native settings window. Track each console separately even when several consoles share one executable.

1. **Inventory the port.** Choose a stable console ID matching `consoles/<id>.json`. Record the emulator name, console tab label, standalone exit destination, launch arguments, data root and native configuration files. Walk every native menu, hotkey, peripheral and core setting. Include features available only with particular renderers, media or devices.
2. **Map each feature.** Use the worksheet below before building the UI. Keep the five root actions and five top-level tabs in [section 3](#3-preserve-every-command). Map each native setting to an in-game destination. Use the console tab for any category without a shared destination. Disable a shared action with a reason only when the emulator or current session cannot perform it.
3. **Create the theme.** Follow sections 1 and 2. Extract the logo, focus color, heading color and background motif from the new opening. Add the theme to the reference table, save a 1600 × 960 Settings preview in `docs/menu-references/` and link it from the table. Package the standalone logo asset separately. Verify the menu with intro playback disabled.
4. **Wire the game menu.** Implement the input, pause, focus and action handling in sections 2–4. Connect each command to its existing native handler. Prove the path from Guide to Settings, through a subpage, back to Resume game and out to the library before migrating the rest of the controls.
5. **Connect the in-game settings.** Follow sections 4 and 5. Register each setting with the emulator and use its native configuration layer. Verify that live changes, deferred changes and controller bindings persist according to their native scope. Leave Arcadia’s universal settings unchanged.
6. **Ship only after verification.** Run the [Windows checklist](#6-verify-each-port-on-windows) against the packaged build. Attach the completed inventory, screenshots and test results to the change. Record why any check is inapplicable. Resolve missing commands, failed checks and untested applicable paths before release. Keep the native settings entry point until the in-game menu covers the full native inventory.

### Feature mapping worksheet

Copy these columns into the port’s implementation notes. Replace the examples with the port’s real handlers, keys and test results. Give each setting or command its own row.

| Native feature | In-game destination | Handler or stored ID | Availability and application | Verification |
|---|---|---|---|---|
| Screenshot | General → Game session | Native screenshot handler | Running game, immediate | Saved image excludes menu |
| Reality downscale steps | Video → Video interface | `DownscaleSteps` | Integer 0–3, use native apply timing | Check both bounds and relaunch |
| Holly VMU manager | General → Saves & storage | Native VMU manager | Dreamcast storage tools | B returns to storage with focus restored |

For each stored value also record its file, section, type, default, allowed values or bounds, and whether it applies live or on the next launch. For a command record its success, failure and cancellation paths. If a capability is missing, document the limitation in the inventory instead of inventing a setting.

### Which references to use

Use Reality and Scarab for input and settings registry examples, Coppermine for native menu actions, Holly for storage and media, Titan for launch context, and Gekko and Broadway for the shared-engine case. Section 4 identifies source locations and configuration files. Where an older implementation differs from this guide, follow the shared behavior here and preserve the port’s native functionality.

## 1. Choose the emulator theme

Open any name for the full 1600 × 960 reference. Colors are sRGB. Use the focus color for the gear, selected outline, tab underline, arrows and enabled switches. Use the heading color for group labels. Keep inactive text neutral.

| Reference | Console tab | Backdrop | Panel | Focus | Heading | Opening motif |
|---|---|---|---|---|---|---|
| [Reality](menu-references/reality.png) | Nintendo 64 | `#090E19` | `#111A29` | `#6FC7FF` | `#59F0B6` | Prismatic cube, perspective grid |
| [Coppermine](menu-references/coppermine.png) | Xbox | `#080F10` | `#101B1B` | `#60F6AE` | `#F8AE6E` | Copper crest, green circuits |
| [Holly](menu-references/holly.png) | Dreamcast | `#0B0E18` | `#151B28` | `#FFA54C` | `#FFC589` | Silver and orange, concentric rings |
| [Titan](menu-references/titan.png) | Saturn | `#070E1A` | `#101C2B` | `#67CBFF` | `#A4D2FF` | Silver planet, blue orbits |
| [Scarab](menu-references/scarab.png) | PlayStation | `#10101A` | `#1B1C2A` | `#B1A7FF` | `#CECAFF` | Platinum scarab, lavender facets |
| [Gekko](menu-references/gekko.png) | GameCube | `#0C0919` | `#191629` | `#B483FF` | `#D6BEFF` | Violet cube, geometric grid |
| [Broadway](menu-references/broadway.png) | Wii | `#060F18` | `#0E1B27` | `#52E3FF` | `#AEE3FF` | Cyan crystal, fine circuit traces |

Use the final logo and wordmark from the emulator opening, including its subtitle. Preserve the proportions and fade the edges into the panel. Bundle a still with the emulator so the menu works with intros disabled, offline and in standalone mode. If missing, display the emulator name and console in text. Never play the opening again to draw the menu. The PNGs in this guide are design references only.

## 2. Build the in-game overlay

1. Open on a fresh Guide or Escape press. Keep existing shortcuts such as Holly’s View and Tab, Reality’s Back + Start and Scarab’s one-second Select + Start. Consume the event once even if two input APIs report it.
2. Preserve the current pause and audio state. Pause emulation and game audio before showing the menu. Keep rendering the UI over the last game frame, dimmed with the theme backdrop. Avoid a window switch, display-mode change or desktop flash.
3. Center the branded game menu alone with **Resume game** focused. Selecting Settings reveals the panel to its right. Keep the Settings row highlighted as the parent. Show a separate focus outline on the current editable row. Keep the panel open when switching tabs or entering subpages.
4. Keep the pause through pickers, capture, confirmations and errors. On dismissal restore only the state the overlay changed. Wait for held menu inputs to return to neutral before forwarding them to the game. Exiting to the library must never briefly resume play.

### Layout at the reference size

| Element | Specification in design pixels |
|---|---|
| Composition | Center a 438 × 792 menu and 966 × 792 panel with a 34 px gap. At 1600 × 960 the left edges are 81 and 553, top 84. |
| Surfaces | 26 px corner radius, 1 px pale border at 22% opacity, soft shadow. Keep patterns faint behind the header and outside the cards. |
| Menu | 351 px artwork area, 24 px side insets, 70 px rows, 4 px gaps. Separate the exit action with a rule. |
| Selected Settings | 26 px outline gear, bold white label, right chevron, 2 px focus border, 15 px radius and a soft tinted fill. |
| Settings header | 120 px high with gear, title, short metallic accent strip and 45 px pointer-only close button. |
| Tabs and body | 74 px tab bar, 3 px active underline, 38 px body insets. Group rows in rounded boxes with thin separators. |
| Controls | 65 px minimum row, icon and label left, value right. Use paired arrows for choices, On/Off text with a 53 × 29 switch for booleans. |
| Footer | 76 px, pinned. LB/RB Tabs on the left. D-pad Navigate, A Select and B Back on the right. Adapt hints to the focused control and input device. |
| Type | Segoe UI on Windows or a metrically similar bundled face. Title 40, menu 24, row 22, tabs 20, hints 19, uppercase group headings 16. Use consistent outline icons. |

Measure in the game window’s usable area. Apply DPI and user scale once. Allow scrolling in the body and keep the focused control in view. If the panels no longer fit at a readable size, show only the active panel, with Back restoring the previous focus. Let long tabs scroll into view and wrap labels before clipping values. On short screens shrink the artwork first. Keep the header, tabs and footer reachable at 100%, 150% and 200% scale.

## 3. Preserve every command

The Xbox Guide button opens exactly these five actions in this order. Keep all native configuration controls under **Settings**. Do not add buttons or settings to the root menu.

| Row | Result |
|---|---|
| Resume game | Dismiss the overlay. |
| Save state | Save to the current slot. Confirm success before closing. On failure stay open and offer the error. |
| Load state | Show slot number, timestamp and availability. Use the emulator’s actual slot range. Load only after selection. |
| Settings | Open General on first use, then restore the last tab and row for this game session. |
| Return to library | Flush changes and exit to Arcadia. For standalone launches show **Quit <Emulator>**, or **Close game** when returning to an internal library. |

Use the emulator’s launch context to determine the exit destination. Titan’s `launchedByArcadia` in `apps/ymir-sdl3/src/main.cpp` is an example. A game filename alone does not imply an Arcadia launch.

### Where the other actions go

| Tab, in order | Required destinations |
|---|---|
| General | **Game session** contains Screenshot, Change disc and Restart game. **Saves & storage** contains Manage saves, current state slot and console storage tools. Include emulation preferences and hotkeys here. |
| Video | Display first, then renderer and console-specific graphics groups. Respect active backend capabilities. |
| Audio | Volume, mute, audio device, latency and supported effects. |
| Controllers | Device and port selection, per-port remapping, dead zones, controller accessories and input profiles where supported. |
| Console name | Hardware, firmware, system options, specialized tools and every remaining native settings category. Give each category a clearly labeled subpage. |

Capture the game image without the overlay. Use the existing media picker for eligible discs and playlists. Disable Change disc with a reason for cartridges or unavailable media. Confirm restart and save deletion with Cancel focused and require a fresh press. Preserve Holly’s **Manage VMU** name and its return path to Saves & storage. Keep state slots distinct from in-game saves. Do not change the relative order of common controls when a capability is missing.

### Controller and keyboard behavior

| Input | Behavior |
|---|---|
| D-pad, left stick or arrows | Up/down moves one enabled row per press or stick deflection. Require neutral before another move. Left/right adjusts a value within its bounds. |
| LB/RB or Page Up/Page Down | Switch tabs. Remember the row and scroll position per tab. |
| A or Enter | Activate, toggle, choose or begin editing. A held press must never confirm the next screen. |
| B, Guide or Escape | Back out one level. From Settings return to the Settings row. From the root dismiss the menu. |
| Mouse | Click rows, controls or tabs directly. Wheel scrolls the body. The header × dismisses the overlay and stays out of controller focus. |

During binding capture, wait for the activating control to be released. Directions and B are bindable. Guide and Escape cancel capture and remain reserved for the menu. Consume the cancellation event. Restore the previous binding on cancellation or device loss. Preserve keyboard and mouse access if a controller disconnects.

## 4. Connect the interface to each emulator

Use Reality’s `src/video/game_menu.cpp` and Scarab’s `src/menu.cpp` as references for separating input, layout and drawing. The approved images above govern appearance. Use the existing native action handlers, including Coppermine’s `ui/xui/popup-menu.cc`, Holly’s `core/ui/gui.cpp` and Titan’s `apps/ymir-sdl3/src/app/app.cpp`.

- **Input** supplies pressed edges, text, pointer events and captured controls. **State** holds the screen stack, selected tab, row IDs, slot, pause ownership, scale and capabilities.
- **Update** computes focus and returns an action. The emulator performs it and reports success or failure. **Draw** renders the result without writing files, advancing the game or repeating actions.
- **Theme** supplies only artwork, colors and decoration. **Settings registry** supplies stable section/key IDs, labels, help, groups, types, choices, bounds, steps, defaults, availability, current values and whether a change applies live. Use Scarab’s `src/settings.h` as a reference. Map native categories into the five tabs without renaming stored keys.
- Show help for the focused row and mark deferred changes **Next game**. Validate against native constraints before applying or saving. Preserve user values, comments and unknown keys. Report write failures and restore the last valid value. Preserve unrelated values when writing changes.

| Console ID | Existing configuration | Examples to preserve |
|---|---|---|
| `n64` | `reality.cfg`, Mupen-style INI | Video interface filters, overscan, DownscaleSteps restricted to 0–3 |
| `xbox` | `coppermine.toml` | Renderer, shader cache, snapshots, network and storage |
| `dreamcast` | `emu.cfg`, INI | PowerVR modifier volumes, fog, VMU and disc controls |
| `saturn` | `Titan.toml` | Resolution scaling, transparent meshes, cartridges and Saturn tools |
| `ps1` | `scarab.cfg`, Mupen-style INI | PGXP, memory cards and multi-disc selection |
| `gamecube` | `Config/Gekko.ini` and native companion files | GameCube ports, memory cards and graphics enhancements |
| `wii` | `Config/Gekko.ini` and native companion files | Wii Remotes, motion controls and Wii system settings |
| `wiiu` | `settings.xml`, XML (Espresso) | GamePad screen layout, accounts, graphic packs and controller profiles |

Resolve files relative to the data directory for the launched console. Gekko and Broadway share code and filenames. Keep their data roots independent. Route each setting through the emulator’s own configuration layer, including settings stored in companion files.

## 5. Preserve Arcadia’s existing universal settings

Keep the launcher’s current controls, defaults, layout and behavior intact. Do not add emulator-specific settings, new launcher pages or catalogue exports as part of this menu work. Leave existing launcher entries and integrations in place.

When the emulator and Arcadia already share a setting, preserve its current storage key, format and meaning. Check that saving an emulator-specific option leaves unrelated universal preferences intact. A setting without an Arcadia control still requires full in-game support.

## 6. Verify each port on Windows

Record the emulator build, game, launch mode, renderer, display scale and input device for each pass. Keep the before-and-after command inventory with the results.

- [ ] Compare the root and expanded Video panel with the linked reference. Test 960 × 720, 1280 × 720 and fullscreen at 100%, 150% and 200% scale. Check long labels, narrow layouts, scrolling and focus visibility.
- [ ] Launch from Arcadia and standalone, with openings enabled and disabled. Check that the logo loads and the exit destination is correct in each case.
- [ ] Use a physical Xbox controller, keyboard and mouse. Hold Guide, Down and A separately. Verify one action per press, no game input leakage and correct Back behavior from each depth.
- [ ] Open during play and while already paused. Verify frozen gameplay, silent game audio and restoration of the prior state. Repeat through a submenu, cancellation and failed action.
- [ ] Exercise save, load, screenshot, restart, media changes and storage management where supported. Use disposable saves. Check unavailable actions, failed writes and cancellation.
- [ ] Remap a button, cancel another capture and disconnect the controller. Verify reserved inputs, fallback controls and binding persistence after relaunch.
- [ ] Change a live setting and a deferred setting where supported in the game menu. Reopen the menu and relaunch the game. Verify native values, bounds, unknown keys and comments. For shared engines, test console isolation in both directions, as with Wii and GameCube.
- [ ] On initial integration and every emulator update, compare the native settings inventory against the in-game Settings panel by stable ID and scope. Check for missing options, reduced choices or ranges, and lost per-game or profile overrides. Include settings that are unavailable under the default configuration. Block release until all discrepancies are resolved.
- [ ] Test in-game input transitions and settings bounds without a window. Verify the packaged menu assets and confirm that Arcadia’s existing universal controls still work unchanged.
- [ ] Confirm every original command has a working destination before retiring a legacy menu or settings window.
