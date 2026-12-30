---
title: Cheats and developer tools
features: [dev-console]
---

:::unity godot godot-csharp web
Press the **backquote** key (the one with **~** on a US keyboard) while playing a development build. Type
`help` and press **Enter** to see the commands in this game. The match keeps running while you type.
| Key | Action |
|---|---|
| **Tab** / **Shift+Tab** | Cycle forward or back through matches at the caret. Later arguments stay in place. |
| **Up** / **Down** | Browse successful commands. Go past the newest one to recover your draft. |
| **Enter** | Run the line. An error leaves it in the field so you can correct it. |
| **Ctrl+L** | Clear the output and keep the history. |
| **Esc** | Return to the game. |
:::

:::unreal
The match's commands are in Unreal's own console, under `cheetah`. Press the **backquote** key (the one with **~** on a US
keyboard) in Play. Type `cheetah help` and press **Enter** to see the commands in this game. The match keeps running while you
type.

Unreal lists each command as you type `cheetah.`, with its arguments. **Tab** completes its name, and **Up** brings back the
lines you ran before.
:::

## Open it with another key

:::unity
Pick it in **Edit > Project Settings > PurrNet Cheetah > Debugging > Console key**. It's saved for the whole project, and
development builds use it too. With **None**, no key opens the console.
:::
:::godot godot-csharp
Pick it in **Project Settings > Cheetah > Debug > Console Key**. Debug exports use it too. With **None**, no key opens the
console.
:::
:::web
Name it as the page loads the game, as [`KeyboardEvent.code`](https://developer.mozilla.org/docs/Web/API/KeyboardEvent/code)
does. With `null`, no key opens the console.

```ts web fragment
const sim = await Simulation.load(game, { consoleKey: "F10" });
```
:::

:::unity godot godot-csharp web
A function key, **Insert**, **Page Up** or **Page Down** also closes the console, like backquote. Any other key only opens
it, since you may need that key while you type. Close it with **Esc** then.
:::
:::unreal
Unreal's own setting has the keys that open its console: **Project Settings > Engine > Input > Console > Console Keys**.
:::

The key that opens the console can't have a [shortcut](#save-a-shortcut).

## Look around

:::unreal
| Type | What you get |
|---|---|
| `cheetah help inspect` | How to call one command |
| `cheetah.calc (10 + 5) * 2` | The result, `30` |
| `cheetah.entities` | The current rows, stable IDs, components and which entities you own |
| `cheetah.inspect 0` | The fields of the entity in row 0. You can also use its `@` ID. |
| `cheetah.network` | Your player number, ping, verified and predicted ticks, and resync count |
| `cheetah.hash` | The current tick and world hash |
:::

:::unity godot godot-csharp web
| Type | What you get |
|---|---|
| `help inspect` | How to call one command |
| `calc (10 + 5) * 2` | A live preview of the result, `30` |
| `entities` | The current rows, stable IDs, components and which entities you own |
| `inspect 0` | The fields of the entity in row 0. You can also use its `@` ID. |
| `network` | Your player number, ping, verified and predicted ticks, and resync count |
| `hash` | The current tick and world hash |
:::

## Add a command

Mark a [command](commands.md) for development and it appears in `help` automatically. This one gives the
owner of a gun more ammo.

```csharp unity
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

```gdscript godot file=gun.gd
class_name Gun
extends SimulatedIdentity

var ammo := 6


#@command @with_ownership @dev
func give_ammo(amount: int) -> void:
	ammo += amount
```

```csharp godot-csharp file=Gun.cs
public partial class Gun : SimulatedIdentity
{
    public int Ammo = 6;

    [Dev, Command, WithOwnership]
    public void GiveAmmo(int amount) => Ammo += amount;
}
```

```ts web file=gun.ts
import { command, dev, Simulated, withOwnership, type i32 } from "@purrnet/cheetah";

export class Gun extends Simulated {
    ammo: i32 = 6;

    @dev @command @withOwnership giveAmmo(amount: i32) {
        this.ammo += amount;
    }
}
```

```cpp unreal file=Gun.h
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Gun.generated.h"

UCLASS()
class AGun : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ammo = 6;

	// The match of a packaged game doesn't know this command. In Play, only the gun's owner may send it
	COMMAND(WithOwnership, Dev) void GiveAmmo(int32 Amount) { Ammo += Amount; }
};
```

:::unity godot-csharp
Type `GiveAmmo 5*6` to give yourself 30 rounds. To put that on a key, enter `bind F6 GiveAmmo 30`.
:::
:::godot
Type `give_ammo 5*6` to give yourself 30 rounds. To put that on a key, enter `bind F6 give_ammo 30`.
:::
:::web
Type `giveAmmo 5*6` to give yourself 30 rounds. To put that on a key, enter `bind F6 giveAmmo 30`.
:::
:::unreal
Type `cheetah.GiveAmmo 5*6` to give yourself 30 rounds. To put that on a key, enter `cheetah.bind F6 GiveAmmo 30`.

In a Blueprint, tick **Dev** on a **Match Command**. It has the same line in the console.
:::

:::unity godot godot-csharp web
If you own two guns, press **Space** after the amount, then **Tab** to cycle through their `@` IDs.
Press **Enter** when the right one is in the field. A row number can change as entities come and go.
The ID stays with that gun.
:::
:::unreal
If you own two guns, write the `@` ID of the one you mean after the amount: `cheetah.entities` lists them. A row number can
change as entities come and go. The ID stays with that gun.
:::
If two commands share a name, use the full name printed by `help`.

Supply each argument in order. Quote text with spaces (`"red team"`), use `true` or `false` for a boolean,
a member name for an enum, and commas for a vector (`1,2,3`). The game supplies the sender. The command
goes through the same ownership checks and runs on a match tick just like a command sent by a button.

## Run a command on this machine

Use **Dev + Command + Local** for a camera, HUD or other tool that only affects this player. The console
calls the method immediately. It needs no sender, ownership or entity ID. It sends nothing to the server
and replay never calls it. Keep changes to gameplay in a match command.

```csharp unity file=CameraTools.cs
public class CameraTools : MonoBehaviour
{
    [Dev, Command, Local]
    void SetFov(float degrees) => Camera.main.fieldOfView = degrees;
}
```

```gdscript godot file=camera_tools.gd
extends Camera3D

func _ready() -> void:
	Simulated.command(zoom).dev().local()

func zoom(degrees: float) -> void:
	fov = degrees
```

```csharp godot-csharp file=CameraTools.cs
public partial class CameraTools : Godot.Camera3D
{
    [Dev, Command, Local]
    void Zoom(float degrees) => Fov = degrees;
}
```

```ts web file=camera-tools.ts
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

```cpp unreal file=CameraTools.h
#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Simulated.h"
#include "CameraTools.generated.h"

UCLASS()
class ACameraTools : public AActor
{
	GENERATED_BODY()
public:
	COMMAND(Dev, Local) UFUNCTION() void SetFov(float Degrees) { UGameplayStatics::GetPlayerCameraManager(this, 0)->SetFOV(Degrees); }
};
```

:::unity
Attach `CameraTools` to one active object and tag your camera **MainCamera**. Try `SetFov 30*2` or
`bind F7 SetFov 75`. A static method works without a scene object.
:::
:::godot
Attach this script to the camera. Try `zoom 30*2` or `bind F7 zoom 75`.
:::
:::godot-csharp
Attach `CameraTools` to the camera. Try `Zoom 30*2` or `bind F7 Zoom 75`.
A static method works without a scene object.
:::
:::web
Create and keep one `new CameraTools(camera)` on the page. Try `setFov 30*2` or `bind F7 setFov 75`.
A static method works without an instance.
:::
:::unreal
Place one `CameraTools` in the level. Try `cheetah.SetFov 30*2` or `cheetah.bind F7 SetFov 75`. A static `UFUNCTION()` works
without an Actor. In a Blueprint, tick **Dev** and **Local** on a **Match Command**.
:::

Look for `[local]` in `help`. Instance commands need one live receiver. If several objects share the
same command, put it on a single controller that chooses the object.

:::unity godot godot-csharp web
A method can return a string to show a reply in the console.
:::
:::unreal
The method returns nothing. Show what it did with `UE_LOG` or `GEngine->AddOnScreenDebugMessage`.
:::

## Enter values and expressions

:::unity godot godot-csharp web
The hint below the field shows the current argument's name and type. **Tab** offers matching enum values
and booleans.
:::

Numbers and individual vector components accept `+`, `-`, `*`, `/` and parentheses.
Group expressions containing spaces in parentheses, as in `(10 + 5)`. An integer argument needs a whole
result. A failed calculation sends nothing.

## Save a shortcut

Close the console and press **F6** to run the saved line. Assign any key from **F1** through **F12**.
Some keys may already be taken by the editor, browser or operating system. Choose another if the game
doesn't receive it.

:::unity godot godot-csharp web
- `binds` lists your shortcuts.
- `bind F6 network` replaces the previous F6 shortcut and shows connection details when pressed.
- `unbind F6` removes it.
:::
:::unreal
- `cheetah.binds` lists your shortcuts.
- `cheetah.bind F6 network` replaces the previous F6 shortcut and shows connection details when pressed.
- `cheetah.unbind F6` removes it.
:::

Shortcuts are saved locally for this game and survive a restart. They run only on a keypress. Match commands still
check ownership. A saved `@` ID may no longer exist in a new match. Omit the ID if you want to use whichever
single gun you own at the time.

:::unity godot godot-csharp web
Command history lasts for this play session.
:::

## Which builds have the console

:::godot godot-csharp
Use Play in the editor or a debug export. Release exports leave out the console and the simulated dev commands.
:::
:::web
Vite's dev server enables the console. By default, `vite build` creates a distribution build that
omits the console and simulated `@dev` commands. To [test a built page](testing.md#2-build-and-serve-it)
with those commands, set `mode: "debug"` in the Cheetah plugin options for that build.
:::
:::unity
Play in the editor or make a [development build](#which-builds-have-dev-code). A normal player leaves out the console and
the simulated dev commands.

On Unity 7, the console also needs the built-in **UIElements Controls** module
(`com.unity.modules.uielementscontrols`). Without it, Cheetah still compiles, but there is no console
and Cheetah adds no buttons to the main toolbar.
:::
:::unreal
Play in the editor has them. A packaged game leaves out the simulated dev commands and the `cheetah` lines, whatever its build
configuration. A dedicated server has them when you build it **For Play in the Editor**.
:::

Run the server and players with the same dev setting when the game has simulated dev commands.
A development dedicated server also accepts `help`, `calc`, `matches`, `network`, `inspect <match>` and `hash <match>`
on standard input. These only read the matches. Send player commands from a connected game.

:::unity
## Debug views and scripts

You can also mark a whole test script `[Dev]`. This menu uses the same command as the console.

```csharp unity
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

```csharp unity fragment
#if DEBUG
        gun.GiveAmmo(30);
#endif
```

Don't connect a UnityEvent that simulated code raises to a `[Dev]` method: it's the same error.

## What stays in a normal build

- An object with a `[Dev]` script on it stays in the scene, with its other components. The script does nothing.
- The **names** of `[Dev]` classes and methods stay in your C# files, and so do their fields and the values you gave
  them. Their code and the text inside it are gone. Don't put a secret in a `[Dev]` field.

:::
