<!-- Written by the framework's docs tool from its shared page hints.md: edit that page and write it again, not this file. -->

# What the simulation takes of an object

Select one GameObject and look beside each component's menu in the Inspector. The **S** stays visible when
you collapse a component.

| Component header | Meaning |
|---|---|
| Blue **S** | The simulation uses this component. |
| Gray **S** | The simulation leaves something out. Hover over the Hierarchy dot in Edit mode for details. |
| No mark | Unity handles the component, or the simulation has no hint for it. |

For example, a crate with a `PurrRigidbody` has blue marks on its Transform, Box Collider and Purr Rigidbody.
Its Mesh Filter and Mesh Renderer have no marks. A Mesh Collider with no mesh gets a gray mark.

## Which components participate?

- The simulation uses scripts derived from `SimulatedIdentity`, generated simulation components and the
  Transform when the match places the object. A static floor can have a simulated Box Collider and an
  unmarked Transform.
- A Unity `Rigidbody` keeps its colliders in Unity's physics, including those on children. The same applies
  to physics under `UnityOnlyPhysics`.
- The marks are the same in Edit mode and in Play.

## Values in Play

In Play, the Inspector shows the match's current values in your simulated scripts' fields and in a `PurrRigidbody` or
`PurrRigidbody2D`, whether or not your own code reads them. Change one there and the match goes on with it, and its
`[OnChanged]` methods run. A body's **Info** shows its speeds and whether it sleeps. To change code instead, see
[Change a script while playing](testing.md#change-a-script-while-playing).

A component is gray where a change wouldn't reach the match:

- Your scripts and bodies, while another machine runs the match, or while a recording is showing. In a
  [Consensus room](consensus.md), see below. The Inspector says why, under the object's name.
- Colliders, joints and animators, always. They show what the game was built with. Change them outside Play.

In a Consensus room, a change goes to every player, and each machine makes it after the same tick, a moment later. It
works while everyone in the room plays in the editor. Once somebody joins with a build, the values are gray until they
leave. They're also gray while you pause the match on your machine.

A development build can join a room where values were changed. A release build can't, and says why. purrnet.dev can't
[check](check-match.md) such a match.

In Edit mode the Hierarchy has a separate dot beside each object that becomes an entity. Blue means the
object participates and amber means something was left out. Hover for details.

## Where it comes from

While the compiler downloads, the Inspector uses the component types it already knows. It refreshes the
marks when the compiler is ready. The last build supplies details such as which body a collider belongs to
and why a component was skipped. Unity reads those from `Library/Purr/objects.json`.

An object you added or changed since the last build (a new object, or another component the build reads) is answered
by its components alone until the next build. What only the build can
say is left unsaid until then. An object that shares its name with a sibling, or sits under one that does, is always
answered by its components alone.

## Turning it off

Project Settings > PurrNet Cheetah: **Hint in the Inspector** and **Mark in the Hierarchy**, each on by default.
They are this machine's own settings (kept in `UserSettings`), so turning one off changes nothing for anyone else.

## From the command line

`purr unity --kinds` reads names of Unity's components, a name a line, and prints as JSON what the build does with
each: simulated and what it becomes, Unity's, or not taken with why and what to do. The package's body, wheel and joints are
asked by their class's name (`PurrRigidbody`, `PurrWheelCollider`, `PurrHingeJoint`); Unity's own `Rigidbody`,
`WheelCollider` and joints are answered Unity's, with what the match's is. It reads no project and writes nothing:

```
echo PurrWheelCollider | purr unity --kinds
```
