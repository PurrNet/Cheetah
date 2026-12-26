class_name Keeper
extends SimulatedIdentity

# A data class goes to a worker with its values, and one that holds a node has more than those (PGD0109)

class Post:
	var at := 0
	var guard: Keeper

var posts := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	posts += 1


func _process(_delta: float) -> void:
	print(await Simulated.worker(place, Post.new()))
	print(await Simulated.worker(first, 1))


func place(post: Post) -> int:
	return post.at


func first(at: int) -> Post:
	var made := Post.new()
	made.at = at
	return made
