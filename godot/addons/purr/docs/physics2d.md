<!-- Written by the framework's docs tool from its shared page physics2d.md: edit that page and write it again, not this file. -->

# 2D physics

A 2D game's match has a 2D physics of its own (the Box2D package): bodies that move in x and y and turn about z,
the same on every machine, rolled back and replayed with the match, and checked every tick. Bodies, colliders,
queries, touches, joints and layers are what they are in [3D physics](physics.md), with 2D's shapes: boxes, circles,
capsules, polygons and edges. This page says what 2D has of its own.

You make the bodies with Godot's 2D nodes, as for [3D](physics.md): extend `SimulatedRigidBody2D`,
`SimulatedAnimatableBody2D`, `SimulatedCharacterBody2D` or `SimulatedArea2D`, add `CollisionShape2D` and
`CollisionPolygon2D` children, and set the Inspector as usual. Plain `StaticBody2D` and `TileMapLayer` nodes of your
main scene are in the match by themselves. A game has 2D physics or 3D, not both. **Distances are pixels, as in
Godot**: 100 pixels are a meter, and gravity is the project's 2D gravity (980 pixels a second squared, downward). A
place and a rotation are Godot's, y down.

Choose the script base by how the object moves and which signals it needs.

| Script base | Move it in a simulated tick | `body_entered` and `body_exited` |
|---|---|---|
| `SimulatedRigidBody2D` | Set `linear_velocity` or `angular_velocity`, or push it with `apply_central_impulse()` | Yes |
| `SimulatedAnimatableBody2D` | Set `position` and `rotation` | No |
| `SimulatedCharacterBody2D` | Set `velocity` and call `move_and_slide()` | No. Inspect slide collisions after the move |
| `SimulatedArea2D` | Set `position` to move the detection zone | Yes |

For a pinball flipper, change the animatable body's `rotation` each tick. Its moving shape can push the
ball. To give the ball an extra kick, hear `body_entered` on the rigid ball and apply the impulse
there when the other body is a flipper.

A `SimulatedRigidBody2D` uses the Inspector's **Mass** in physics. Unlike a `SimulatedRigidBody3D`,
its simulated methods can't read `mass` or `self.mass` (PGD0018). To compute a force from an
acceleration, declare `@export var pod_mass := 1.5` and use `apply_central_force(accel * pod_mass)`.
Set **Mass** to 1.5 too. These values are independent, so update both when tuning the body.

## Bodies and colliders

```gdscript
class_name Jumper
extends SimulatedRigidBody2D

var wants_to_jump := false


#@simulate
func _jump(_delta: float) -> void:
	if wants_to_jump:
		apply_central_impulse(Vector2.UP * 500.0)
```

### What the match takes of Godot's 2D nodes

| In Godot | In the match |
|---|---|
| A script that extends `SimulatedRigidBody2D`, `SimulatedAnimatableBody2D`, `SimulatedCharacterBody2D`, `SimulatedArea2D` | A dynamic body, a kinematic one, a character (A character, below), a trigger |
| `RigidBody2D`, `AnimatableBody2D`, `StaticBody2D`, `CharacterBody2D` with no script or a plain one; a frozen `RigidBody2D` | Dynamic, kinematic, static, a character nothing moves; static or kinematic by its **Freeze Mode**: moved by its place, a kinematic one goes there over the step and pushes what is in its way. One that moves is shown by its node |
| `RectangleShape2D`, `CircleShape2D`, `CapsuleShape2D` | A box, a circle, a capsule |
| `ConvexPolygonShape2D`, `CollisionPolygon2D` in Solids mode | A polygon: a concave outline cut into convex pieces, each over 8 points a fan of polygons |
| `ConcavePolygonShape2D`, `SegmentShape2D`, `CollisionPolygon2D` in Segments mode | A segment each, the last back to the first for a polygon's outline |
| A second shape of a kind | One more part of the body |
| The node's scale and the shape's | In the points: a box's size by each axis, a circle's radius by the larger, a capsule's by x |
| A `StaticBody2D`, `AnimatableBody2D`, `Area2D` or `TileMapLayer` under a node that moves, turns or is scaled | It goes with it, as [in 3D](physics.md#a-body-under-a-node-that-moves). A `RigidBody2D` or a `CharacterBody2D` goes its own way |
| The body's **Mass** | Spread over its solid shapes by their area |
| **Linear** and **Angular Damp**, Combine or Replace | The project's default (0.1 and 1) plus the body's, or the body's |
| **Linear** and **Angular Velocity**, **Gravity Scale**, **Lock Rotation**, **Continuous CD**, **Can Sleep** off, **Sleeping** | What it starts at, the same scale, no turn, swept against every body, never sleeps, starts asleep |
| A `PhysicsMaterial`'s **Friction**, **Bounce**, **Rough** and **Absorbent** (with none, a friction of 1) | The same, on each shape. Two bodies mix them [as in 3D](physics.md#moving-platforms-and-pushing-crates), which is Godot's way |
| A `TileMapLayer` whose TileSet has a physics layer | A static body of that layer and mask. Where the TileSet has several, it's still one body, and each tile's shapes have the layer and mask of theirs. Tiles whose one polygon is the whole square are one surface, so nothing catches on the seams between tiles that lie flat; every other tile's polygons are their own, turned and flipped as the cell is. Simulated code can change the tiles ([Tilemaps](tilemaps.md)) |
| A `StaticBody2D`'s or `AnimatableBody2D`'s **Constant Linear** and **Constant Angular Velocity** | The same: a conveyor belt or a turntable, which stays where it is and carries bodies and characters ([Conveyor belts](physics.md#conveyor-belts)) |
| A tile's **Linear Velocity** in its TileSet | The same: what's on such tiles is carried along. A tile's **Angular Velocity** does nothing, and is said (PGD0092) |
| **One Way Collision**, on a shape or a tile's polygon | A one-way shape (One-way platforms, below) |
| **Collision Layer** and **Collision Mask** | The same, met by Godot's rule, as in [3D](physics.md) |

A rigid body's own code reads and sets `linear_velocity`, `angular_velocity`, `rotation` and its place, pushes it by
`apply_central_impulse`, `apply_impulse(j, at)`, `apply_central_force`, `apply_force(f, at)`, `apply_torque` and
`apply_torque_impulse` (a force lasts the tick's step, as Godot's), and sets its layers as in 3D. In C# they are
`LinearVelocity`, `ApplyCentralImpulse` and the others. Another node's rigid body is pushed the same way. `at` counts from
the body's origin along the world's axes, and the push turns the body about its center of mass, as in Godot.
Drive an animatable body by its position and rotation. Its motion during the physics step can push rigid bodies
and carry them by friction. A crate can slip as the platform accelerates or reverses. Let friction move the crate
instead of adding the platform's displacement to it each tick. The platform has no rigid body velocity or impulse members.

**Refused, each with what to do:** a `WorldBoundaryShape2D` (PGD0087: a floor as wide as the level does it), a
`SeparationRayShape2D`; a body's own center of mass (Custom) or inertia, a **Constant Force** or **Torque** (PGD0092); a force or impulse on another class,
or with arguments that aren't Godot's (PGD0094); `transform` or `scale` of a body, and a
character's `linear_velocity` (PGD0015); a joint of another class, a spring of no stiffness or between bodies none of
which moves, a pin's limit whose lower is above its upper (PGD0075); a joint whose Node A or B isn't a body (PGD0076); a 3D query or shape in a 2D game (PGD0077,
PGD0089); a game with 2D bodies and 3D ones (PGD0091; PGC0002 in C#).

**Left out, each with a warning** (PGD0092): an `Area2D`'s **Gravity** or **Damp Space Override**: keep what enters and leaves
a `SimulatedArea2D` in a list, and push each from its tick. A `PinJoint2D`'s **Softness**: a pin is stiff in the match, so use a `DampedSpringJoint2D` for a soft one.
Any other setting you changed that does nothing in the match, such as **Collision Priority** or a joint's **Bias**. A rigid body's **Custom Integrator**: gravity and damping still move it, so where its script does those, set its Gravity
Scale to 0 and both its Damp Modes to Replace. A body an `AnimationPlayer` moves stays where the scene has it: move it from
its own script's tick. A plain script, its own or that of a node it's under, doesn't move it either: make that script
simulated.

## One-way platforms

A one-way platform lets a body jump up through it from below and stands it on top. One that stops inside it falls
back through. What a touch was let through is part of the match, so a rollback in the middle of a jump plays it again
the same, and the platform moves and turns with its body.

Tick **One Way Collision** on a `CollisionShape2D`, a `CollisionPolygon2D` or a tile's polygon: the shape is solid
from its node's -Y (against its direction, as Godot 4.7 has it), and lets bodies through from below and from the
sides. A character's moves and the queries pass through one-way shapes as bodies do. **One Way Collision Margin** isn't
read: the match's physics holds a touch off in its own way.

## Joints

Add Godot's 2D joints to your scene. Set Node A and Node B to bodies in that scene, or leave one empty to
anchor the other body to the world. The build reads the joints and their settings from the scene. To bring
in a joint during play, instantiate a packed scene with a simulated root containing the joint and its bodies. A joint goes with
the simulated node it's under: free that node, and what hung from it falls. One under a body it joins goes with that body
alone, and a `RigidBody2D` isn't freed with what it's under, except with the root of a scene your code made: free the body
itself. In a C# match with [`shards`](settings.md), a joint goes with no node. Other than that, simulated code can't add,
remove or retarget an individual joint on existing bodies.

| Joint | In the match |
|---|---|
| `PinJoint2D` | A hinge where the pin is, with its **Angular Limit** and **Motor** |
| `GrooveJoint2D` | Body B slides along the joint's y, from 0 to the **Length**, its anchor at the **Initial Offset** along it |
| `DampedSpringJoint2D` | A spring from the joint on A to **Length** along its y on B: its **Rest Length**, **Stiffness** and **Damping**, sprung as stiffly as Godot's for the bodies' masses |

## Queries

```gdscript
class_name Stomper2D
extends SimulatedRigidBody2D

var grounded := false
var stomped := false


#@simulate
func _look(_delta: float) -> void:
	var space := get_world_2d().direct_space_state
	var query := PhysicsRayQueryParameters2D.create(position, position + Vector2.DOWN * 110.0, 1)
	query.exclude = [self]
	var hit := space.intersect_ray(query)
	grounded = not hit.is_empty()
	if grounded and hit.collider is Jumper:
		stomped = true
```

Rays and shape queries are 3D's ([Queries](physics.md)) with 2D's names: `get_world_2d().direct_space_state`,
`PhysicsRayQueryParameters2D`, `PhysicsShapeQueryParameters2D` with a `CircleShape2D`, `RectangleShape2D` or
`CapsuleShape2D` made in the function, and a `transform` of `global_transform` or `Transform2D(angle, at)` (in C#
`GetWorld2D().DirectSpaceState`, `IntersectRay`, `IntersectShape`), and `cast_motion` (`CastMotion`) with a `motion` set. A shape made with no size has Godot's: a circle of
radius 10, a rectangle 20 by 20, a capsule of radius 10 and height 30. A ray passes by what it
starts in, unless you set `hit_from_inside = true` (`HitFromInside`): then it meets that where it starts, with a normal of zero.

A `RayCast2D` node under your object works as [a `RayCast3D` does](physics.md#a-raycast3d-node). It passes by the body it's
right under and what it starts in, unless you turn `exclude_parent` off or `hit_from_inside` on.

`test_move(from, motion)` and `move_and_collide(motion, true)` (`TestMove`, `MoveAndCollide(motion, testOnly: true)`
in C#) say what a `SimulatedRigidBody2D` or `SimulatedCharacterBody2D` would meet, and move nothing
([What a body would meet](physics.md#what-a-body-would-meet)).

## Layers

A 2D body's **Collision Layer** and **Collision Mask** are read and set as in [3D](physics.md): `collision_layer`,
`collision_mask`, `set_collision_layer_value` and `set_collision_mask_value` (in C# `CollisionLayer` and the others).

One `CollisionShape2D` or `CollisionPolygon2D` goes off and on by its `disabled`, as in 3D
([A collider turned off](physics.md)), and a shape is resized and moved by its `shape.size`, `shape.radius` and
`position` ([A collider's size](physics.md)).

## Touches

```gdscript
class_name Pickup
extends SimulatedArea2D

var taken := false


#@on(body_entered)
func _entered(body: Node2D) -> void:
	if body is Jumper and not taken:
		taken = true
		queue_free()
```

A `SimulatedRigidBody2D` or `SimulatedArea2D` hears `body_entered(body)` and `body_exited(body)` by `#@on(body_entered)`
and `#@on(body_exited)`, as in 3D: once for each other body, however many shapes the two have. An `Area2D` with no
script is in the match only where a simulated field is set to it. Its **Monitoring** works as in 3D, and **Monitorable**
does nothing, as no area hears another.

## A character

Extend `SimulatedCharacterBody2D`, set `velocity` and call `move_and_slide()`, as Godot's platformer template does:

```gdscript
class_name Platformer
extends SimulatedCharacterBody2D


#@simulate
func _move(delta: float) -> void:
	if not is_on_floor():
		velocity += get_gravity() * delta
	if Input.is_action_just_pressed("ui_accept") and is_on_floor():
		velocity.y = -400.0
	velocity.x = Input.get_axis("ui_left", "ui_right") * 300.0
	move_and_slide()
```

It moves as a 3D character does ([A character](physics.md)): its one rectangle, circle or capsule is cast along
`velocity * delta` and slid along what it met, up to **Max Slides** times; a floor, a wall or a ceiling by **Floor Max
Angle** against **Up Direction**; put back down within **Floor Snap Length**; carried by what it stands on, and keeping
that speed as it jumps off (`get_platform_velocity()`), or not, by **Platform On Leave**. `get_gravity()` is the project's 2D gravity, whatever an area
sets. `is_on_floor()`, `is_on_wall()`, `is_on_ceiling()` and their `_only` forms, `get_floor_normal()`,
`get_wall_normal()`, `get_slide_collision_count()`, `get_slide_collision(i)`,
`get_last_slide_collision()` (a `KinematicCollision2D`), `get_real_velocity()`, `get_last_motion()` and
`move_and_collide(motion)` work as in Godot, `move_and_collide(motion, true)` and `test_move(from, motion)` try a move
without making it, and so does **Floating** motion mode. As in Godot, it doesn't push the bodies it walks into: give what
it slid into an impulse, as [in 3D](physics.md#moving-platforms-and-pushing-crates).

A collision's `get_collider_velocity`, `get_depth`, shapes and ids, and `move_and_collide`'s margin and recovery, are
refused (PGD0093), as are `move_and_slide()` and the others on another class, and a character whose shape isn't one
rectangle, circle or capsule. **Constant Speed**, **Block On Wall**, **Slide On Ceiling**, **Wall Min Slide Angle** (but in
Floating) and the platforms' **Floor** and **Wall Layers** do nothing in the match; the build warns where one isn't Godot's
default (PGD0092).

## Hitting what a player saw

As in [3D](physics.md): keep a history of the bodies that can be shot, and cast the shot in the world as its owner saw
it. Bodies with no history stay solid, so a shot can't pass through walls.

```gdscript
class_name Gunner
extends SimulatedRigidBody2D

var hit_x := 0.0


#@simulate
func _fire(_delta: float) -> void:
	var space := Simulated.rewind_2d()
	if space == null:
		return                                  # too long ago, or Max Rewind is 0
	var ray := PhysicsRayQueryParameters2D.create(position, position + Vector2.RIGHT * 5000.0)
	ray.exclude = [self]
	var shot := space.intersect_ray(ray)
	if shot:
		hit_x = shot.position.x
```

Set **Project Settings > Cheetah > Max Rewind**, and tick **Rewind** in the Inspector of each
`SimulatedRigidBody2D`, `SimulatedAnimatableBody2D` or `SimulatedCharacterBody2D` that can be shot (or set
`rewind = true` in its code). `Simulated.rewind_2d()` is `null` where the view time is too long ago.

## Where it behaves differently from Godot

- **100 pixels are a meter** to the match's physics, whose slop (half a pixel), speeds at rest and greatest speed are
  a meter's. A Godot 2D game's bodies are tens of pixels, which suits it.
- **A character with a box shape keeps a pixel** from what it stands on and walks into, and a round one touches it, where
  Godot's keep their **Safe Margin** (0.08); a character that starts in something first goes the shortest way out, half
  of it a tick.
  Movement meets the character's own collision mask, as code changes it too.
- **Moving a lift by writing its position** places it at the next position each tick. Rigid cargo can slip
  through a thin lift if the lift moves farther each tick than the solver can push the cargo out. Try a
  thicker platform or less travel per tick. Continuous collision detection on the cargo cannot reconstruct
  the lift's path between position writes. Test the load separately from a character riding the lift.
- **A falling body is a little behind Godot's**: it has Godot's speed, but the physics takes four steps a tick. After 2
  seconds it's 12 pixels less far, whatever its Linear Damp.
- **A body's center of mass is where its shapes are**, as Godot's Auto.
- **A `TileMapLayer`'s tiles are one surface only where a tile's one polygon is its whole square**, in a square TileSet;
  slopes and isometric and hexagonal sets' tiles are each their own. In a game whose simulated code
  uses a layer, all that touch are one ([Tilemaps](tilemaps.md)). Whole-square one-way tiles are merged along a row.
- **A 2D node's `hidden` signal** is sent as the entity goes, as the 3D bases' is; Godot also sends it as the node is
  hidden.
- **The runner freezes each `RigidBody2D` it shows** and sets each node's place from its body.
