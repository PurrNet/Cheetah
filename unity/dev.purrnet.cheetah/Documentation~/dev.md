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

Pick it in **Edit > Project Settings > PurrNet Cheetah > Debugging > Console key**. It's saved for the whole project, and
development builds use it too. With **None**, no key opens the console.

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

```csharp
public class Gun : SimulatedIdentity
{
    public int ammo = 6;

    // The server of a normal build doesn't know this command. In a development one, only the gun's owner may send it
    [Dev, Command, WithOwnership]
    public void GiveAmmo(int amount) => ammo += amount;

    [Dev, View]
    void DrawAmmo() => Debug.DrawRay(transform.position, Vector3.up * ammo, Color.yellow);
}
```

Type `GiveAmmo 5*6` to give yourself 30 rounds. To put that on a key, enter `bind F6 GiveAmmo 30`.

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

```csharp
public class CameraTools : MonoBehaviour
{
    [Dev, Command, Local]
    void SetFov(float degrees) => Camera.main.fieldOfView = degrees;
}
```

Attach `CameraTools` to one active object and tag your camera **MainCamera**. Try `SetFov 30*2` or
`bind F7 SetFov 75`. A static method works without a scene object.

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

Play in the editor or make a [development build](#which-builds-have-dev-code). A normal player leaves out the console and
the simulated dev commands.

On Unity 7, the console also needs the built-in **UIElements Controls** module
(`com.unity.modules.uielementscontrols`). Without it, Cheetah still compiles, but there is no console
and Cheetah adds no buttons to the main toolbar.

Run the server and players with the same dev setting when the game has simulated dev commands.
A development dedicated server also accepts `help`, `calc`, `matches`, `network`, `inspect <match>` and `hash <match>`
on standard input. These only read the matches. Send player commands from a connected game.

## Debug views and scripts

You can also mark a whole test script `[Dev]`. This menu uses the same command as the console.

```csharp
// A whole script: your own debug menu
[Dev]
public class CheatMenu : MonoBehaviour
{
    public Gun gun;

    void OnGUI()
    {
        if (GUILayout.Button("Give ammo")) gun.GiveAmmo(30);
    }
}
```

`[Dev]` goes on a method, a class, a struct or an enum. Fields can't have it: put a development-only field in a `[Dev]`
script on the same object.

## Which builds have dev code

| Where | Has `[Dev]` code |
|---|---|
| Play in the editor | Yes |
| A development build of the player | Yes |
| A player without it | No |
| A dedicated server built for **Editor Play and Development Builds** | Yes |
| A dedicated server built for **Built players (release)** | No |

**Once your game has simulated `[Dev]` code, the editor can't join a normal build**, because they no longer run the same
game. The player that can't join is told so. To test against the editor, make a development build. A game with no
simulated `[Dev]` code isn't affected.

**To make a development build:**

- **Unity 6**: tick **Development Build** in **File > Build Profiles**.
- **Unity 7**: set **Managed Code Variant** to **Debug** in **Project Settings > Player**. The
  **Development Build** box no longer changes your C# there, so Cheetah doesn't go by it. Set it back to **Release**
  before you ship.

## Using it from other code

Code that every build has can't use `[Dev]` code. You get an error in the editor (`PCS0599`), not a broken build later:

```
`GiveAmmo` is [Dev], so `OnGUI` can't use it: a release build doesn't have it. Mark `OnGUI` [Dev] too, or put the line in `#if DEBUG`.
```

Mark the code that uses it `[Dev]` too. In plain C# you can also use `#if DEBUG`, which the editor and development
builds have:

```csharp
#if DEBUG
        gun.GiveAmmo(30);
#endif
```

Don't connect a UnityEvent that simulated code raises to a `[Dev]` method: it's the same error.

## What stays in a normal build

- An object with a `[Dev]` script on it stays in the scene, with its other components. The script does nothing.
- The **names** of `[Dev]` classes and methods stay in your C# files, and so do their fields and the values you gave
  them. Their code and the text inside it are gone. Don't put a secret in a `[Dev]` field.
