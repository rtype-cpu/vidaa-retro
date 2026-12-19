# Which TVs has this run on?

One, so far. If you try it on another, a report is the most useful thing you can give back, whether it
worked or not.

## How to send a report

**Open an issue with the "TV compatibility report" form** (Issues, New issue). It asks for the model,
the firmware, how the TV is rooted, the check script's output and how far you got, and it labels the
issue `tv-report`. A report is not a bug report: "it does not run on my model" is exactly what this
form is for, and so is "everything works".

What happens to it: the model is added to the table below with a link to your issue, so the next
person with that TV finds it. The issue stays open while someone is working on that model and is
closed once the table says what there is to say. If your TV worked, you can also add the row yourself
in a pull request.

Something that goes wrong on a TV where the checks passed is a bug: use the "Something does not
work" form for that.

## The table

| Model | Firmware | Chip, as the TV reports it | GPU | Home screen | Checks | Programs | Tiles | Report |
|---|---|---|---|---|---|---|---|---|
| Hisense 100U7SAU (100U7 series) | V02.09.50U.Q0311 | MediaTek MT5896 (packages `mtk9655`), 4 x Cortex-A73 | Mali-G57, OpenGL ES 3.2 | alvidaa's native Home (Lane 3); Doom and GZDoom also on its native launcher (Lane 4) | all ok | all six run | yes | the project's own test TV |

## What a report should hold

1. The TV's model and firmware version (Settings, About).
2. Which alvidaa lane the TV is on, or how else it was rooted.
3. The output of `sh tvcheck.sh` (see `tvcheck/`). It only reads, and shows nothing on the TV.
4. If you went further: the file `tvbench-report.txt` that the benchmark writes.
5. What you installed and what happened.

The script's output and the report file hold no network addresses or serial numbers. Read them before
posting all the same.

## Adding support for another TV

Pull requests that make this run on another model or firmware are welcome. The table below says
where the work is likely to be; the report file from `tvbench` is where it starts. See "Contributing"
on the main page for what a pull request should hold.

## What decides whether a TV can run these programs

In rough order of how hard each is to get past:

| What | The test TV | If yours differs |
|---|---|---|
| The kind of programs the system runs | 32-bit ARM, hard float, glibc 2.31 | The ready-built programs cannot start; everything needs rebuilding |
| The screen | DirectFB 1.4, with the maker's changes | The screen code needs rewriting for that TV |
| The GPU driver | ARM Mali (`libmali.so`) with its DirectFB window system | The screen code needs adapting; until then nothing can be drawn |
| Firmware details | One private word in DirectFB's surface record, the layer's behaviour | Some drawing paths refuse; others may misbehave. This is where care is needed |
| Sound | ALSA with a shared output called `tvavs` | A small change, or silence |
| The processor | 4 x Cortex-A73 at 1.8 GHz | Slower chips run the lighter systems only |
| The Home screen and root set-up | alvidaa's native Home; JavaScript start-up services | The programs may flicker over a busy Home screen; tiles may not be possible |
