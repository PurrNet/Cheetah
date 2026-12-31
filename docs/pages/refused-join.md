---
title: When a join is refused
features: [authentication]
---

Two machines play one match only when their builds of the game are one simulation. When they aren't, the host turns
the joiner away, and the joiner reads one sentence that names what differs and what to do. The game hears it as a
disconnect with the reason "wrong build", and its message is that sentence. So does
[a join you await](network.md#know-how-a-join-went), in its result.

```csharp unity
using PurrNet.Cheetah;
using UnityEngine;

public class JoinPanel : MonoBehaviour
{
    public UnityEngine.UI.Text why;

    void OnEnable() => Session.Disconnected += Gone;
    void OnDisable() => Session.Disconnected -= Gone;

    void Gone(DisconnectReason reason, string message)
    {
        if (reason == DisconnectReason.WrongBuild) why.text = message;    // "Different simulation: ..."
    }
}
```

```gdscript godot file=join_panel.gd
extends Control


func _ready() -> void:
	Session.disconnected.connect(func(reason: Session.Reason, message: String) -> void:
		if reason == Session.Reason.WRONG_BUILD:
			($Why as Label).text = message)    # "Different simulation: ..."
```

```csharp godot-csharp
using Godot;
using PurrNet.Cheetah;

public partial class JoinPanel : Control
{
    public override void _Ready() => Session.Disconnected += Gone;
    public override void _ExitTree() => Session.Disconnected -= Gone;

    void Gone(DisconnectReason reason, string message)
    {
        if (reason == DisconnectReason.WrongBuild) GetNode<Label>("Why").Text = message;    // "Different simulation: ..."
    }
}
```

```ts web file=join_panel.ts
import { Session } from "@purrnet/cheetah";

Session.onDisconnected(({ reason, message }) => {
    if (reason === "wrong-build") document.querySelector("#why")!.textContent = message;    // "Different simulation: ..."
});
```

```cpp unreal file=JoinPanel.h
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/TextBlock.h"
#include "PurrMatch.h"
#include "JoinPanel.generated.h"

UCLASS()
class UJoinPanel : public UUserWidget
{
	GENERATED_BODY()

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> Why;

	virtual void NativeConstruct() override
	{
		Super::NativeConstruct();
		GetGameInstance()->GetSubsystem<UPurrMatch>()->OnDisconnected.AddUniqueDynamic(this, &UJoinPanel::Gone);
	}

	UFUNCTION()
	void Gone(EPurrDisconnectReason Reason, const FString& Message)
	{
		if (Reason == EPurrDisconnectReason::WrongBuild) Why->SetText(FText::FromString(Message));    // "Different simulation: ..."
	}
};
```

:::unity
`PurrRunner.current.message` says it too (the demo's panel shows it). A simulated class hears it in a static method,
and keeps it in a `[Local]` static field, which any script reads:

```csharp
public class Lobby : SimulatedIdentity
{
    [Local] public static string why = "";

    [On<Events.Disconnected>, Local]
    static void Gone(Events.Disconnected gone) => why = gone.message;    // and `gone.reason`
}
```

This machine may be in no match then, so the method can't use the match: only what it is given and `[Local]` static fields.
They keep their values until the next match ends.
:::

:::godot-csharp
A simulated class hears it in a static method, and keeps it in a `[Local]` static field, which any script reads:

```csharp
public partial class Lobby : SimulatedIdentity
{
    [Local] public static string Why = "";

    [On<Events.Disconnected>, Local]
    static void Gone(Events.Disconnected gone) => Why = gone.Message;    // and `gone.Reason`
}
```

This machine may be in no match then, so the method can't use the match: only what it is given and `[Local]` static fields.
They keep their values until the next match ends.
:::

The host's log says once for each machine it turned away, as a warning (the joiner's build is no fault of the host's,
and its match goes on):

```
purr: a join was refused: the joiner's build of the game is not this one
```

A match also turns a joiner away for reasons that are no fault of the build, each with a message to show:

| C#, C++ | GDScript | TypeScript | What happened |
|---|---|---|---|
| `WrongBuild` | `WRONG_BUILD` | `"wrong-build"` | The builds differ: the rest of this page |
| `Full` | `FULL` | `"full"` | No player's place is left, or a dedicated server has no room |
| `Closed` | `CLOSED` | `"closed"` | The host closed the match to new players |
| `Denied` | `DENIED` | `"denied"` | The host didn't accept who this player is: [Who may join a match](who-joins.md) |
| `Failed` | `FAILED` | `"failed"` | The host's world takes more memory than a match may have on this machine, among other reasons a join can't start |

One world may take half of a machine's memory, and 1 GB at the most in a browser. A bigger one ends the join with a
message that says so, where the game would run out of memory and crash. The host's match goes on.

## What the joiner reads

The first of these that is true:

| It says | What happened | What to do |
|---|---|---|
| `Different simulation: the host runs purr 0.4.1 and this machine 0.4.0. Build both with the same purr.` | Each was built by another purr | Build both with the same purr |
| `Different simulation: the host's purr and this machine's are different builds of 0.4.0-dev. Build both with the same purr.` | One version, built twice from other sources | The same |
| `Different simulation: the host's game (its simulated code, scenes or settings) is not this machine's. Build both from the same sources.` | A simulated script, a scene or a setting changed after one of the two was built: you edited a script and pressed Play, and the other is the build made before | Build the game again, or play both from the same project |
| `Different simulation: an asset the host's simulation reads (a file of the game's, or a mesh or terrain its colliders have) is not this machine's. Build both from the same sources.` | The code is the same, and what an asset holds isn't: a model, a terrain or a file of the game's changed after one of the two was built | Build the game again |
| `Different simulation: the C files of package box3d differ from the host's. Build both from the same sources.` | A package's C (3D physics is the `box3d` package's) | The same purr and packages for both |
| `Different simulation: the game's own C files differ from the host's. Build both from the same sources.` | The game's own `.c` files | The same files for both |
| `Different simulation: the game's code reads DEBUG, which the host's build defines and this machine's doesn't (a debug build there and a --release one here). Build both the same way, or keep DEBUG out of simulated code.` | Simulated code reads `DEBUG`, and one machine plays a debug build and the other a release one | Build both the same way, or keep `DEBUG` out of simulated code |
| `Different simulation: the game's code reads STEAM, which has a different value in each build. Build both with the same --define symbols.` | A symbol your simulated code reads is defined in one build and not the other | The same symbols for both |
| `Different simulation: the builds were given different --define symbols (here: STEAM). Build both with the same --define symbols.` | A symbol given to one build's C and not the other's | The same symbols for both |
| `Different simulation: the host's build of the game is not this machine's. Build both from the same sources with the same purr.` | Nothing more could be told | Build both from the same sources with one purr |

A debug build and a release one are one simulation: the mode is no part of what a match checks, unless simulated code
reads `DEBUG` (the row above). A difference in what the simulation computes that no build can tell, if one ever came,
is found by the check of the world every tick.

:::unity
- **Which purr**: Project Settings > PurrNet Cheetah names the editor's.
- **The game's code**: a scene changed and not saved counts. The editor's Play has the scenes as it shows them, a
  player as they are saved: save the scenes and build the player again, or play both in editors of the same project.
- **An asset**: the editor exports a `MeshCollider`'s mesh and a `TerrainCollider`'s terrain as it builds. On two
  machines, use the same project and the same Unity version, so each imports the models the same.
- **`DEBUG`**: the editor's Play and a Development Build are debug builds, a player built without it a release one.
  `#if DEBUG` in a simulated script is what reads it.
- **A development build**: in a game with simulated `[Dev]` code ([Cheats and developer tools](dev.md)), which a
  normal player doesn't have, a Development Build and a player built without it differ. The joiner reads
  `Different simulation: the host runs a development build and this machine a release build, and the game has code only a development build has. Build both the same way (Unity's editor always plays a development build).`
  Make a [development build](dev.md#which-builds-have-dev-code) of the player too, or build both without it.
- **A dedicated server** is joined only by the kind of build its window picked (built players or the editor's Play);
  the other reads
  `Different simulation: the server's build of the game is not this machine's. Build both from the same sources with the same purr.`
:::

:::godot godot-csharp
- **`DEBUG`**: the editor's Play is a debug build, an exported game a release one.
- **A dedicated server** is joined only by the kind of build its dialog's "Joined by" picked; the other reads
  `Different simulation: the server's build of the game is not this machine's. Build both from the same sources with the same purr.`
:::

:::unreal
- **The game's code**: a level changed and not saved counts. The editor's Play has the level as it shows it, a packaged game as
  it was saved. A second machine started with `-game` runs the build of the level's last Play.
- **`Dev` commands** ([Cheats and developer tools](dev.md)): the editor's Play has them and a packaged game doesn't, so in a
  game that has one the two can't play together. The joiner reads
  `Different simulation: the host runs a development build and this machine a release build, and the game has code only a development build has.`
- **A dedicated server** is joined only by the kind of build its menu entry named; the other reads
  `Different simulation: the server's build of the game is not this machine's. Build both from the same sources with the same purr.`
:::

:::web
- **`DEBUG`**: By default, `vite dev` serves a debug build and `vite build` makes a distribution build.
  A dedicated server built with `--release`
  is joined by `vite build`'s pages, one built without it by `vite dev`'s. The other reads
  `Different simulation: the server's build of the game is not this machine's. Build both from the same sources with the same purr.`
:::
