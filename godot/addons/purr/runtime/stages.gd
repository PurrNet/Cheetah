## Points in a tick to order functions around: the tick itself, the animation step or the physics step.
##   Simulated.on(tick, _prep).before(Stages.TICK)
##   Simulated.on(tick, _after_phys).after(Stages.PHYSICS)
##   Simulated.on(tick, _aim).after(Stages.ANIMATION)   # before the physics; a bone moved here stays moved for the tick
class_name Stages
extends Object

const TICK := &"tick"
const PHYSICS := &"physics"
const ANIMATION := &"animation"
