class_name BigTerrain
extends Terrain

# A child that writes again a helper the worker calls: a BigTerrain node's `build_heights` is its own worker, Terrain's
# copied as BigTerrain's, which calls this `height_at`

var rough := 2.0
var _roughness := 0.0
var _asked := false


func height_at(x: int, z: int, world_seed: int) -> float:
	return float(x + z + world_seed) * 2.0


# Written again, and started here: BigTerrain's own worker, whose priority Terrain's `_ready` sets (a BigTerrain node
# runs that line too)
func roughness(world_seed: int) -> float:
	return float(world_seed) * 2.0


func _process(delta: float) -> void:
	super(delta)
	if _asked:
		return
	_asked = true
	_roughness = await Simulated.worker(roughness, 7)
