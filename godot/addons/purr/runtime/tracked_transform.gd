## Where something tracked in the real world is and how it's turned (a headset, a hand, a phone), as a field of your
## [SimulatedInput]. It's sent in small steps, a tenth of a millimetre unless [code]#@precision(0.01)[/code] says coarser.
## On a bad connection it stays where it was last known, and other players' follow their motion for a moment.
## Set it from the tracked node's own `position` and `quaternion`, so it's relative to the play area.
##
##   var left_hand := TrackedTransform.new()
##
##   rig.left_hand.position = left_controller.position
##   rig.left_hand.rotation = left_controller.quaternion
##   Purr.set_input(rig)
class_name TrackedTransform
extends RefCounted

## Where it is, to a tenth of a millimetre unless [code]#@precision(0.01)[/code] says coarser.
var position: Vector3

## How it's turned, to about a hundredth of a degree.
var rotation: Quaternion


func _init(at := Vector3.ZERO, turned := Quaternion.IDENTITY) -> void:
	position = at
	rotation = turned


## Its fields by name, as the runner gives them to the match.
func values() -> Dictionary:
	return {"position": position, "rotation": rotation}
