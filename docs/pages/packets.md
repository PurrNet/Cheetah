---
title: Send packets between players
features: [packets]
---

A packet is a small message from one player's machine to the others', outside the match: voice chat, a cursor, a ping
on the map. It's sent once and may be lost. Nothing in the match waits for it and no replay has it.

For anything the game's rules depend on, send a [command](commands.md) instead.

:::godot
For a chat or a lobby, [Godot's own `@rpc`](godot-multiplayer.md) works too, and always arrives.
:::

:::godot-csharp
For a chat or a lobby, [Godot's own `[Rpc]`](godot-multiplayer.md) works too, and always arrives.
:::

Give the packet a type of its own, with the fields it carries:

```csharp unity
public struct VoiceFrame : IPacket
{
    public ushort sequence;
    public byte[] data;
}
```

```gdscript godot file=voice_frame.gd
class_name VoiceFrame
extends MatchPacket

var sequence: int
var data: PackedByteArray
```

```csharp godot-csharp file=VoiceFrame.cs
public struct VoiceFrame : IPacket
{
    public ushort Sequence;
    public byte[] Data;
}
```

```ts web file=voice_frame.ts
import { MatchPacket, type i32 } from "@purrnet/cheetah";

export class VoiceFrame extends MatchPacket {
    sequence: i32 = 0;
    data = new Uint8Array();
}
```

```cpp unreal file=VoiceFrame.h
#pragma once

#include "CoreMinimal.h"
#include "PurrMatch.h"
#include "VoiceFrame.generated.h"

USTRUCT(BlueprintType)
struct FVoiceFrame : public FMatchPacket
{
	GENERATED_BODY()

	UPROPERTY() uint16 Sequence = 0;
	UPROPERTY() TArray<uint8> Data;
};
```

Then subscribe to the type to hear it, and send one:

```csharp unity
using PurrNet;

public class VoiceChat : MonoBehaviour
{
    ushort next;

    void OnEnable() => Session.Subscribe<VoiceFrame>(Heard);
    void OnDisable() => Session.Unsubscribe<VoiceFrame>(Heard);

    // Your microphone's code calls this with each piece of encoded sound
    public void Say(byte[] sound) => Session.SendPacket(new VoiceFrame { sequence = next++, data = sound });

    void Heard(PlayerID sender, VoiceFrame frame)
    {
        // Decode frame.data and play it
    }
}
```

```gdscript godot file=voice_chat.gd
class_name VoiceChat
extends Node

var _next := 0


func _enter_tree() -> void:
	Session.subscribe(VoiceFrame, _heard)


func _exit_tree() -> void:
	Session.unsubscribe(VoiceFrame, _heard)


# Your microphone's code calls this with each piece of encoded sound
func say(sound: PackedByteArray) -> void:
	var frame := VoiceFrame.new()
	frame.sequence = _next
	frame.data = sound
	_next += 1
	Session.send_packet(frame)


func _heard(_sender: int, _frame: VoiceFrame) -> void:
	pass # Decode _frame.data and play it
```

```csharp godot-csharp file=VoiceChat.cs
public partial class VoiceChat : Node
{
    ushort _next;

    public override void _EnterTree() => Session.Subscribe<VoiceFrame>(Heard);
    public override void _ExitTree() => Session.Unsubscribe<VoiceFrame>(Heard);

    // Your microphone's code calls this with each piece of encoded sound
    public void Say(byte[] sound) => Session.SendPacket(new VoiceFrame { Sequence = _next++, Data = sound });

    void Heard(PlayerID sender, VoiceFrame frame)
    {
        // Decode frame.Data and play it
    }
}
```

```ts web file=voice_chat.ts
import { Session } from "@purrnet/cheetah";
import { VoiceFrame } from "./voice_frame";

let next = 0;

// Your microphone's code calls this with each piece of encoded sound
export function say(sound: Uint8Array): void {
    const frame = new VoiceFrame();
    frame.sequence = next++;
    frame.data = sound;
    Session.sendPacket(frame);
}

// Call `stop` when nobody listens any more
export const stop = Session.onPacket(VoiceFrame, (sender, frame) => {
    // Decode frame.data and play it
});
```

```cpp unreal file=VoiceChat.h
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "VoiceFrame.h"
#include "VoiceChat.generated.h"

UCLASS()
class UVoiceChat : public UActorComponent
{
	GENERATED_BODY()
public:
	// Your microphone's code calls this with each piece of encoded sound
	void Say(const TArray<uint8>& Sound)
	{
		FVoiceFrame Frame;
		Frame.Sequence = Next++;
		Frame.Data = Sound;
		Match()->SendPacket(Frame);
	}

protected:
	virtual void BeginPlay() override
	{
		Super::BeginPlay();
		Match()->Subscribe<FVoiceFrame>(this, &UVoiceChat::Heard); // Until this component is gone
	}

private:
	uint16 Next = 0;

	UPurrMatch* Match() const { return GetWorld()->GetGameInstance()->GetSubsystem<UPurrMatch>(); }

	void Heard(FPlayerID Sender, const FVoiceFrame& Frame)
	{
		// Decode Frame.Data and play it
	}
};
```

:::unreal
In a Blueprint, add **On Voice Frame (Packet)** to an event graph and send with **Send Packet**, **Send Packet to Player**
or **Send Packet to Players**. The structure can be a C++ one that derives from `FMatchPacket` or one made in the editor.
:::

## Choose who gets it

With no player named, a packet goes to everyone else. Name one player, or a list of them, to send it only there.

```csharp unity fragment
Session.SendPacket(frame);            // Everyone else
Session.SendPacket(frame, player);    // One player
Session.SendPacket(frame, teammates); // A List<PlayerID>
```

```gdscript godot fragment
Session.send_packet(frame)            # Everyone else
Session.send_packet(frame, player)    # One player
Session.send_packet(frame, teammates) # An Array of players
```

```csharp godot-csharp fragment
Session.SendPacket(frame);            // Everyone else
Session.SendPacket(frame, player);    // One player
Session.SendPacket(frame, teammates); // A List<PlayerID>
```

```ts web fragment
Session.sendPacket(frame);            // Everyone else
Session.sendPacket(frame, player);    // One player
Session.sendPacket(frame, teammates); // An array of players
```

```cpp unreal fragment
Match()->SendPacket(Frame);            // Everyone else
Match()->SendPacket(Frame, Player);    // One player
Match()->SendPacket(Frame, Teammates); // A TArray<FPlayerID>
```

- You never hear your own packets.
- An empty list sends to nobody.
- A machine is only sent the types it listens to, so a type nobody listens to costs the others nothing.

## What it can hold

Everything [a command can carry](commands.md#what-a-command-can-carry), and raw bytes, text in lists, and lists and maps
inside each other. An object of the match arrives as that machine's own copy of it, or as nothing where it has none.

The whole packet is at most 512 bytes. A machine sends up to 60 a second of each type and 240 of all types together, with
room for a short burst. A packet that can't be sent returns `false`, and a warning says why.

## Add-ons and versions

A packet type is known by its full name and its fields. Two add-ons that each have a `VoiceFrame` of their own don't
hear each other's, and a player with another version of an add-on doesn't misread yours: the two ignore each other.
Changing a packet type never stops two builds from playing together.

## Late and lost packets

Packets work the same in every hosting mode: they can be lost or come out of order. A Consensus player whose network lets
neither UDP nor WebRTC through is on a secure WebSocket. There all of them arrive in order, but on a bad connection several
can come late and at once. Number them, as `VoiceFrame` does, and skip what is too old to play.

Packets are for this machine's own code. Sending one from simulated code is refused as you build, since every machine
runs that code and each would send its own.
