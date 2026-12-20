# Helios Phase 3 TV handoffs

Follow the [emulator integration process](helios-emulator-integration.md) for each new console. Start with Reality. Use individual test profiles and one game at a time. An offline pass does not certify a Moonlight session. Keep physical TV tests separate from automated results.

## Current coverage

The Windows validation builds are on temporary branches. The isolated test harness launches the packaged emulator with a fresh windowed profile, sends the same process-scoped requests as Arcadia, and measures the window. A menu exit means the process closed normally in response to the footer action. Only a live session can confirm restored TV focus.

| Emulator | Build or pilot | Windows evidence |
| --- | --- | --- |
| Reality | 0.1.45 with pilot frontend and plugins | Mario Kart 64 passed pause, resume and controller replacement tests. The player confirmed the TV walkthrough. |
| Holly | [dc43d00](https://github.com/Rabiehw1/Holly/actions/runs/50674828525) | Crazy Taxi 2 passed the Windows menu sequence. |
| Gekko | [8f3773e](https://github.com/Rabiehw1/Gamecube-and-Wii/actions/runs/50674515478) | 007 Agent Under Fire passed the Windows menu sequence. |
| Broadway | [8f3773e](https://github.com/Rabiehw1/Gamecube-and-Wii/actions/runs/50674515478) | Mario Kart Wii passed separately in the Wii profile. |
| Scarab | [1ae2871](https://github.com/Rabiehw1/Playstation-1/actions/runs/50674832444) | 007 The World Is Not Enough passed the Windows menu sequence. |
| Titan | [36ecb07](https://github.com/Rabiehw1/Titan/actions/runs/50675953527) | Die Hard Arcade passed the Windows menu sequence. The validation workflow now checks original database blobs using the release hashes. |
| Coppermine | [cb69ffb](https://github.com/Rabiehw1/Original-Xbox/actions/runs/50674835957) | 007 Everything or Nothing passed with the SDL window in the foreground. The game resumed, paused again, kept Load state selected after a repeat request and exited normally through Return to library. The test used directed keyboard input during the opening logos. |
| Waternoose | [1f62f04](https://github.com/Rabiehw1/Xbox360/actions/runs/50676488390) | Assassin’s Creed III paused on frame 940, advanced to 1099 after Resume, then remained at 1099 through a repeat. The opening test held frame 2. The game exited through its menu and kept the desktop windowed setting. |
| Wyvern | [eb6895d](https://github.com/Rabiehw1/Wyvern/actions/runs/50674520856) | A local EE graphics test ELF passed borderless display, repeated disconnect and exit with five Down steps. A PS2 game still needs testing. |
| Kraken | [9bc099a](https://github.com/Rabiehw1/Kraken/actions/runs/50674517797) | Two configuration runs preserved windowed mode and rotated the log. No PS3 firmware and game were configured for a play test. |

The Windows menu sequence covered borderless presentation, a disconnect during the delegated opening, another run with a resume command and a fresh pause, a repeat during navigation and an exit through the menu. The harness used window-directed keyboard messages. Guest frame counters were measured separately for Reality and Waternoose. See the separate Moonlight input results below for the live device checks.

The Helios chord test passed, including the one-second hold, independent controllers and release behavior. The display selector chose the primary screen in both enumeration orders. These checks do not cover physical controller reattachment or the TV's audio and display timing. The 0.1.6 preview adds application audio and game-aware capture pacing. The TV input checks below used the installed 0.1.6 preview.

## 0.1.6 preview evidence

| Check | Local Windows result |
| --- | --- |
| Library | All ten CTest suites passed. The ten staged package checks and eight shared receiver comparisons passed. |
| Windows process handoff | The actual SDL window and a real child process were recognized by the Helios observer. Switching from 50 to 59.94 and back to the negotiated library rate passed. The observer rejected the publisher as its own child and cleared an exited game. |
| Audio isolation | A 700 Hz test program played beside an unrelated 1300 Hz program. The selected tone measured over 4,000 times the other tone in the front-left channel for stereo, 5.1 and 7.1. No desktop playback settings changed. |
| Controllers | Chord timing and reverse-order slot reservation passed. The host keeps a disconnected TV target neutral until the session is torn down. The live test below found a separate Windows device order issue. |
| Host | Packaging, local-only pairing, listing, restart, persisted test pairing and revocation passed. The test used a separate profile. No game stream ran during the pairing check. |

The measurements above do not establish the TV's physical display mode or the end-to-end delay. A PAL region can still select 60 Hz at runtime. Exercise both modes on the TV and retain the negotiated rate for ambiguous media. The standalone GPU experiment is outside the Phase 3 path.

## TV controller checks with a local pad connected

On December 20, 2026, both controllers appeared as Xbox 360 pads. Three Down presses and three Up presses in the TV library produced 12 state changes on XInput 1 while XInput 0 stayed idle. Holly used SDL joystick 0 for the same TV pad. The order in one input API cannot be used for another. Guide could open a menu independently of the gameplay port.

Only the isolated preview profiles were changed. The [controller check](helios-emulator-integration.md#check-which-controller-reaches-the-game) rejected the previous routes and matched the updated profiles. The results below describe one connection order. A reconnect with different slot numbers and a TV-only launch still need separate checks.

| Game | Physical TV check |
| --- | --- |
| Crazy Taxi 2 | The player confirmed menu navigation and gameplay after assigning the TV pad to Maple A. Holly exited cleanly and kept the assignments. |
| Die Hard Arcade | The player confirmed game input. Titan logged Start, face and D-pad presses on the SDL index assigned to Saturn port one. The updated mapping survived exit. |
| 007 Agent Under Fire | The player confirmed game input with the GameCube profile explicitly selecting the TV pad. |
| 007 Everything or Nothing | The saved port-one GUID matches the TV device. Live retest pending. |
| 007 The World Is Not Enough | The first Moonlight test showed a black picture. The guest continued for 1,000 frames and recorded a Guide menu event. The local Scarab preview at `c4f422a` adds GPU sharing with DXGI. Its hidden orientation, resize and reopen test passed, along with a 420-frame headless run and four menu widths. TV picture retest pending. |

## Reality pilot results

The final Windows run used the released 0.1.45 core, audio and RSP with locally rebuilt frontend, video and input components. It ran with isolated profiles, muted audio, a hidden test window and the compiled Arcadia test sender. The fullscreen check measured the screen bounds and window style. It did not inspect the picture on a TV.

| Test | Observation |
| --- | --- |
| Disconnect in the opening with fullscreen override | The first pause opened and closed at VI 250. The second opened and closed at VI 380. The saved windowed preference survived an audio edit. |
| Disconnect after launch in windowed mode | The first pause opened and closed at VI 181. The second opened and closed at VI 309. The saved fullscreen preference survived the same edit. |
| Repeat while paused | The running menu consumed the signal and stayed open. Both sessions exited normally via Return to library. |
| Two in-process SDL controllers | The replacement first controller was available before gameplay resumed. The second controller stayed on port two. |

## Pause contract for an emulator

1. For interactive Arcadia game launches, create an initially nonsignaled, auto-reset Windows event named `Local\Arcadia.GameMenu.Pause.v1.<pid>` with the decimal game process ID. Keep the handle for this game only.
2. Consume the request on the emulation thread at the first game frame after the opening. Use the existing paused game menu. Drain requests while the menu is up without changing the current settings page, selection or pause state.
3. Keep controller discovery running while gameplay is suspended. Do not shift a connected second player into a vacant first port. Wait for explicit Resume after reconnect.
4. A lost stream during launcher startup may precede the emulator's listener. Arcadia retries while the same game is current. A reconnect cancels undelivered requests. Neither console settings nor local desktop sessions receive a request. Never fall back to an untargeted key press.

## Repeatable Windows checks

- Run CTest with `BUILD_TESTING=ON`. The TV session test uses SDL's dummy video driver and real Windows events. Check the missing listener, repeated status, reconnect, cancelled launch, process change and window restoration cases.
- Run the Helios chord test and Reality's controller and pause tests in their repositories. Pass the path to `arcadia-tv-tests.exe` as `-PauseSender` to exercise the launcher's delivery code. With Reality, the game VI count must stay unchanged between menu open and close, advance after Resume, then stop on the second pause. Verify that an audio edit survives while the old desktop window preference remains intact.
- For Coppermine use `-Visible -CheckResume -CheckReturn`. Focus the game before sending keys and verify the foreground window before each press. A hidden SDL window can consume the pause event while ignoring navigation. Inspect the native shots for the menu, a resumed game frame and the retained Load state selection after two Down presses. Check for a clean exit in `logs/last-session.json`.
- The offline runs use synthetic connection changes and keyboard navigation. They do not exercise the network, installed service, physical TV controls or live launcher focus.

## Live acceptance for each emulator

- On a stable connection, start from both the Arcadia library and a direct game tile. Verify borderless presentation, the opening, actual gameplay and library focus on exit.
- Test a physical Guide press where supported and a one-second Back + Start hold. Each opens the menu once. Check short taps, a long hold and release. Check for unintended game actions.
- Disconnect during the opening, during gameplay and inside Settings. Verify that reconnecting keeps the same game paused. Resume explicitly. Check both controller ports with a local controller already connected, including reverse reconnect order.
- Measure PAL at 50 Hz and NTSC at 59.94 Hz across game, capture, encoder and client. Record the negotiated rate and any frame repeats. Verify game sound is audible, unrelated notifications stay local, the library falls silent and the next game restores game audio.
- Quit through Return to library. Verify controller focus, no duplicate game, and restoration of the desktop after the TV session ends.
