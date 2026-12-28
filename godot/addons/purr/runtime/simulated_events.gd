@icon("res://addons/purr/icons/SimulatedEvents.svg")
## Signals of the whole match, not of one node. Extend it in a script and add that script as an autoload (Project
## Settings > Globals), for example `Events`:
##   signal round_over(winner: int)            # in events.gd, `extends SimulatedEvents`
##   Events.round_over.emit(3)                 # in simulated code: sends it to the whole match
##   #@on(Events.round_over)                   # above a function of a simulated script: runs for each of its nodes
##   #@on(Events.round_over) @local            # ...on this machine, as predicted
##   #@on(Events.round_over) @local @verified  # ...on this machine, once the server confirms it
##   Simulated.local(Events.round_over, _banner)   # in a script that isn't simulated (Simulated.verified: once confirmed)
## Simulated code can only use its signals. Its fields and functions are local to this machine.
## See addons/purr/docs/getting-started.md for more.
class_name SimulatedEvents
extends Node
