# Controllers and button layouts

What the test TV's controller sends, the button layout of each system, the shortcuts, and how the TV's
remote is handled.

## The controller: 8BitDo M30 2.4G with its USB receiver

It works with no set-up. The M30 2.4G has no Bluetooth; it links only to its own receiver (the one
sold for the Genesis / Mega Drive Mini).

- Plugged into a TV USB port, the receiver appears as `6B controller`, USB ID `0ca3:0024`: the identity
  of Sega's six-button Mega Drive Mini pad.
- Driver: the TV's built-in generic USB controller driver (`hid-generic`).
- Devices: `/dev/input/js0` and an event device. Find the event device by name; its number changes.
- A solid blue light on the controller means it is linked to the receiver.

### What each control sends

| Control | Linux input code |
|---|---|
| Up / Down | axis 1 (`ABS_Y`): 0 / 255, centre 127 |
| Left / Right | axis 0 (`ABS_X`): 0 / 255, centre 127 |
| A | button `0x122` |
| B | button `0x121` |
| C | button `0x125` |
| X | button `0x123` |
| Y | button `0x120` |
| Z | button `0x124` |
| Left shoulder | button `0x126` |
| Right shoulder | button `0x127` |
| Select (marked Mode on the M30) | button `0x128` |
| Start | button `0x129` |

These are plain numbered joystick buttons (`0x120` to `0x129`), not the named gamepad buttons (`0x130`
and up) that most pads send, so a program has to map them by number. The direction pad is two axes, not
buttons or a hat.

Of the M30's three small buttons, through this receiver the left one sends nothing and the middle and
right both send the same code as its Mode button, so there is no spare button.

### Other controllers

The TV's kernel also has the Xbox 360, Sony and Nintendo controller drivers built in, and Bluetooth
input. None has been tried. Another pad will be found by the programs if it reports as a gamepad, but
its buttons may land in the wrong places.

**Use the controller setup program for that**: [padsetup/](padsetup/README.md), installed with the rest
and started from its "Controller setup" tile. It asks you to press, on your controller, what you want
for each control of the six-button pad the layouts below are written for, and the games then use that.

## Button layouts

**Select** is the shortcut key in every program: held with another button it does something to the
program. It is the button most pads mark Select; the M30 marks it Mode, and the source code and the
saved layout file call it `MODE`. The game itself never sees it, except on PlayStation, where it is
also the console's Select. On the NES and Super Nintendo the console's own Select is on Z (see below).

| M30 | NES | Super Nintendo | PlayStation | Dreamcast | Naomi arcade | Doom and GZDoom |
|---|---|---|---|---|---|---|
| A | B | Y | Square | A | Button 4 (light kick) | Fire |
| B | A | B | Cross | B | Button 5 (strong kick) | Use |
| C | A (again) | A | Circle | Right trigger | Button 6 (assist B) | Run |
| X | Turbo B | L | L2 | X | Button 1 (light punch) | Previous weapon |
| Y | Turbo A | X | Triangle | Y | Button 2 (strong punch) | Next weapon |
| Z | The console's Select | The console's Select | R2 | Left trigger | Button 3 (assist A) | Map |
| Left shoulder | | L | L1 | Left trigger | | Strafe left |
| Right shoulder | | R | R1 | Right trigger | | Strafe right |
| Start | Start | Start | Start | Start | Start | Menu |
| Select | | | Select | | | |

The arcade button names are Marvel vs. Capcom 2's. Arcade games are set to free play by the emulator's
default, so no coin button is mapped.

### Shortcuts

| Shortcut | Does | Where |
|---|---|---|
| Select + Start | Leaves the game: back to the game list, or out of the program | Everywhere |
| Select + Start, in a game list | Quits the program | NES, SNES, PlayStation, Dreamcast/Naomi |
| Select + Y | Screen filter: off, scanlines, CRT, CRT with a slot mask | NES, SNES, PlayStation |
| Select + left / right shoulder | Save a state / load it | NES, SNES |
| Select + X, Z, C, A, B | NES picture options: cable look, colours, frame blending, edges, reset | NES; see `nes-native/README.md` |

In a game list: up and down move one game, left and right a page, the shoulder buttons jump to the
previous or next letter (NES and SNES). B, C or Start plays in the NES and SNES lists; A, B or Start
in the PlayStation and Dreamcast lists.

**Why the console's Select is on Z for the Nintendo systems.** If the pad's Select were the console's
Select as well, leaving a game would send Select and Start to the game, which in Super Mario World
leaves the level. So the pad's Select is a shortcut key only, a press of Start while it is held is
swallowed, and the console's Select is on Z.

## On the Home screen

The TV itself moves around Home with the controller's direction pad, but gives the buttons no
meaning. With the Home-screen tiles installed, the launcher service fills that in: **A is OK and B
is Back** whenever no program started from a tile is running. If the controller setup program has
saved a layout, its A and B are used. An empty file `/APPS/launcher/no-pad-keys` on the TV turns
this off. It is made for alvidaa's Home; in the TV's other apps a button may also act by itself,
which was not checked. See `vidaa-app-launcher/README.md`.

## The TV's remote

- **GZDoom, the benchmark and other SDL programs** take the remote for themselves while they run,
  whether it arrives over Bluetooth or through the TV's infrared receiver, so the TV does not also act
  on each press. Arrows, OK and Back reach the program as keyboard keys. Pressing Back five times
  within 3 seconds always closes the program, even one that has stopped answering.
- **The emulators** are made for a game controller. They read the remote only when it is connected
  over Bluetooth (a device with "Hisense" in its name); through infrared it is left to the TV.
- A held button on the infrared remote arrives as one short press, so nothing here depends on holding
  a remote button.

Codes seen from the test TV's infrared receiver (`MTK Smart TV IR Receiver`): OK 28, Back 158, Exit 174.
