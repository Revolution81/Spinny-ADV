# Spinny: a Bluetooth spinner for Arkanoid on Cardputer ADV

Spinny turns an **M5Stack Cardputer ADV** and an **M5Stack Angle Unit (U005)** into a
wireless spinner (dial) controller. Your PC sees it as a Bluetooth mouse and keyboard,
and optionally a gamepad. You turn the knob, and the paddle moves.

![Spinny screens](docs/images/screens.png)

## Downloads

Every push to `main` builds the firmware automatically and publishes it on the
**[Releases page → Spinny firmware (latest build)](https://github.com/Revolution81/Spinny-ADV/releases/tag/latest)**.

| File | Use it with | How |
|---|---|---|
| `Spinny-Cardputer-ADV.bin` | **M5Launcher** | Copy to the SD card → Launcher → SD → Install |
| `Spinny-Cardputer-ADV-merged.bin` | **M5Burner**, the web flasher or esptool | Full image. Write it at address **0x0**. It replaces M5Launcher. |

```
Spinny-ADV/
├─ src/            ← firmware source (PlatformIO, Arduino framework)
├─ platformio.ini
├─ tools/make_bins.py ← writes both .bin files into dist/ after every build
├─ .github/workflows ← builds on GitHub and publishes the release
├─ dock/           ← 3D-printable dock: STL (knob right / knob left) + OpenSCAD source
└─ docs/images/    ← screenshots
```

---

## 1. Hardware

1. Plug the Angle Unit into the Cardputer's **Grove port** (top edge) using its cable.
   The knob signal travels on the white wire to **G1**. No other wiring is needed.
2. Optional: print the dock (section 7).

## 2. Flash the firmware

### With M5Launcher (recommended if you already use it)

1. Download `Spinny-Cardputer-ADV.bin` from the [latest release](https://github.com/Revolution81/Spinny-ADV/releases/tag/latest) and copy it to the Cardputer's SD card. Any folder works.
2. Start Launcher → **SD** → choose the file → **Install**. You can also upload it from your computer with Launcher's **WUI**.
3. Launch it. Your settings and Bluetooth pairing are kept in flash between launches.
4. To get back to Launcher, open **Settings (OPT) → Back to Launcher**.
   This option only shows up when Spinny is running under Launcher.


### With M5Burner

`Spinny-Cardputer-ADV-merged.bin` (from the [latest release](https://github.com/Revolution81/Spinny-ADV/releases/tag/latest)) is a complete flash image that starts at address 0x0.
In M5Burner, use **USER CUSTOM → Publish** to add it as your own firmware, then click **Burn**.
Or use either of the methods below.

### Without Launcher: from your browser, nothing to install

1. Put the Cardputer in download mode: **power switch OFF → hold the G0 button → switch ON → release G0**.
2. Connect it to the PC with a USB-C data cable.
3. In **Chrome or Edge**, open <https://espressif.github.io/esptool-js/>.
4. Click **Connect** and choose the USB/JTAG serial port.
5. Under *Flash Address* enter **0x0** and pick `Spinny-Cardputer-ADV-merged.bin`.
6. Click **Program**. When it finishes, switch the Cardputer off and on again.

### From source (PlatformIO)

Open this repository's folder in VS Code with the PlatformIO extension, then click **Upload**,
or run `pio run -t upload`. A plain `pio run` also writes both .bin files into `dist/`.
The platform and library versions are pinned in `platformio.ini` to the exact ones Spinny was tested with.
NimBLE-Arduino **2.6.0** is needed because 2.3.x doesn't build on Arduino core 4.

## 3. Pair with your PC (one time)

When Spinny starts, it plays a little jingle and shows **"Let's pair!"**.

* **Windows 11:** Settings → Bluetooth & devices → **Add device** → Bluetooth → **Spinny**
* **macOS:** System Settings → Bluetooth → **Spinny** → Connect
* **Linux:** Bluetooth settings → **Spinny** → Pair

You'll get a happy chime and hearts. After that, Spinny reconnects by itself whenever it's switched on.

> Moving the knob on the desktop moves the mouse pointer left and right. That's expected,
> because Spinny really is a mouse.

## 4. Using it

| Key | What it does |
|---|---|
| **Space** or **G0 button** | Fire. By default this is the left mouse button; you can change it. |
| **OPT** (tap) | Open settings |
| **OPT + ; / .** | Sensitivity up / down, live while you play |
| **OPT + , / /** | Previous / next profile |
| **OPT + 1…8** | Jump to profile 1–8 |
| **OPT + i** | Reverse the knob direction |
| **FN** (hold by itself) | *Clutch.* Knob movement isn't sent, so you can re-center the knob. |
| Every other key | Typed on the PC. Enter = Start, 5 = Coin, 1 = 1P Start, Fn+\` = Esc, Fn + number row = F1–F12 |

### Profiles (each one keeps its own settings)

Spinny comes with three:

| # | Name | Acts as | Use it for |
|---|---|---|---|
| 1 | Arcade | Mouse spinner | MAME, and RetroArch's MAME / MAME 2003-Plus / FBNeo cores: Arkanoid, Arkanoid Returns, Tempest… |
| 2 | NES | Mouse spinner | RetroArch NES cores with the Arkanoid (Vaus) controller |
| 3 | Atari | Mouse spinner | Atari 2600 paddle games in RetroArch's Stella core: Kaboom!, Breakout, Warlords… |

**Make your own:** in Settings, **Add profile** copies the profile you're on and asks for a name. Set it up for one game, then switch between profiles with OPT + , / or OPT + 1…8.
**Delete profile** removes the current one after a confirmation. You can keep up to 8, and at least 1 always stays.

Any profile can also act as **arrow keys** for games with no mouse support: Settings → **Acts as → Arrow keys**. Turning the knob then taps ← / →.

**Match paddle to screen** (in Settings, for mouse profiles) sets the sensitivity for you, so you don't have to guess:
1. Start the game so you can see the paddle, then open Settings → **Match paddle to screen** and press **Enter**. Wait for the movement controls to appear. Spinny first sends 8,000 counts toward the starting wall.
2. Hold **/** to walk the paddle right. Tap it for small steps; holding speeds up. **,** moves it back.
3. Press **Enter** when it touches the right wall. Spinny saves the number of counts sent (25–8,000). For a vertical profile, use the top and bottom walls.

Do this once per profile. If Bluetooth drops, reconnect and restart the measurement. Cancel with the backtick key to keep your previous sensitivity. A report already sent can still move the paddle.

### Everything in Settings (OPT)

| Setting | What it does |
|---|---|
| Profile | Which profile is active |
| Acts as | **Mouse spinner** (relative, like a real spinner), **Arrow keys**, or **Gamepad paddle** (absolute stick X; turn on *Gamepad device* first) |
| Sensitivity / Knob range | Mouse counts for one full turn of the knob (25–8000), or how much of the turn covers the stick's full range |
| Match paddle to screen | Sets Sensitivity by walking the paddle from wall to wall (see above) |
| Direction | Normal / reversed |
| Spin axis | Mouse X or Y. Some games want vertical. |
| Smoothing | 0–10. Higher is smoother but adds a little lag. |
| Jitter filter | Ignores tiny knob noise, in mV. Raise it if the paddle shivers. |
| Edge sync | At the knob's end stops, keeps pushing the paddle into the wall, so the knob and paddle line up again by themselves. |
| Fire button | Mouse left/right, Pad A (gamepad mode only), Space, Left Ctrl, Z, X |
| Keys to PC | Turns keyboard pass-through on or off |
| Calibrate knob | Turn fully both ways, then press Enter |
| Rename / Add / Delete / Reset profile | Add copies the current profile. Reset goes back to the preset (custom profiles go back to Arcade's values). |
| Brightness, Sound, Theme (Bubblegum, Mint, Sunset, Night), Screen dim, Sparkles | Look and feel |
| Bluetooth name | Type a new name. Spinny restarts and you pair again. |
| Gamepad device | Adds a gamepad to the Bluetooth device, which you'll need to re-pair after. It's off by default, so RetroArch won't treat Spinny as "Player 1's joypad". |
| Forget PCs / Factory reset | — |
| Back to Launcher | Restarts into M5Launcher. Only shown when Spinny was installed by Launcher. |

![Themes](docs/images/themes.png)

Navigate with **; .** (up/down) and **, /** (change). **Enter** selects and **\`** goes back. Settings are saved when you leave the menu.

---

## 5. Emulator setup

### Arcade: MAME, or RetroArch's MAME / FBNeo cores

Use the **Arcade** profile, then run **Match paddle to screen** once.

**Standalone MAME**
1. Turn on mouse input: in `mame.ini` set `mouse 1`, or set `dial_device mouse` to use the mouse only for dial games.
   Leave `multimouse` at `0`, so MAME treats Spinny and your PC mouse as one mouse.
2. 5 = coin, 1 = start, Space/G0 = fire.

**RetroArch (MAME, MAME 2003-Plus, FBNeo)**

If the paddle doesn't move, or sits stuck against a wall, RetroArch is almost always reading your PC's own mouse instead of Spinny:
1. **Settings → Input → Port 1 Controls → Mouse Index:** set it to the **same number** that works for Port 2 in the NES setup.
   Arcade games read Port 1, while NES Arkanoid reads Port 2, which is why one can work and the other not.
   You can also set **Settings → Drivers → Input** to **dinput** on Windows, which merges all mice into index 0.
2. **Quick Menu → Core Options:** make sure mouse input is on. For MAME 2003-Plus, set *Mouse Device* to **mouse**.
3. In windowed mode, press **F11** (Fn + number row) so RetroArch captures the mouse.
4. **Quick Menu → Controls → Save Core Remap** keeps the setting for next time.

### NES Arkanoid in RetroArch (FCEUmm, Mesen or Nestopia)

1. Use the **NES** profile.
2. Load *Arkanoid (USA)*. **Quick Menu → Controls → Port 2 Device Type → Arkanoid.**
   *Auto* usually picks it. On the NES, the Vaus paddle plugs into controller port 2.
3. Set the **Port 2 Mouse Index** to Spinny if needed.
4. Enter = Start, Space/G0 = fire. Run **Match paddle to screen** once.

### Atari 2600 paddles in RetroArch (Stella core)

1. Use the **Atari** profile and the **Stella** core. The older Stella 2014 core doesn't take a mouse for paddles.
2. **Quick Menu → Core Options → Paddle mouse sensitivity:** raise it, for example to 20.
3. Run **Match paddle to screen**. In Kaboom! the "paddle" is the bucket row: walk it from wall to wall.
4. Space/G0 = fire.

If you prefer an absolute paddle, where the knob's position is the paddle's position: turn on
**Settings → Gamepad device**, pair again, and set the profile's **Acts as** to **Gamepad paddle**.
The knob then drives the left stick's X axis, with fire on pad button A.

---

## 6. Troubleshooting

| Problem | Fix |
|---|---|
| "Spinny" doesn't appear on Windows | Settings → Bluetooth & devices → Devices → **Bluetooth devices discovery → Advanced**. Make sure the pairing card on Spinny says **Visible**. If it doesn't, restart Spinny. |
| Spinny says "Plug in the knob!" | Reseat the Grove cable at both ends. Use the Grove port, not the 14-pin EXT header. |
| Paddle shivers when the knob is still | Raise *Jitter filter* (e.g. 10–14 mV) or *Smoothing* |
| Paddle drifts out of line with the knob | Keep *Edge sync* on, or hold **FN**, re-center the knob, and let go |
| Wrong direction | OPT + i |
| Paddle too fast or slow | OPT + ; / . (Sensitivity), or adjust sensitivity in the emulator |
| Connected, but nothing moves after the PC or Spinny restarts | Fixed in v1.5. If it still happens, Spinny's pairing screen says *"Stuck? Remove + re-pair on PC"*. Remove "Spinny" from the PC's Bluetooth list and pair again. |
| Won't reconnect after renaming or changing *Gamepad device* | Remove "Spinny" from the PC's Bluetooth list, then add it again |
| Movement skips a little | Fixed in v1.5. If you still see it, raise *Smoothing* by 1–2. |
| RetroArch: your real gamepad stopped being Player 1 | Turn *Gamepad device* off, or set Port 1's *Device Index* back to your gamepad |

---

## 7. The dock

![Spinny dock](docs/images/dock.png)

* `spinner_dock_right.stl` puts the knob on the right. `spinner_dock_left.stl` puts it on the left.
  Each is 148 × 81 × 34 mm.
* The Cardputer sits in four corner grips, tilted 14° toward you. The grips are at the corners only,
  so the edges stay open for the ports, power switch, G0 button and the Grove cable.
  The hole in the floor lets you push the Cardputer out from underneath.
* The Angle Unit drops into the raised pod. Its Grove plug faces backward into a slot,
  and its cable runs along the channel behind the tray to the Cardputer's Grove port.
  Finger notches on each side let you lift the unit out. A dab of double-sided tape keeps it from lifting.
* There are recesses for 10 mm stick-on rubber feet.
* **Print:** flat side down, no supports, 0.2 mm layers, 3 walls, 15–20 % infill, PLA or PETG.
* **Customize:** open `spinner_dock.scad` in OpenSCAD and go to **Window → Customizer**. You can change the
  tilt, clearances, which side the knob is on, the depth of the pod, which end the plug is on, and the engraved label.

> The dock is built from M5Stack's published sizes: Cardputer ADV 84 × 54 × 19.6 mm and
> Angle Unit 32 × 24 mm. Before a long print, it's worth doing a quick test with
> the `cp_clear`/`au_clear` values for your printer.

---

## Regression checks

Run `sh tests/check.sh` on Linux with g++ and the address and undefined behavior sanitizers.
The checks simulate BLE report acceptance and flash storage. The build workflow runs them before building firmware.
See [the hardware checklist](docs/verification.md) for the remaining device tests.

## Built with

[M5Cardputer](https://github.com/m5stack/M5Cardputer), [M5Unified](https://github.com/m5stack/M5Unified),
[M5GFX](https://github.com/m5stack/M5GFX) and [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino),
on the [pioarduino](https://github.com/pioarduino/platform-espressif32) ESP32 platform.

## License

MIT. See [LICENSE](LICENSE). The dock model is covered by the same license.
