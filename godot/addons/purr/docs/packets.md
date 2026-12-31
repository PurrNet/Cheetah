<!-- Written by the framework's docs tool from its shared page packets.md: edit that page and write it again, not this file. -->

# Send packets between players

A packet is a small message from one player's machine to the others', outside the match: voice chat, a cursor, a ping
on the map. It's sent once and may be lost. Nothing in the match waits for it and no replay has it.

For anything the game's rules depend on, send a [command](commands.md) instead.

For a chat or a lobby, [Godot's own `@rpc`](godot-multiplayer.md) works too, and always arrives.

Give the packet a type of its own, with the fields it carries:

```gdscript
class_name VoiceFrame
extends MatchPacket

var sequence: int
var data: PackedByteArray
```

Then subscribe to the type to hear it, and send one:

```gdscript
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

## Choose who gets it

With no player named, a packet goes to everyone else. Name one player, or a list of them, to send it only there.

```gdscript
Session.send_packet(frame)            # Everyone else
Session.send_packet(frame, player)    # One player
Session.send_packet(frame, teammates) # An Array of players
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
