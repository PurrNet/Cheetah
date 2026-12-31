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

What's in the way for a while, a door that shuts or a crate that's pushed about, is an `Obstacle` (`obstacle.purr`): a box, a round
one, a ball or an outline, on any object and at any turn.

```purr
SetObstacle(door, Obstacle { size = float3(2, 3, 0.2), carves = true });
...
obstacle.enabled = !open;
```

- One that `carves` cuts a hole in every ground it's over, just as it is from above and wider by the radius of those who walk there
  (`SetGround` takes a `radius` and a `height` for ground made in code). It's cut in the tick it's there, switched on or
  changed in, after `ObstacleStages.Cut`, and once it stands still where it moves.
- Whoever's way led through it finds another, and who had none finds it as it opens, a few in each tick. With `way.repaths` off
  they don't by themselves: `way.route.stale` says that they should, and one
  that's told where to go does. (A Walker, which may be told in every tick, does as that's another place.)
- One that has no hole is gone around, by its exact outline, by all who go around each other, but not by the
  object it's on or one above that.
- A tick that changes an obstacle runs before `ObstacleStages.Cut`, and one that asks for a way after it, so that knows of this
  tick's holes, in the first tick too. One that does both runs before it, and sees its own change a tick later.
- Code that moves the object an obstacle is on says that it's before: `[Tick, Before(ObstacleStages.Cut)]`. Its hole may else
  come a tick later.

A whole region that was baked is closed by its area: `SetLayers(on, index, area, 0)`, and with the bits it's walked by it's open
again. Whoever is on it walks off it, and whoever's way led over it finds another, as with a hole.

A jump, a ladder, a teleporter or a dock is a `Link` (`link.purr`): a way from a place on one ground to a place on another, or on the
same one. Paths go over it where that's the cheapest way, from any ground to any other.

```purr
SetLink(ladder, Link { info = LinkInfo { start = float3(0, 0, 0), end = float3(0, 3, 1) } });
SetLinks(level, [ // all that `level` has from code, in place of those it had. None takes them away
    LinkInfo { start = float3(4, 3, 0), end = float3(6, 0, 0), bothWays = false },
    LinkInfo { start = float3(9, 0, 2), endOf = ferry, width = 3 }
]);
```

- Its ends are in its object's space and go with it: with `follows` off they stay until `UpdateLink`. `startOf` and `endOf` have an
  end where another object is, so a gangway joins a dock and a ferry that both move.
- An end joins the nearest ground within `reach` of it, 1 m unless it says else: all round it, or with a `rise` beside it, and that far
  above or below. With `startFalls` and `endFalls` an end comes down on what's under it. One that joins nothing for 2 s says so, with how far
  the ground is. The edge of a wide link has to be over ground.
- A metre of it costs `cost`, or what one of its `area` does, and `entering` once. Who has none of the bits of its `mask` doesn't take it.
- `enabled` switches it off and on. `CloseLink(link)` closes it too, which works on one a bake made, and `CloseLink(link, false)` opens it.
  Whoever is on it goes on to its other end, and whoever's way led over it finds another, a few in each tick, and stops where it begins until then.
  Whoever has a whole way already keeps it when one comes on.
- Ask for a way after `ObstacleStages.Cut`, and change links before it: they're joined there, in the tick they change in.

Those who walk go over them by themselves:

- An `Agent` crosses at its own speed, straight from one end to the other, and nobody slows it or turns it there. With `single` on, one goes
  over at a time: the first of those who stand where it begins, whichever way they go. `OnLink(agent)`, `LinkOf(agent)` and
  `NextLink(agent)` say which it's on and which comes next. With `crossesLinks` off it stands where the link begins, and the game's code
  moves its object as it likes, then says `CompleteLink(agent, this)`: it's at the other end, and walks on.
- A `Follower` is told `WaypointReached` and then `LinkReached` where one begins, once, with the link in `overLink`. `NextPlace` is the other
  end then, until it's there.
- A `Walker` that a game leads itself asks `LinkCame(way, out var by)` after `Heads`: true once for each link it comes to, to jump to
  `by.to` or just walk on. `Heads` leads it straight there. Say with its `stands` whether it's on the ground: one that comes down elsewhere finds its
  way from there.
- `LinkBusy(link)` is whether an agent or a follower is on it.

A path costs about as much to find as with no links, and up to half as much again among a thousand of them. Links that cost less than
walking as far, as a teleporter does, take longer: about twice as long with fifty of them, and four times with a thousand. A thousand
at rest cost a quarter of a millisecond a tick. A game that names no link has none of this in it.

The holes are cut by `cut.purr`, which works by itself too:

```purr
Cut(ground, holes, cut); // `cut.mesh` is walked instead of `ground`
```

- A `Hole` is an outline seen from above and two heights. The ground between them isn't walked there, or is of another `area`.
- `cut` is a `CutGround` that's kept. Cutting again after a hole moved does again only what's near it, and comes to the same as
  cutting all of it at once, so whoever joins late has the same ground.
- A mesh is of ground an agent's middle can be on: cut `Grown(outline, radius)`, and nobody walks into what's there.
- Keep the ground in another object than its `CutGround`: in one, the whole of it is copied each time.

The [developer pages](https://purrnet.dev/docs/cheetah/world/navigation) say what it does in each engine.
