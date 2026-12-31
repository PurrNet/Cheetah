<!-- Written by the framework's docs tool from its shared page dev.md: edit that page and write it again, not this file. -->

# Cheats and developer tools

Press the **backquote** key (the one with **~** on a US keyboard) while playing a development build. Type
`help` and press **Enter** to see the commands in this game. The match keeps running while you type.
| Key | Action |
|---|---|
| **Tab** / **Shift+Tab** | Cycle forward or back through matches at the caret. Later arguments stay in place. |
| **Up** / **Down** | Browse successful commands. Go past the newest one to recover your draft. |
| **Enter** | Run the line. An error leaves it in the field so you can correct it. |
| **Ctrl+L** | Clear the output and keep the history. |
| **Esc** | Return to the game. |

## Open it with another key

Name it as the page loads the game, as [`KeyboardEvent.code`](https://developer.mozilla.org/docs/Web/API/KeyboardEvent/code)
does. With `null`, no key opens the console.

```ts
const sim = await Simulation.load(game, { consoleKey: "F10" });
```

A function key, **Insert**, **Page Up** or **Page Down** also closes the console, like backquote. Any other key only opens
it, since you may need that key while you type. Close it with **Esc** then.

The key that opens the console can't have a [shortcut](#save-a-shortcut).

## Look around

| Type | What you get |
|---|---|
| `help inspect` | How to call one command |
| `calc (10 + 5) * 2` | A live preview of the result, `30` |
| `entities` | The current rows, stable IDs, components and which entities you own |
| `inspect 0` | The fields of the entity in row 0. You can also use its `@` ID. |
| `network` | Your player number, ping, verified and predicted ticks, and resync count |
| `hash` | The current tick and world hash |

## Add a command

Mark a [command](commands.md) for development and it appears in `help` automatically. This one gives the
owner of a gun more ammo.

```ts
import { command, dev, Simulated, withOwnership, type i32 } from "@purrnet/cheetah";

export class Gun extends Simulated {
    ammo: i32 = 6;

    @dev @command @withOwnership giveAmmo(amount: i32) {
        this.ammo += amount;
    }
}
```

Type `giveAmmo 5*6` to give yourself 30 rounds. To put that on a key, enter `bind F6 giveAmmo 30`.

If you own two guns, press **Space** after the amount, then **Tab** to cycle through their `@` IDs.
Press **Enter** when the right one is in the field. A row number can change as entities come and go.
The ID stays with that gun.
If two commands share a name, use the full name printed by `help`.

Supply each argument in order. Quote text with spaces (`"red team"`), use `true` or `false` for a boolean,
a member name for an enum, and commas for a vector (`1,2,3`). The game supplies the sender. The command
goes through the same ownership checks and runs on a match tick just like a command sent by a button.

## Run a command on this machine

Use **Dev + Command + Local** for a camera, HUD or other tool that only affects this player. The console
calls the method immediately. It needs no sender, ownership or entity ID. It sends nothing to the server
and replay never calls it. Keep changes to gameplay in a match command.

```ts
import { command, dev, local } from "@purrnet/cheetah";
import type { PerspectiveCamera } from "three";

export class CameraTools {
    constructor(private camera: PerspectiveCamera) {}

    @dev @command @local setFov(degrees: number) {
        this.camera.fov = degrees;
        this.camera.updateProjectionMatrix();
    }
}
```

Create and keep one `new CameraTools(camera)` on the page. Try `setFov 30*2` or `bind F7 setFov 75`.
A static method works without an instance.

Look for `[local]` in `help`. Instance commands need one live receiver. If several objects share the
same command, put it on a single controller that chooses the object.

A method can return a string to show a reply in the console.

## Enter values and expressions

The hint below the field shows the current argument's name and type. **Tab** offers matching enum values
and booleans.

Numbers and individual vector components accept `+`, `-`, `*`, `/` and parentheses.
Group expressions containing spaces in parentheses, as in `(10 + 5)`. An integer argument needs a whole
result. A failed calculation sends nothing.

## Save a shortcut

Close the console and press **F6** to run the saved line. Assign any key from **F1** through **F12**.
Some keys may already be taken by the editor, browser or operating system. Choose another if the game
doesn't receive it.

- `binds` lists your shortcuts.
- `bind F6 network` replaces the previous F6 shortcut and shows connection details when pressed.
- `unbind F6` removes it.

Shortcuts are saved locally for this game and survive a restart. They run only on a keypress. Match commands still
check ownership. A saved `@` ID may no longer exist in a new match. Omit the ID if you want to use whichever
single gun you own at the time.

Command history lasts for this play session.

## Which builds have the console

Vite's dev server enables the console. By default, `vite build` creates a distribution build that
omits the console and simulated `@dev` commands. To [test a built page](testing.md#2-build-and-serve-it)
with those commands, set `mode: "debug"` in the Cheetah plugin options for that build.

Run the server and players with the same dev setting when the game has simulated dev commands.
A development dedicated server also accepts `help`, `calc`, `matches`, `network`, `inspect <match>` and `hash <match>`
on standard input. These only read the matches. Send player commands from a connected game.
