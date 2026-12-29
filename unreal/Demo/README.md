# PurrNet Cheetah Arena for Unreal

Run, shoot crates and hit targets, alone or with others. On Windows you need Unreal Engine 5.8 or 5.9 and Visual Studio
with **Game development with C++**. Unreal compiles the plugin when you open the project.

## Play it

1. Extract the [Arena sample](https://github.com/PurrNet/Cheetah/releases/latest/download/purr-unreal-arena.zip)
   into a new folder. The project includes Cheetah.
2. Open `PurrArena.uproject` and agree to rebuild the modules when prompted.
3. Press **Play**. Move with WASD or the arrow keys and shoot with Space or the left mouse button.

Press **Open to others** and send the room code to a friend. They paste it in their own copy and press **Join**.

## Use Cheetah in your own project

Copy `Plugins/Purr` into your project's `Plugins` folder. Add `"Purr"` to `PublicDependencyModuleNames` in your
module's `Build.cs` and rebuild. See the [plugin guide](Plugins/Purr/README.md) for a first example.

## Read it

| File | What it shows |
|---|---|
| `Hero` | A player: input, a body, firing, taking damage |
| `Bullet` | Something spawned that flies and hits |
| `Target` | Moving by code, and waiting three seconds with `co_await` |
| `Crate` | A body that is pushed |
| `Arena` | A hero for each player who joins, and a command from a button |
| `ArenaHud` | Opening, joining and leaving a match |

## Good to know

- The first Play downloads `purr`, which builds your game, and waits for it.
- A field with `UPROPERTY` is the match's, the same for everyone. One without is only this machine's.
- `Tick` only shows things. What changes the match goes in a `SIMULATE`, `ON` or `COMMAND` method.
