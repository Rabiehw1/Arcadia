# Helios streaming on Windows

Helios is the Windows host. Moonlight on the TV receives the entire display and system audio. Close sensitive windows and use a trusted home network. The host accepts gamepad input. Keyboard, mouse and touch forwarding stay disabled.

## Use the local preview

1. Keep the normal Arcadia installation in place. Open the separate Arcadia preview on the PC before choosing a tile in Moonlight. Close any older portable Helios dashboard first.
2. Open **Settings → Streaming**. Check that the service is ready and the virtual Xbox controller is installed. The service starts automatically and waits offline until you enable hosting.
3. Choose the home Wi-Fi or Ethernet address. **This PC only** allows local testing. Select a bitrate limit of 15, 25 or 50 Mbps. Choose the resolution and frame rate in Moonlight.
4. Choose **Arcadia only**, **Bookmarks** or **Recently played**. Start streaming. The latter two add up to six games from installed emulators. Stop and restart streaming after changing the list.
5. Select the PC in Moonlight. For a new device, confirm the requesting device and address in Arcadia, enter the four-digit PIN shown on the TV and select **Pair device**. A previously paired TV keeps its pairing. Device details are available while the host is running.
6. Choose Arcadia, browse the library and launch a game. Use the emulator's **Return to library** action to come back to the launcher. End the session from Moonlight, then use **Stop streaming** in Arcadia to disable hosting.

Closing the host dashboard or Arcadia leaves background hosting enabled. An explicit stop clears the automatic hosting choice. The service is restricted to its installing account on the Windows console. It stops the worker when that account signs out. It leaves the Windows firewall and router alone.

## Windows installation and releases

Helios 0.1.1 includes a service supervisor, a session broker, a host, a dashboard and an optional controller installer. The supervisor is installed in Program Files. The service keeps its own protected, per-account copy of the host identity and paired devices. Never distribute local host state, pairing files or keys.

Arcadia checks the signed Helios release manifest and the Windows archive digest before offering elevated setup. The controller installer has its own pinned digest and is offered only if the driver is absent. A live install or update requires a published signed release in the configured Helios repository. During preview testing use the already installed service.

## Launch behavior

Arcadia sends names, opaque game identifiers and optional PNG covers to the service. The service accepts a fixed set of requests over the local session pipe. It never needs a ROM path or an arbitrary launch command. A TV request is consumed once. Expired requests are discarded. A missing game falls back to the library. An active game is left alone.

The library selects a matching display mode when supported and otherwise fills the desktop. Arcadia retains its original window position and size across reconnects. Disconnecting during a game leaves the game running. The library restores the local window after the game exits.

The service's cold-launch target is the installed Arcadia in Program Files (x86). Until that version includes streaming support, start the preview first. The preview may coexist with the installed launcher, which Helios can also bring to the foreground. Only one streaming-capable launcher should run at a time.

## Developer checks

- Use CMake with `BUILD_TESTING=ON`. For a side-by-side Windows test build set `ARCADIA_ISOLATED_PREVIEW=ON` and use a version ending in `-dev`. Extract into a writable folder. The preview stores launcher data beside the executable and skips legacy library migration. It uses the same Windows service as the installed launcher.
- Run CTest for tile limits, ordering, identifiers, launch request validation, reconnects and window restoration. The window test uses SDL's in-memory driver.
- Build the separate `arcadia-service-check` target and run `arcadia-service-check.exe --isolated-loopback` while hosting is off. It registers a temporary tile on the PC only, checks the service connection and stops the host.
- Before release, use a real Google TV controller to choose Arcadia, launch Mario Kart 64 in Reality, exit to the library and disconnect. Check the actual display mode, controller focus, audio and restoration. Repeat after a reboot. Verify lock and UAC behavior separately on the PC.
