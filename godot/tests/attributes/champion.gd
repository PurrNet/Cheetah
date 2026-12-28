class_name MarkedChampion
extends MarkedRacer

# Test-only: the players' racer. It writes again some of what MarkedRacer's attributes run, with no attribute of its own
# or with the same one: each still runs once, as the racer's own would.


func _turn(delta: float, look: MarkedLook) -> void:
	super(delta, look)


#@on(damaged)
func hurt(amount: int) -> void:
	super(amount)


#@on(damaged) @local
#@on(damaged) @local @verified
func _flash(amount: int) -> void:
	super(amount)


func _confirm(amount: int) -> void:
	super(amount)


#@on_changed(hp) @local
func _show_hp(was: int, now: int) -> void:
	super(was, now)
