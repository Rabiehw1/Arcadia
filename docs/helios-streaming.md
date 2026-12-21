# Helios streaming on Windows

Helios is the Windows host. Moonlight receives the entire primary display. Helios 0.1.6 and the matching launcher send only the game process tree’s audio in Arcadia mode. The library stays silent. Desktop mode and older hosts share system sound. Close sensitive windows and use a trusted home network. The host accepts gamepad input. Keyboard, mouse and touch forwarding stay disabled.

## Use the local preview

1. Keep the normal Arcadia installation in place. Use Helios 0.1.3 or later installed with `-PreviewLauncher` pointing to this isolated preview. Close any older portable Helios dashboard first.
2. Open **Settings → Streaming**. Check that the service is ready and the virtual Xbox controller is installed. The service starts automatically and waits offline until you enable hosting.
3. Choose the home Wi-Fi or Ethernet address. **This PC only** allows local testing. Select a bitrate limit of 15, 25 or 50 Mbps. Choose the resolution and frame rate in Moonlight.
4. Choose **Arcadia only**, **Bookmarks** or **Recently played**. Start streaming. The latter two add up to six games from installed emulators. Stop and restart streaming after changing the list.
5. Select the PC in Moonlight. For a new device, confirm the requesting device and address in Arcadia, enter the four-digit PIN shown on the TV and select **Pair device**. A previously paired TV keeps its pairing. Device details are available while the host is running.
6. Choose Arcadia, browse the library and launch a game. Use the emulator's **Return to library** action to come back to the launcher. End the session from Moonlight, then use **Stop streaming** in Arcadia to disable hosting.

Closing the host dashboard or Arcadia leaves background hosting enabled. An explicit stop clears the automatic hosting choice. The service is restricted to its installing account on the Windows console. It stops the worker when that account signs out. It leaves the Windows firewall and router alone.

## Windows installation and releases

Helios 0.1.1 includes a service supervisor, a session broker, a host, a dashboard and an optional controller installer. The supervisor is installed in Program Files. The service keeps its own protected, per-account copy of the host identity and paired devices. Never distribute local host state, pairing files or keys.

Arcadia reads the Helios release manifest and checks the Windows archive's size and SHA-256 digest before offering elevated setup. Release signatures are not required or checked. The controller installer has its own pinned digest and is offered only if the driver is absent. A live install or update requires a published release in the configured Helios repository. During preview testing use the already installed service.

## Launch behavior

Arcadia sends names, opaque game identifiers and optional PNG covers to the service. The service accepts a fixed set of requests over the local session pipe. It never needs a ROM path or an arbitrary launch command. A TV request is consumed once. Expired requests are discarded. A missing game falls back to the library. An active game is left alone.

The library selects a matching display mode when supported and otherwise fills the desktop. Arcadia retains its original window position and size across reconnects. The library restores the local window after the game exits.

## Phase 3 preview

A TV launch can add the emulator's `tv_fullscreen_args` before its game arguments. Reality uses `--fullscreen` to request a borderless window for this launch. The paired video plugin keeps this separate from the saved desktop setting. Local games and settings-only launches keep their normal arguments.

On a TV that reserves Guide, hold Back and Start together for one second with Helios 0.1.5. Let both buttons go before trying again. Helios sends one Guide press to the same virtual controller. A physical Guide still works when the client forwards it.

After Arcadia sees a connected stream, the first successful disconnected status requests the active game's paused menu. The player chooses when to resume. The request never closes a menu. An unavailable service or a failed poll alone does not constitute a disconnect. Older emulator packages without a listener continue running. An unavailable application loopback endpoint or a missing launcher handoff leaves game sound muted. Check the host log for an activation error and confirm that the service and launcher are the matching builds.

See the [TV handoff checklist](helios-tv-checks.md) for the Windows results and remaining device tests.

When configured for a preview, Helios opens or focuses only that preview, even with the released Arcadia open. The preview reads `tv-preview-request.json` and the production launcher reads `tv-request.json`. Use only one isolated preview at a time. Rerun the Helios installer with the new `-PreviewLauncher` path after replacing the test executable. An ordinary Helios install restores the target in Program Files (x86).

## Phase 5 preview

See [Independent TV across emulators](helios-independent-tv.md) for the separate display, controller and audio pilot and its acceptance checks.

## Developer checks

- Use CMake with `BUILD_TESTING=ON`. For a side-by-side Windows test build set `ARCADIA_ISOLATED_PREVIEW=ON` and use a version ending in `-dev`. Extract into a writable folder. The preview stores launcher data beside the executable and skips legacy library migration. It uses the same Windows service as the installed launcher.
- Run CTest for tile limits, ordering, identifiers, launch request validation, reconnects and window restoration. The window test uses SDL's in-memory driver.
- Build the separate `arcadia-service-check` target and run `arcadia-service-check.exe --isolated-loopback` while hosting is off. It registers a temporary tile on the PC only, checks the service connection and stops the host.
- Before release, use a real Google TV controller to choose Arcadia, launch Mario Kart 64 in Reality, exit to the library and disconnect. Check the actual display mode, controller focus, audio and restoration. Repeat after a reboot. Verify lock and UAC behavior separately on the PC.
