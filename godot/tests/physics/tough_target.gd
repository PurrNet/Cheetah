class_name ToughTarget
extends Target

# Test-only: a Target whose `hurt` counts ten a hit; the Shooter's `t.hurt(2)` on a Target runs this one for it.


func hurt(n: int) -> int:
	hits += n * 10
	return hits
