<!-- Written by the framework's docs tool from its shared page run-without-unity.md: edit that page and write it again, not this file. -->

# Running the match without Unity

`purr run` plays your game's match from a command line, with no Unity editor. It presses the keys you list, prints any
value in the match, plays several players over a bad network, and measures how long your code takes. A second run
of a small game takes under a second, so it suits quick checks, scripts and AI agents.

```
purr run Assets --assets Assets --script keys.txt
```

It plays the simulated part of the game: your simulated classes, scenes, prefabs and physics. It doesn't run
`[View]` methods, `[On, Local]` handlers, plain `MonoBehaviour`s, UI, sound or rendering. Use a
[PlayMode test](testing.md) for those.

## Before you start

**1. Let Unity compile the project once.** `purr` plays what Unity's last compile made of your C#. After you change a
script, let the open editor compile it. With the editor closed, run this from the project's folder:

```
Unity -batchmode -nographics -quit -projectPath . -executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch
```

`Unity` is the editor's program, for example `C:\Program Files\Unity\Hub\Editor\<version>\Editor\Unity.exe`. The
command ends with 1 and prints the errors if the game has any. Unity can't open a project twice, so it fails while the
editor has the project open.

If a script is newer than the last compile, `purr run` warns you and plays the older code:

```
purr: warning: Assets/Scripts/Player.cs was saved after Unity last compiled this project, so this may play the C# from before.
```

You don't need Unity between runs that change only the keys, the players or the network.

**2. Find `purr`.** The package downloads it the first time the editor builds the game, to a folder named after its
version:

| System | Folder |
|---|---|
| Windows | `%LOCALAPPDATA%\PurrNet\Cheetah\purr\<version>-<hash>\bin\purr.exe` |
| macOS, Linux | `~/.local/share/PurrNet/Cheetah/purr/<version>-<hash>/bin/purr` |

Use the folder whose version is the `version` in the package's `package.json`. If Project Settings > PurrNet Cheetah
names another `purr`, use that one. Don't rely on a `purr` found on `PATH`: it can be another version.

**3. Run from the project's folder**, the one with `Assets` in it. The match starts in the first scene of the build's
scene list. `purr` keeps its build in `Assets/.purr`, which Unity ignores. Add `.purr/` to your `.gitignore`.

## Press keys and read the match

A script is a text file with one event a line: the frame it happens at, then what happens. Frames count from 1, there
are 60 in a second, and lines are in the order of their frames. This one plays the package's **Arena** sample:

```
# keys.txt: walk right for a second, then shoot
60 key d down
90 get Transform.localPosition
120 key d up
130 key space
140 get Player.cooldown
140 get Projectile
200 quit
```

```
purr run Assets --assets Assets --script keys.txt
```

```
purr: get {"frame":90,"tick":88,"type":"Transform","entity":"1/274789280388827649","value":{"localPosition":[-3.900003,1.0799999,-7]}}
purr: get {"frame":140,"tick":138,"type":"Arena.Player","entity":"1/274789280388827649","value":{"cooldown":0.13333333}}
purr: get {"frame":140,"tick":138,"type":"Arena.Projectile","entity":"128/2134631134358886052","value":{"speed":14,"radius":0.2,"lifetime":2,"age":0.16666667,"direction":[1,0,0],"shooter":"1/274789280388827649"}}
```

The same script gives the same values every time, on every machine. The answers go to standard output. Build progress,
warnings and errors go to standard error.

| Line | What it does |
|---|---|
| `60 key d down`, `120 key d up` | Holds a key and lets it go. `130 key space` taps it |
| `210 mouse 640 360` | Puts the mouse there, in pixels from the top left. The screen is 960 by 540, or `--size <width> <height>` |
| `211 button left down` | A mouse button: `left`, `right`, `middle`, `back`, `forward`. With no `down` or `up`, a click |
| `220 move 40 -8` | Moves the mouse by that much, y down |
| `230 scroll 0 -1` | Turns the wheel |
| `260 text hello` | Types characters |
| `300 touch 1 down 100 200` | A finger by number: `down`, `move`, `up` |
| `330 pad buttonSouth down` | A gamepad's button. Also `pad leftStick 0.5 1` and `pad rightTrigger 1` |
| `140 get Player.health` | Prints values from the match |
| `400 checkpoint save boss` | Saves the match in `Assets/checkpoints`. `checkpoint load boss` goes back to it, a few frames later |
| `500 quit` | Ends the run |

Key names are Input System names: `a`, `space`, `enter`, `leftShift`, `upArrow`. A wrong name is an error that says
the right ones. End every run with `quit` or `--frames <n>`.

## Ask for values

| Ask | What it prints |
|---|---|
| `get Player.health` | That field of every `Player` in the match |
| `get Player` | Every field of every `Player` |
| `get Transform.localPosition.x` | One part of a value |
| `get Time` | The match's clock |

Each object is one line: `purr: get ` and then JSON.

| Key | Meaning |
|---|---|
| `frame`, `tick` | When it was read, after that frame ran |
| `player` | With `--players`, whose machine it was read on |
| `type` | The class, with its namespace. Ask by the short name unless two classes share it |
| `entity` | The object. The same `entity` in two lines is the same object |
| `value` | The fields, by name |

- **No object now** is one line with `"count":0`: `{"frame":2,"tick":0,"type":"Arena.Player","count":0}`. The first
  frames of a run come before the scene's objects spawn, so ask from about frame 10.
- **Each component is asked on its own.** For a player's position, `get Transform.localPosition` and match its `entity` to
  the `Player`'s.
- **An inherited field belongs to the class that declares it.** With `class Harvester : Unit`, ask
  `get Unit.health`.
- **Values** are JSON: a vector or a list is an array, an enum is its name, a reference is the other object's
  `entity` or `null`, and a `PlayerID` is its number, from 0.
- **A wrong name ends a script's run** with exit code 2, and the message lists the fields or the classes there are.

`Debug.Log` in simulated code prints too. With several players a line can print more than once, as each machine
predicts a tick and runs it again when it learns the others' input. `get` reads the match only once the frame is done.

`get` needs a development build, which `purr run` makes by default. `--no-dev` and `--distribution` leave it out.

## Decide as you go

`--interactive` keeps the game waiting between commands, so a program can look at the match before it chooses the next
key. Write commands to its standard input:

```
purr run Assets --assets Assets --interactive replay.txt
```

| You send | It answers |
|---|---|
| | `purr: interactive ready 1`, once the game started |
| `step 59` | `purr: interactive ready 60`, after 59 more frames |
| `62 key d down` | `purr: interactive ok 60`: queued for frame 62 |
| `get Player.cooldown` | The `purr: get` lines, then `purr: interactive ok 60` |
| `clear` | Drops what is queued |
| `quit` | Ends the run |

Input needs a frame later than the current one. A mistake answers `purr: interactive error` with the reason, and the
game goes on. The keys it ran are saved in `replay.txt`, which `--script replay.txt` plays again.

## Several players on a bad network

```
purr run Assets --assets Assets --script two.txt --players 2 --latency 80 --jitter 20 --loss 2
```

`purr` starts one game per player and joins them to one match. Name the player after the frame. With none named, a line
is player 1's:

```
60 player 1 key d down
60 player 2 key a down
120 player 1 key d up
120 player 2 key a up
180 player 1 get Player.score
180 player 2 get Player.score
200 quit
```

`--latency` and `--jitter` are milliseconds each way and `--loss` is a percent. `--latency 2:150` changes only player
2's. `300 player 2 drop` cuts a player's connection and `360 player 2 rejoin` brings it back. `leave` leaves the match.

`player 1` in a script is `PlayerID` 0. A joined player runs ahead of the host to hide the delay, so at one frame the
players' `tick`s differ. Let the players stop moving before you compare their values.

## Measure and replay

```
purr run Assets --assets Assets --script keys.txt --release --profile profile.json
```

`profile.json` has the time of a frame (`cpu_work`, with `mean_ms` and `p95_ms`) and of each of your methods
(`systems`, with `mean_call_ms`). Measure with `--release`. `--profile-warmup 60` leaves out the first 60 frames.

```
purr run Assets --assets Assets --script keys.txt --record-match before.recording
purr run Assets --assets Assets --replay-match before.recording
```

The second command plays the recorded match again and checks every tick. It prints `SAME` and ends with 0, or the first
tick that differs and ends with 1. Record before a change that shouldn't alter the game, then replay after it.

## Exit codes

| Code | Meaning |
|---|---|
| 0 | The run ended as asked |
| 1 | The build failed, a file couldn't be written, or a replay differs |
| 2 | A wrong option, a wrong script line, or a `get` of something that doesn't exist |

`purr help run` lists every option, and `purr help run --script` explains one.

## For an AI agent

Copy this into your project's `AGENTS.md` or `CLAUDE.md`, with your own path to `purr`:

```
## Checking gameplay without the Unity editor
- Run from the project's folder: <path to purr> run Assets --assets Assets --script check.txt
- check.txt has one event a line, frames in order, 60 a second, and must end with quit:
    60 key d down
    120 key d up
    130 get Player
    130 get Transform.localPosition
    140 quit
- Each answer is a stdout line: "purr: get " and JSON. Match objects by "entity".
- "count":0 means no such object at that frame. Exit code 2 means a wrong name or line: read stderr, which lists the right ones.
- After editing C#, compile first, or the old code plays (it warns):
    Unity -batchmode -nographics -quit -projectPath . -executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch
  If the project is open in an editor, ask me to focus that window so it compiles.
- Test multiplayer with: --players 2 --latency 80 --loss 2, and lines like "60 player 2 key a down".
- Only simulated code runs. [View] methods, UI and plain MonoBehaviours need a PlayMode test.
- Full guide: run-without-unity.md in the Documentation~ folder of the dev.purrnet.cheetah package.
```
