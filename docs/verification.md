# Spinny ADV firmware test build

Based on v1.6 (cd72142). The stored layout stays at 0x5B08. Existing mouse and arrow profiles
with an unusable Pad A binding load with left click. Gamepad profiles keep Pad A.
The idle presence check now preserves the filter while the knob remains plugged in.
Clutch clears accumulated relative movement on the next output tick.

## Hardware checklist

Keep the previous app image on the SD card for rollback. Record custom settings first.
Install the app-only file with M5Launcher. The merged USB image overwrites the launcher.

1. Load an existing custom profile. Confirm its name and sensitivity after a restart.
2. Start Match paddle on NES. Hold / immediately. Movement toward the right must begin only
   after the starting sweep. Press backtick mid-sweep and check the old sensitivity remains.
3. Disconnect during the starting sweep. Reconnect without removing the device on Windows.
   Check for unexpected motion, then start a fresh match. Repeat after restarting Windows.
4. In the middle of travel, leave the knob stationary for 30 seconds. Watch for periodic
   motion. Spin quickly, hold FN and reposition. Check that earlier motion does not continue.
5. Check fire on Space and G0 in all three modes. Pad A should only appear in Gamepad.
6. If NES works and an arcade core stays pinned, compare RetroArch Port 1 and Port 2 mouse
   indices. For Kaboom! use Stella and the Atari profile. Record the core and sensitivity.

The controller can count notifications accepted by the Bluetooth stack. It cannot measure
where the emulator drew the paddle or guarantee delivery across a dropped link.

## Build notes

The test build used local copies of the pinned PlatformIO packages and library sources
because the package downloader encountered certificate errors. Transitive library downloads
were disabled for that build. The repository keeps its original platformio.ini.
The SDK overrides CONFIG_BT_NIMBLE_MAX_CONNECTIONS=1 with 3. Spinny tracks one handle
and skips advertising while connected. Test with one host. No multi-host support is implied.
The optional FreeRTOS debugger extension failed to install and was unused for this release build.
