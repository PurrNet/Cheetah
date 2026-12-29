# Navigation

Paths over a walkable surface of triangles, in namespace `Navigation`: the nearest point on it, A* and the funnel for
a path's corners, a ray along the surface, areas a path leaves out or pays more to cross. The surface is made in code, or is
the one an engine's editor baked for the match's scenes. Ordinary Purr; the same corners on every machine.

```sh
purr add navigation
```

Who walks it is in the same package, and in a game only where its code names it:

- `Agent` walks its own object to a goal, as Unity's NavMeshAgent does: `SetDestination(agent, this, target)`.
- `Follower` keeps a path up and says where to go next, and code moves its object, as Godot's NavigationAgent3D does.
- `Walker` is the path alone, for one whose object something else walks.

They go around each other (`avoidance.purr`). Each is seen by the others as it is before anyone moves in a tick, so the order they're
worked out in changes nothing:

- An `Agent` does so by itself, as well as its `avoidance` says: from `Low`, which looks 1 s ahead at the nearest 3, to `High`,
  2 s at the nearest 10. With `None` it only keeps from standing in others. It goes around none whose `priority` is worse than its
  own, and one with nowhere to go steps aside for those who come its way. A crowd that's sent to one place keeps moving around it:
  send each to a place of its own.
- A `Follower` does with `avoids` on: code says how it wants to go with `SetVelocity(follower, velocity)`, and moves its object by
  `follower.safe` after `AvoidanceStages.Solve`.
- One that other code moves has an `Avoider`, whose `seen` that code keeps up to date:
  `velocity = Around(avoider, this, wish, time.delta)`. With a walker, `Around(avoider, way, this, wish, time.delta)`, it isn't
  pushed off the ground either.

The [developer pages](https://purrnet.dev/docs/cheetah/world/navigation) say what it does in each engine.
