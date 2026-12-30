## What one player's machine sends other players' outside the match, like a voice chat's sound or a cursor. Extend it with a
## field for each thing it holds:
##
##   class_name VoiceFrame
##   extends MatchPacket
##
##   var sequence: int
##   var data: PackedByteArray
##
## Send one, and hear those the other players send, in a view or a script that isn't simulated:
##
##   Session.send_packet(frame)             # to everyone else
##   Session.send_packet(frame, player)     # to one player, or to several with an array of them
##   Session.subscribe(VoiceFrame, _heard)  # func _heard(sender: int, frame: VoiceFrame) -> void:
##
## Packets aren't part of the match: one can be lost, arrive twice or arrive late, and nothing sends it again. Use a command
## for anything the match must know.
##
## A packet holds up to 512 bytes: numbers, bools, text, vectors, colors, nodes of the match, and arrays, dictionaries and
## objects of your own classes with those. A field whose name starts with `_` isn't sent.
class_name MatchPacket
extends RefCounted
