@icon("res://addons/purr/icons/SimulatedEvents.svg")
## Signals of the whole match, not of one node. Extend it in a script and add that script as an autoload (Project
## Settings > Globals), for example `Events`:
##   signal round_over(winner: int)            # in events.gd, `extends SimulatedEvents`
##   Events.round_over.emit(3)                 # in simulated code: sends it to the whole match
##   func _on_round_over(winner: int) -> void  # in a simulated script: runs for each of its nodes
##   Simulated.local(Events.round_over, _banner)       # on this machine, as predicted
##   Simulated.verified(Events.round_over, _banner)    # on this machine, once the server confirms it
## Simulated code can only use its signals. Its fields and functions are local to this machine.
## See addons/purr/docs/getting-started.md for more.
class_name SimulatedEvents
extends Node
