# Controller setup

`padsetup` teaches the programs here a game controller they do not know.

Every button layout in this project was written for one pad, the 8BitDo M30, and for what that pad
happens to send. Another controller may be found but have its buttons in the wrong places, or not be
recognised at all. This program fixes that without anyone editing a table: it shows a six-button pad on
the TV, asks you to press on *your* controller the control you want for each of its buttons, and saves
your answers.

## Using it

Start it from its Home tile ("Controller setup"), or over SSH:

```sh
pid=$(grep -l "^SystemUI" /proc/[0-9]*/comm | head -1 | sed 's#/proc/##; s#/comm##')
export LD_LIBRARY_PATH=$(sed 's/\x00/\n/g' /proc/$pid/environ | grep '^LD_LIBRARY_PATH=' | sed 's/^[^=]*=//')
/APPS/vidaa-retro/padsetup
```

1. **Press any button on the controller you want to set up.** That picks the controller, if more than
   one is plugged in.
2. **For each control it lights up, press what you want for it**: the four directions, then A B C,
   X Y Z, the two shoulders, Start, and Select. A stick or a trigger can be used as well as a button.
3. **To leave a control out, do not press anything for 8 seconds.** A pad with fewer buttons simply
   leaves some out.
4. It saves, shows what was set in green, and ends at a press of any button.

The games use the layout from their next start.

- **Back on the TV's remote** leaves at any point without saving.
- **OK on the remote, at the first screen,** removes a saved layout, so the built-in layouts are used
  again.
- As with every program here that takes the remote, pressing Back five times quickly always closes it.

## What the controls mean

The pad on screen is the M30's, because that is what each system's layout is written in terms of.
[CONTROLLERS.md](../CONTROLLERS.md) has the table of what A, B, C, X, Y, Z and the rest do in each
system. Two are worth choosing with care:

- **Select** is the shortcut button (the M30 marks it Mode, and the saved file calls it `MODE`).
  Select + Start leaves a game, and Select with other buttons changes
  filters and saves states. Give it a button you will not press by accident: Select, Share or Home.
- **Start** pauses, and with Select leaves.

## What it saves

One small text file, `/APPS/vidaa-retro/pad.txt`:

```
name=6B controller
UP=a1-
DOWN=a1+
LEFT=a0-
RIGHT=a0+
A=k290
B=k289
...
```

`name` is the controller's name as the TV reports it. `k290` is a button by its Linux input code;
`a1-` is axis 1 pushed towards its low end. The layout applies to the controller of that name only:
any other controller keeps the built-in layout. There is one saved layout at a time; the one before is
kept as `pad.txt.before`.

Who reads it:

- the emulators and Doom, through the shared host (`native-host/host.c`): what the named controller
  sends is turned into the M30's codes before each system's layout is applied;
- GZDoom, through sdl2-vidaa's pad-as-keys option, in the same way.

`padsetup show` prints the saved layout and the controllers found, without touching the screen.
`padsetup remove` deletes the saved layout.

## Tested, and not

Only with the 8BitDo M30, the one controller there was to test with: taught to itself from the Home
tile, with the game lists, GZDoom and A and B on the Home screen all behaving on the saved layout.
**No other controller has been tried**, so nothing is proven about a pad that sends different codes,
sticks or triggers. If you use it with one, the output of `padsetup show`, and whether the games then
behaved, would be worth reporting.

One case to watch: the very first use after the TV has been restarted, before the pad has been
touched. The TV reports a pad's direction axes at 0 until they first move; the program allows for
that, but that exact case has not been tried on the TV.

## Building

```sh
python build_padsetup.py <sdl2-vidaa folder> <zig executable>
```

It is an SDL2 program on [sdl2-vidaa](https://github.com/rtype-cpu/sdl2-vidaa) for the picture, and
reads the controller directly from its Linux input device, because what has to be saved is exactly
what the device sends.
