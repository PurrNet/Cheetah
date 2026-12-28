class_name RigProber2D
extends SimulatedCharacterBody2D

# Test-only: asks the RayCast2D nodes under it, by each way a script names one (rig2d.tscn). What it met is kept for
# play_rays.gd to look at

@export var down: RayCast2D
@export var others: Array[RayCast2D]
@export var ground: StaticBody2D
@export var area: Area2D
@onready var masked: RayCast2D = $Masked
@onready var inside := $Inside as RayCast2D
var ticks := 0
var fell := Vector2.ZERO       # by itself, before any code asked
var fell_normal := Vector2.ZERO
var fell_on_floor := false
var stale := Vector2.ZERO      # moved, and not looked again
var moved := Vector2.ZERO      # moved, and looked at once
var short := true
var kept := Vector2.ZERO
var through := Vector2.ZERO    # past its own body
var own := Vector2.ZERO        # and on it
var own_is_self := false
var far := Vector2.ZERO        # by the scene's mask
var near := Vector2.ZERO       # by the script's
var side := Vector2.ZERO
var zone := Vector2.ZERO
var zone_is_met := false
var outside := true
var within := false
var within_normal := Vector2.ONE
var was_off := true
var forced := false
var turned_off := true
var looks := 0
var caught := false            # falling fast, by itself
var caught_at := Vector2.ZERO
var asked_past := Vector2.ZERO # by intersect_ray, from inside the floor to the one below
var asked_within := Vector2.ZERO # ...with hit_from_inside
var asked_normal := Vector2.ONE


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	for ray in others:
		if ray != null and ray.is_colliding():
			looks += 1
	if ticks == 10:
		fell = down.get_collision_point()
		fell_normal = down.get_collision_normal()
		fell_on_floor = down.get_collider() == ground
		through = $Through.get_collision_point()
		$Through.exclude_parent = false
		$Through.force_raycast_update()
		own = $Through.get_collision_point()
		own_is_self = $Through.get_collider() == self
		far = masked.get_collision_point()
		masked.collision_mask = 1
		masked.force_raycast_update()
		near = masked.get_collision_point()
		side = $Side.get_collision_point()
		$Side.collide_with_areas = true
		$Side.collide_with_bodies = false
		outside = inside.is_colliding()
		inside.hit_from_inside = true
		was_off = $Off.is_colliding()
		$Off.force_raycast_update()
		forced = $Off.is_colliding()
		var space := get_world_2d().direct_space_state
		var query := PhysicsRayQueryParameters2D.create(Vector2(0, 5), Vector2(0, 2000))
		var past := space.intersect_ray(query)
		if past:
			asked_past = past.position
		var inner := PhysicsRayQueryParameters2D.create(Vector2(0, 5), Vector2(0, 2000))
		inner.hit_from_inside = true
		var met := space.intersect_ray(inner)
		if met:
			asked_within = met.position
			asked_normal = met.normal
	if ticks == 12:
		if $Side.is_colliding():
			zone = $Side.get_collision_point()
			zone_is_met = $Side.get_collider() == area
		within = inside.is_colliding()
		within_normal = inside.get_collision_normal()
	if ticks == 20:
		position = Vector2(200, -40)
		stale = down.get_collision_point()
		down.force_raycast_update()
		moved = down.get_collision_point()
	if ticks == 30:
		down.target_position.y = 10.0
		down.force_raycast_update()
		short = down.is_colliding() or down.get_collider() != null
		kept = down.get_collision_point()
	if ticks == 40:
		$Through.enabled = false
		turned_off = $Through.is_colliding()
	if ticks > 40:   # 300 pixels a second down, through FloorB
		if not caught and down.is_colliding():
			caught = true
			caught_at = down.get_collision_point()
		position.y += 5.0
