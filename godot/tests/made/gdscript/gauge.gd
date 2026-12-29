class_name RigGauge
extends SimulatedIdentity

# Test-only: the node under a RigPost (post.tscn)

var count := 0
var marks: Array[int]


func raise(by: int) -> int:
	count += by
	return count
