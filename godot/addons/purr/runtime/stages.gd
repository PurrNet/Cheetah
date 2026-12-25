## Points in a tick to order functions around: the tick itself or the physics step.
##   Simulated.on(tick, _prep).before(Stages.TICK)
##   Simulated.on(tick, _after_phys).after(Stages.PHYSICS)
class_name Stages
extends Object

const TICK := &"tick"
const PHYSICS := &"physics"
