## Convenience alias for `BehaviorTree.Status` constants in simulated code.
class_name BehaviorStatus
extends Object

## Not done yet. The tree comes straight back to this step on the next tick.
const RUNNING := BehaviorTree.Status.RUNNING
## It worked.
const SUCCESS := BehaviorTree.Status.SUCCESS
## It didn't work, or doesn't apply now.
const FAILURE := BehaviorTree.Status.FAILURE
