class_name Boss
extends Enemy

var rage := 1.0


#@simulate
func _rage(boss: float) -> void:
	var enemy := next
	rage += boss + health
	var edited := 2.0
	if enemy != null:
		enemy.health -= rage
		enemy.health += edited
	var boss_statics := total
	total = boss_statics + 1


func push(transform: Enemy, boss: float, me: Enemy) -> void:
	rage += boss
	super.push(transform, boss, me)
