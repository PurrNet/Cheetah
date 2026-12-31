## Points in a tick to order functions around: the tick itself, the animation step or the physics step.
##   #@simulate @before(Stages.TICK)
##   #@simulate @after(Stages.PHYSICS)
##   #@simulate @after(Stages.ANIMATION)   # before the physics; a bone moved here stays moved for the tick
class_name Stages
extends Object

## The tick's own functions, `_step` among them.
const TICK := &"tick"
## The physics step.
const PHYSICS := &"physics"
## The animation step, before the physics.
const ANIMATION := &"animation"
