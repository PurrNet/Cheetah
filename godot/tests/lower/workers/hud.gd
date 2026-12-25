extends Node

# A plain script starts a simulated script's worker too, by the class's name: nothing else of it is read, whatever
# GDScript it holds

func _ready() -> void:
	Simulated.worker_priority(Terrain.label, Simulated.URGENT)   # this machine's code, so anywhere in it
	var title: String = await Simulated.worker(Terrain.label, "Hills", 7)
	$Label.text = title   # "Simulated.worker(nothing, 1)" in text or a comment starts nothing
	# A handle, and what makes `caption` a worker: no other line names it. Simulated.start_worker(nothing, 1)
	var task := Simulated.start_worker(Terrain.caption, "Cells", 1024)
	task.priority = Simulated.BACKGROUND
	$Label.tooltip_text = await task.done
