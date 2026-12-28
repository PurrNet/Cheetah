## Match code that isn't attached to a node. Its static functions run on every node with the components they take:
##
##   class_name CrateSystems
##   extends SimulatedSystem
##
##   static func _ready() -> void:
##       Simulated.on(Simulated.tick, hop).before(Stages.PHYSICS)
##       Simulated.on(func(c: Crate): return c.body_entered, _hit)
##
##   static func hop(crate: Crate, delta: float) -> void:
##       crate.height += delta
##
##   static func _hit(other: Node3D, crate: Crate) -> void:
##       ...
##
## Order handlers with `.before(...)` or `.after(...)` and a function, a class, `Stages.TICK`, `Stages.ANIMATION` or `Stages.PHYSICS`.
## `Simulated.local` and `Simulated.verified` take the same selector. Signal values come before components.
## `static func _process(delta: float, crate: Crate)` runs on this machine for each matching node every frame.
## Other static functions are helpers.
class_name SimulatedSystem
extends Object
