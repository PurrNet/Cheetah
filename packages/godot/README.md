# Godot

What Godot's nodes do in the match, for both of its languages: the addon's lowering of GDScript and of C# call it, and
write none of it themselves. `math.purr` is Godot's math where Purr's `Math` has none or another rule, `csharp.purr`
what GodotSharp works out otherwise than the engine, `rects.purr` `Rect2`, `Rect2i` and `AABB`, `input.purr` a stick's
part of an action, `filters.purr` Godot's collision layers over Box's filters, `shapes.purr` a collision shape turned off
and on, `rays.purr` a `RayCast2D` or `RayCast3D` node, `scenes.purr` where the bodies of a scene code spawns are,
`process.purr` a node turned off by its `process_mode`, `pushes.purr` a rigid body pushed at a place, `frozen.purr` a
frozen `RigidBody2D` that code moves, `obstacles.purr` a `NavigationObstacle3D` over the navigation
package's `Obstacle` and a `NavigationRegion3D` that's switched, `links.purr` a `NavigationLink3D` over its `Link`, `character2d.purr` and `character3d.purr` a `CharacterBody2D` and `3D` over Box2D and Box3D, each there in a game
built with that package, `tests.purr` `test_move` and `move_and_collide` as a test, of a body that isn't a character.

What only some games ask of a character is there in a game whose own Purr names it, and no other carries it: `slid`,
`realVelocity`, `lastMotion`, `floating` (with `wallMinSlide`), `meets`, and `off` by `MovesBy`.
