# Power On launch regression check

Run this on Windows when changing the launcher, controller polling, emulator startup, or media packaging. Use an isolated library and local media. Exercise Coppermine, Holly, Reality, Scarab and Titan individually.

1. Select **Play Power On animation before games** in the system settings. Set the emulator to fullscreen. Record the monitor with speaker loopback and sample which process owns the center and bottom edge of the screen. A window-only recording can miss desktop flashes.
2. Click Play. Compare the four-second opening and sound with `assets/branding/power-on.mp4`. Check the handoff frame by frame for desktop, taskbar, helper console, or library exposure. Include a fullscreen run where the game changes display resolution and one where it briefly opens a smaller window.
3. Hold controller Start through launch. The sting should continue until its natural end. Repeat, releasing Start and pressing it again during playback. Hold through the cut to black. The emulator should wait for release. Check that the game receives no launch or skip press. Repeat with Escape for the skip.
4. Check `consoles/<id>/logs/power-on.log` against the recording. Times are Windows uptime in milliseconds. Expect one film start, one end or skip, audio closed, controls released, one emulator process start, visibility for the same PID, then cover removal. Confirm speaker output from the sting ends before game startup. Verify that exiting the game restores the library.
5. Repeat in windowed mode. The desktop can be visible around a window once the game appears. It should never replace the game area during handoff.
6. Disable Power On for one system and restart Arcadia. That system should start directly while other systems retain their own preference. Standalone emulator and settings-only launches always bypass the sting.
7. In a disposable copy, omit the MP4. Expect a decode failure in the log and a successful game launch. On a separate run close Arcadia during the intro and verify the emulator never starts.

## First launch and saved window preferences

For each system, start with a disposable profile with no emulator configuration file. Leave the Video settings untouched. Confirm that the first game fills the monitor by the time the cover disappears and stays fullscreen on relaunch. Then clear **Start in fullscreen**, save and relaunch. Check that the game opens windowed without waiting for the fullscreen timeout. Re-enable fullscreen and check the next launch again.
