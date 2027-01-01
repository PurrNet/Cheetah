## Whether an animated node may be on a screen. One that isn't has its bones as the last tick left them instead of in every
## frame (Animator.Animated.unseen), and its looks aren't played (animator_looks.gd). Godot's own notifiers tell, so nothing
## is asked each frame.
extends RefCounted

const WAIT := 3   # How many frames Godot has to find one that came

var on := true              # It may be
var left := WAIT
var _notifier: Node = null  # Godot's VisibleOnScreenNotifier3D or 2D, where what the node shows has a size to ask of


func _init(node: Node) -> void:
	if node is Node3D:
		_notifier = _around_3d(node as Node3D)
	elif node is Node2D:
		_notifier = _around_2d(node as Node2D)
	if _notifier != null:
		_notifier.name = "PurrOnScreen"
		node.add_child(_notifier, false, Node.INTERNAL_MODE_BACK)


## A frame was shown. Whether that changed what it is
func look() -> bool:
	if left > 0:
		left -= 1
		return false
	var now: bool = not is_instance_valid(_notifier) or _notifier.call(&"is_on_screen")
	if now == on:
		return false
	on = now
	return true


func end() -> void:
	if is_instance_valid(_notifier):
		_notifier.queue_free()


# A box of all it shows and of its bones at rest, and half as large again on every side, for what it does with its limbs
static func _around_3d(node: Node3D) -> VisibleOnScreenNotifier3D:
	var box := AABB()
	var any := false
	for it: Node in node.find_children("*", "VisualInstance3D", true, false):
		var one := _place(node, it as Node3D) * (it as VisualInstance3D).get_aabb()
		box = box.merge(one) if any else one
		any = true
	if not any:   # (code may draw it in its own way)
		return null
	for rig: Skeleton3D in node.find_children("*", "Skeleton3D", true, false):
		var place := _place(node, rig)
		for bone in rig.get_bone_count():
			box = box.expand(place * rig.get_bone_global_rest(bone).origin)
	var notifier := VisibleOnScreenNotifier3D.new()
	notifier.aabb = box.grow(box.get_longest_axis_size() * 0.5)
	notifier.layers = 0xFFFFF   # Any camera's
	return notifier


static func _place(node: Node3D, under: Node3D) -> Transform3D:
	var place := Transform3D.IDENTITY
	while under != null and under != node:
		place = under.transform * place
		under = under.get_parent() as Node3D
	return place


# ...and in 2D, where what draws itself is asked its size only if it has one to tell
static func _around_2d(node: Node2D) -> VisibleOnScreenNotifier2D:
	var box := Rect2()
	var any := false
	for it: Node in [node] + node.find_children("*", "CanvasItem", true, false):
		var own := Rect2()
		if it is Sprite2D:
			own = (it as Sprite2D).get_rect()
		elif it is AnimatedSprite2D:
			var art := it as AnimatedSprite2D
			var frame := art.sprite_frames.get_frame_texture(art.animation, art.frame) if art.sprite_frames != null and art.sprite_frames.has_animation(art.animation) else null
			if frame == null:
				return null
			own = Rect2(art.offset - (frame.get_size() * 0.5 if art.centered else Vector2.ZERO), frame.get_size())
		elif it is Polygon2D:
			for point in (it as Polygon2D).polygon:
				own = own.expand(point + (it as Polygon2D).offset) if own.has_area() else Rect2(point + (it as Polygon2D).offset, Vector2(0.01, 0.01))
		elif it is Control:
			own = Rect2(Vector2.ZERO, (it as Control).size)
		elif not it.get_class() in ["Node2D", "Bone2D", "Skeleton2D", "Marker2D", "RemoteTransform2D", "CollisionShape2D", "CollisionPolygon2D", "RayCast2D", "ShapeCast2D"] \
				and not it is CollisionObject2D or it.has_method(&"_draw"):
			return null
		if not own.has_area():
			continue
		var place := Transform2D.IDENTITY
		var at := it
		while at != node and at is CanvasItem:
			place = (at as CanvasItem).get_transform() * place
			at = at.get_parent()
		box = box.merge(place * own) if any else place * own
		any = true
	if not any:
		return null
	var notifier := VisibleOnScreenNotifier2D.new()
	notifier.rect = box.grow(maxf(box.size.x, box.size.y) * 0.5)
	return notifier
