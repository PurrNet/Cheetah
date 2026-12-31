---
title: Bring your Godot multiplayer code
features: [packets]
engines: [godot, godot-csharp]
---

A game that uses Godot's own multiplayer can keep that code as it moves to Cheetah. Use `CheetahMultiplayerPeer` in place of
your `ENetMultiplayerPeer`: `@rpc`, `rpc_id`, `MultiplayerSpawner`, `MultiplayerSynchronizer` and add-ons built on them go on
working, over the match's own connection. That works in every [hosting mode](network.md) and needs no port.

This is for code you already have. In new code, send a [command](commands.md) for what must arrive, like a chat or who is
ready, and a [packet](packets.md) for what may be lost, like voice.

**Each machine can send about 20 KB a second, to all players together.** [What fits in that](#how-much-it-can-send) is a chat, a
lobby or a small game for a few players. A bigger game has to move its objects into the match.

## Swap the peer

Where your game made its server, open a room. Where it connected to one, join the room by its code. Both set the peer:

```gdscript godot file=connection.gd
extends Node


func host() -> void:
	Session.open()
	multiplayer.multiplayer_peer = CheetahMultiplayerPeer.new()


func join(code: String) -> void:
	Session.join(code)
	multiplayer.multiplayer_peer = CheetahMultiplayerPeer.new()
```

```csharp godot-csharp file=Connection.cs
public partial class Connection : Node
{
    public void Host()
    {
        Session.Open();
        Multiplayer.MultiplayerPeer = CheetahMultiplayerPeer.Create();
    }

    public void Join(string code)
    {
        Session.Join(code);
        Multiplayer.MultiplayerPeer = CheetahMultiplayerPeer.Create();
    }
}
```

The rest stays as it is, such as this chat:

```gdscript godot file=chat.gd
extends Node


func say(text: String) -> void:
	_heard.rpc(text)


@rpc("any_peer", "call_local")
func _heard(text: String) -> void:
	print("Player %d: %s" % [multiplayer.get_remote_sender_id(), text])
```

```csharp godot-csharp file=Chat.cs
public partial class Chat : Node
{
    public void Say(string text) => Rpc(nameof(Heard), text);

    [Rpc(MultiplayerApi.RpcMode.AnyPeer, CallLocal = true)]
    void Heard(string text) => GD.Print($"Player {Multiplayer.GetRemoteSenderId()}: {text}");
}
```

Players need to be in a room to reach each other, so open it before your lobby. The peer connects when this machine is in a
match, and again in the next.

## How much it can send

About 20 KB a second from each machine, to all players together. ENet has no such limit, so look at this before you swap:

| Your game sends | Fits |
|---|---|
| A chat, a lobby, a menu | Yes |
| A few players' positions, 10 to 20 times a second | Yes |
| A `MultiplayerSynchronizer` for each player, every frame | About 6 players |
| Dozens of objects that move | No. Move them into the match |

A `MultiplayerSynchronizer` sends every frame until you set its `replication_interval`. At `0.05` it sends 20 times a second,
a third of what it did.

When a game keeps sending too much, the Output panel says so:

- **Unreliable RPCs** are dropped. Up to 50 packets go each second, and small RPCs share one. What still waits after a tenth
  of a second is gone.
- **Reliable RPCs** wait, and arrive later and later. They all arrive, once and in order on their channel. One can hold up to 1 MB.
  Send a big one on a channel of its own, and other RPCs go on beside it.

The peer uses three [packet types](packets.md) of the 32 a machine can listen to, and shares their limit of 240 a second with
your own packets.

## Then move the gameplay

Code that runs on `@rpc` isn't predicted or rolled back, and no replay has it. Move what the game's rules depend on into the
match, a script at a time: [what each thing becomes](porting.md#if-your-game-used-godots-multiplayer). A simulated script can't
have an `@rpc`: that is a [command](commands.md) there.

## Who is the server

Godot's server is peer 1. Here it's the first player in the match who set the peer. Everyone else's peer ID is their player
number.

When that player leaves, the player with the lowest number becomes peer 1:

1. `server_disconnected` is emitted, as with any Godot server.
2. Nodes the server spawned are removed.
3. The others connect to the new peer 1, and `connected_to_server` is emitted.

What the old server kept, like who was ready, is gone unless the others have it too.

- Peer 1 is a player's machine, and a player can change their game. Don't let it decide anything of value.
- If player 1 comes back while someone else is peer 1, they get that player's number as their ID. `get_player(id)` and
  `get_peer_id(player)` of the peer tell which is which.
- `disconnect_peer` ends Godot's connection to a player and leaves them in the match. To remove them, use `Session.kick`.

## Add-ons

An add-on that uses Godot's `multiplayer` object works. One that makes an `ENetMultiplayerPeer` of its own needs that line
changed. One that needs a dedicated server as peer 1 doesn't work, as peer 1 is always a player here.
