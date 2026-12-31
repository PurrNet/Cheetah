class_name Miner
extends CharacterBody2D

# Digs the tile under it: the layer stays by its name, as the match has its tiles

@onready var ground: TileMapLayer = $"../Ground"
@onready var dust: GPUParticles2D = $Dust
var dug = 0


func _physics_process(delta):
	velocity.y += 980 * delta
	move_and_slide()
	if Input.is_action_just_pressed("ui_accept"):
		var cell = ground.local_to_map(ground.to_local(global_position + Vector2(0, 20)))
		if ground.get_cell_source_id(cell) != -1:
			ground.erase_cell(cell)
			dug += 1
