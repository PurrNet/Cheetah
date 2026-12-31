---
title: Keep Godot's multiplayer for chat and lobbies
features: [packets]
engines: [godot, godot-csharp]
---

Godot's own multiplayer works beside a match: `@rpc`, `rpc_id`, `MultiplayerSpawner` and `MultiplayerSynchronizer`. Use it
for what isn't part of the game's rules, like a chat, a lobby or a menu. It runs on the match's own connection, so it works in
every [hosting mode](network.md) and needs no port.

For anything the match depends on, use a [command](commands.md) instead.

Set the peer once, on every machine. Your RPCs stay as they are:

```gdscript godot file=chat.gd
extends Node


func _ready() -> void:
	multiplayer.multiplayer_peer = CheetahMultiplayerPeer.new()


func say(text: String) -> void:
	_heard.rpc(text)


@rpc("any_peer", "call_local")
func _heard(text: String) -> void:
	print("Player %d: %s" % [multiplayer.get_remote_sender_id(), text])
```

```csharp godot-csharp file=Chat.cs
public partial class Chat : Node
{
    public override void _Ready() => Multiplayer.MultiplayerPeer = CheetahMultiplayerPeer.Create();

    public void Say(string text) => Rpc(nameof(Heard), text);

    [Rpc(MultiplayerApi.RpcMode.AnyPeer, CallLocal = true)]
    void Heard(string text) => GD.Print($"Player {Multiplayer.GetRemoteSenderId()}: {text}");
}
```

You can set it before a match. It connects when this machine is in one, and again in the next.

## A lobby

Players need a match to talk to each other, so open the room first and let the lobby be part of it. An RPC that asks the
server works as in any Godot game:

```gdscript godot file=ready_up.gd
extends Node

var _ready_players := {}


func press_ready() -> void:
	_set_ready.rpc_id(1)


@rpc("any_peer", "call_local")
func _set_ready() -> void:
	_ready_players[multiplayer.get_remote_sender_id()] = true
	_show.rpc(_ready_players.size())


@rpc("call_local")
func _show(count: int) -> void:
	print("%d ready" % count)
```

```csharp godot-csharp file=ReadyUp.cs
public partial class ReadyUp : Node
{
    readonly System.Collections.Generic.HashSet<int> _ready = new();

    public void PressReady() => RpcId(1, nameof(SetReady));

    [Rpc(MultiplayerApi.RpcMode.AnyPeer, CallLocal = true)]
    void SetReady()
    {
        _ready.Add(Multiplayer.GetRemoteSenderId());
        Rpc(nameof(ShowReady), _ready.Count);
    }

    [Rpc(CallLocal = true)]
    void ShowReady(int count) => GD.Print($"{count} ready");
}
```

When everyone is ready, start the game with a [command](commands.md), so the match itself knows.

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

## How much it can send

About 20 KB a second, to all players together. That is plenty for a chat or a lobby, and too little to move a game's objects:
those belong in the match.

- One RPC can hold up to 1 MB, and a long one takes its time.
- Reliable RPCs arrive once and in order, whatever their channel.
- Up to 50 unreliable RPCs go each second. The ones over that are dropped.
- The peer uses three [packet types](packets.md) of the 32 a machine can listen to, and shares their limit of 240 a second.
