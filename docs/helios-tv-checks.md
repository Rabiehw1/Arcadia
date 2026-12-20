# Helios Phase 3 TV handoffs

Start with Reality. Use individual test profiles and one game at a time. An offline pass does not certify a Moonlight session. Keep physical TV tests separate from automated results.

## Current coverage

| Emulator | Windows baseline | Evidence |
| --- | --- | --- |
| Reality | 0.1.45 with the preview launcher, video and input plugins | Mario Kart 64 passed the offline pause and resume tests. Two SDL controllers passed the port replacement test. Live validation pending. |
| Holly | 0.1.31 | Device test pending |
| Gekko | 0.1.16 | Device test pending |
| Broadway | 0.1.16 | Device test pending |
| Scarab | 0.1.25 | Device test pending |
| Titan | 0.1.45 | Device test pending |
| Coppermine | 0.1.129 | Device test pending |
| Waternoose | 0.1.8 | Device test pending |
| Wyvern | No installed package recorded | Provision before device tests |
| Kraken | No installed package recorded | Descriptor absent from this preview. Check integration before device tests. |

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
- The offline runs use synthetic connection changes and keyboard navigation. They do not exercise the network, installed service, physical TV controls or live launcher focus.

## Live acceptance for each emulator

- On a stable connection, start from both the Arcadia library and a direct game tile. Verify borderless presentation, the opening, actual gameplay and library focus on exit.
- Test a physical Guide press where supported and a one-second Back + Start hold. Each opens the menu once. Check short taps, a long hold and release. Check for unintended game actions.
- Disconnect during the opening, during gameplay and inside Settings. Verify that reconnecting keeps the same game paused. Resume explicitly. Check both controller ports with a local controller already connected, including reverse reconnect order.
- Measure PAL at 50 Hz and NTSC at 59.94 Hz across game, capture, encoder and client. Record the negotiated rate and any frame repeats. Verify whether per-process sound can exclude Windows notifications and still return audio to the library.
- Quit through Return to library. Verify controller focus, no duplicate game, and restoration of the desktop after the TV session ends.
