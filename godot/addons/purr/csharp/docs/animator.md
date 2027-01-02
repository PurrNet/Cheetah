<!-- Written by the framework's docs tool from its shared page animator.md: edit that page and write it again, not this file. -->

# Animation the match depends on

Most animation is only looks: play it from this machine's code with the engine's own animation, and nothing changes
(see [What only this machine shows](views.md)).

Use a `PurrAnimator` when the match depends on the animation: a sword that hits at a certain frame, a hand bone that
holds a hitbox, a step that moves the character. It runs the state machine inside the match. It is rolled
back and replayed with the match, it follows the match's time scale, and the bones on screen follow the match's pose.

## Setting it up

1. Under your simulated node, add an `AnimationPlayer`, an `AnimationTree` and a `PurrAnimator`, all as direct
   children. Add the `Skeleton3D` there too if the bones matter. `PurrAnimator` is a node of the addon's, in the
   **Add Child Node** dialog.
2. Build the states in the `AnimationTree`, as a state machine (`AnimationNodeStateMachine`), with 1D and 2D blend
   spaces if you need them. Each animation plays as its node says: **Play Mode**, **Loop Mode** (Ping-Pong too) and
   **Custom Timeline**. A state named `Any` holds the transitions that can start from every state.
3. Transitions can use advance conditions, **Switch Mode: At End** and advance expressions that compare parameters:
   `speed > 2 and not crouched`. Anything else in an expression is an error that says what to write. Work it out in your
   script and set a parameter to it. Set **Advance Mode: Auto** on each: as in Godot, one left at Enabled isn't taken by
   itself, and the match has no `travel()`, so use `play` or `cross_fade` from code. An At End
   transition starts its **Xfade Time** before the animation ends. A looping animation only has an end with
   **Break Loop At End** on, as in Godot.
4. In the `PurrAnimator`'s Inspector, **Blend Parameters** names the parameter each blend space reads
   (`{"Move": "Speed"}`: the `Move` state blends by `Speed`). A 2D one reads two, across then up: `{"Strafe": "x,y"}`.
   **Triggers** lists the parameters that reset once a transition uses them (those your code sets with a trigger call
   are added for you).

Godot's own playback is turned off for these nodes, and the bones follow the match. A blend space's animations go on as its
**Sync Mode** and **Blend Mode** say. For a walk and a run of different lengths, set Sync Mode to **Cyclic Mutable** (Godot 4.7
and later), which keeps their steps together.

**What else an animation changes** shows on every machine as Godot's `AnimationTree` shows it: a sprite's frame, a colour, a
light, a blend shape. Simulated code can't read it. Sounds don't play this way: start them on a
[Call Method key](#clip-events).

**To move the node by its animation**, choose the root bone's track in the `AnimationTree`'s **Root Motion > Track**, and
turn on the `PurrAnimator`'s **Apply Root Motion**. A plain node and a body move as the bone does, and a
`CharacterBody3D` walks: floors and walls still stop it.

**To put a hitbox on a bone**, add a `BoneAttachment3D` to the `Skeleton3D`, choose its bone, and put an
`AnimatableBody3D` with its shape under it. A ray in simulated code meets it where the match has the bone.

**To turn a hitbox on for part of a swing**, animate its `CollisionShape3D`'s **Disabled**, as you would without Cheetah, or its
`Area3D`'s **Monitoring**. An animation can move the shape and change its size too. It has to be on for at least one tick to hit
anything, and the build tells you where it isn't.

**Give your `RESET` animation the same track**, with **Disabled** on. An `AnimationTree` is **Deterministic** unless you turn that
off: what an animation doesn't set goes back to `RESET`'s value, or to 0 without one, and the hitbox is on.

**An animation can set fields of your simulated node**: numbers, bools, enums, vectors and colors. Read them in a function that
runs [after the animation](#move-a-bone) to get this tick's value.

**In 2D**, the steps are the same, and the bones are the nodes your animations move: the `Bone2D`s of a `Skeleton2D`, or
plain `Node2D`s and `Sprite2D`s for a cutout character. Keep them under the simulated node. A hitbox is an
`AnimatableBody2D` with its shape, put under the limb. **Apply Root Motion** is for 3D, as Godot's own is.

## Driving it from simulated code

Set its parameters and read its state in the match, as you would with the engine's own animator:

```csharp
public struct SwingHit : IEvent { }

public partial class Automaton : SimulatedIdentity
{
    public float MoveSpeed;
    public bool SwingQueued;
    public bool Idle;
    public int SwingHits;

    [Command]
    public void Swing([Sender] PlayerID sender = default) => SwingQueued = true;

    [Simulate]
    void Drive(PurrAnimator anim)
    {
        anim.SetFloat("speed", MoveSpeed);
        if (SwingQueued)
        {
            anim.SetTrigger("swing");
            SwingQueued = false;
        }
        Idle = anim.GetCurrentAnimatorStateInfo(0).IsName("Idle");
    }

    // A Call Method key on the Swing animation that names SwingHit
    [On<SwingHit>]
    void OnSwingHit(SwingHit e)
    {
        SwingHits += 1;
    }
}
```

Take `PurrAnimator` as a parameter of a `[Simulate]` or `[On<T>]` method, or keep it in a field set with
`GetNode<PurrAnimator>("PurrAnimator")` when the node spawns. It has `SetFloat`, `SetBool`, `SetInteger`, `SetTrigger`,
`ResetTrigger`, `GetCurrentAnimatorStateInfo`, `GetNextAnimatorStateInfo`, `GetAnimatorTransitionInfo`,
`IsInTransition`, `Play`, `CrossFade` and layer weights. A state that `Play` or `CrossFade` starts shows its first frame
for that tick and moves on in the next.

### Reading it from this machine's code

A HUD, a sound or a `[View]` method asks the scene's node by name, as it is the addon's own, a GDScript one:
`GetNode("Hero/PurrAnimator").Call("get_float", "speed")`. It answers as the last frame showed the match's animator, where it
is in a blend included. It changes nothing of the match there, so a change (`set_float`, `play`) is left undone and an error
says so. Send a [command](commands.md) to ask the match for it.

## Clip events

A clip event runs a match event at a moment of an animation, on every machine, when the match's animation crosses it.
During forward playback the step includes its ending time. It includes its starting time only on entry.
On a looping clip, time zero and the clip's end are the same point. An event at either fires on entry at
zero and on each wrap. Put it at just one end to avoid sending it twice.

Playback carries rounding forward so a small error from adding one tick doesn't build up on each
loop. Events, poses and root motion use the same playback time. At 60 ticks per second, a marker
halfway through a one-second loop at normal speed fires on the 30th step, then every 60 steps.
Changing speed, blending or interrupting a state can change when a marker fires. For a beat that
must continue independently of the animation, schedule it by match tick.

A **Call Method** track key that names one of your `IEvent` structs sends it in the match, so its `[On<T>]` methods
run at that frame on every machine.

## Where a bone is

Put a `Marker3D` under a `BoneAttachment3D` of the `Skeleton3D`, and set a field to it. It needs no script. In simulated
code its global position and rotation are where this tick's pose has the bone.

In 2D, put a `Marker2D` under the limb, a `Bone2D` or a `Node2D`. The field can be set to the limb itself too, as a
`Node2D`.

```csharp
using Godot;
using PurrNet.Cheetah;

public partial class Shooter : SimulatedIdentity
{
    [Export] public Marker3D Muzzle;   // under the hand's BoneAttachment3D
    public Vector3 AimedFrom;

    [Simulate]
    void Aim()
    {
        if (Muzzle != null) AimedFrom = Muzzle.GlobalPosition;
    }
}
```

A method that reads one through a field runs after the animator step by itself, so you never write the order. Three
things to know:

- A method that also **sets the animator** (a parameter, a trigger) runs before the step, so there a bone is where the
  last tick had it. Read it in a second method.
- One that gets the bone by a **raycast or a search** isn't moved after the step. Read the `PurrAnimator` in it too,
  or order it after a method that does.
- **The animation places the bone every tick.** To move it yourself, see [Move a bone](#move-a-bone). An object that
  code gives another parent is off the skeleton, and stays where you put it.

### Move a bone

Set a field to the bone's `BoneAttachment3D`, and turn or move that in a function that runs after the animation. In 2D, set
it to the limb: a `Bone2D` or a `Node2D`. Neither needs a script. The bones and hitboxes under it go with it, in the match
and on every player's screen:

```csharp
using Godot;
using PurrNet.Cheetah;

public partial class Recoil : SimulatedIdentity
{
    [Export] public Node3D UpperArm;   // the bone's BoneAttachment3D
    [Export] public float Kick;        // radians

    [Simulate, After(Stages.Animation)]
    void Turn()
    {
        if (UpperArm != null) UpperArm.Quaternion = UpperArm.Quaternion * new Quaternion(Vector3.Back, Kick);
    }
}
```

- **Set it every tick.** Each tick starts from the animation again, so `+=` never adds up, and a bone you stop setting
  goes back.
- **Set the animator in another method.** One that does both runs before the animation, which then places the bone over
  what you set.

- **A node under the `BoneAttachment3D` or the limb**, such as a sword, isn't the bone: it stays where your code puts it on the bone, so you set it
  once.
- **`position` and `rotation`** in simulated code are relative to the nearest node above that is in the match: one with a
  simulated script, or one a simulated field is set to.

## Reach for a place

A hand that holds a ledge, a foot that stays on a step, a head that follows a player: give the `PurrAnimator` a place in
the world, and it turns the bones to get there. The match and every player's screen have the hand in the same place, and so
does a hitbox on it.

```csharp
using Godot;
using PurrNet.Cheetah;

public partial class Climber : SimulatedIdentity
{
    public Vector3 Ledge, Elbow, Watched;

    [Simulate]
    void Hold(PurrAnimator anim)
    {
        anim.SetIKPosition("RightHand", Ledge);
        anim.SetIKPositionWeight("RightHand", 1f);
        anim.SetIKHintPosition("RightHand", Elbow);   // where the elbow points
        anim.SetIKHintPositionWeight("RightHand", 1f);
        anim.SetLookAtPosition(Watched);
        anim.SetLookAtWeight(1f);
    }
}
```

- **Set it every tick.** A tick with no goal has the animation's pose again.
- **The weight** is how far the bone goes, from `0`, where the animation has it, to `1`. It starts at `0`, so a place with no
  weight does nothing. Move it over a few ticks to ease in and out.
- **Move first, then reach.** In a character that moves in the same method, set the place after the move.
- **Too far away**, the arm or leg is straight and points there.

- The name is the bone's in the `Skeleton3D`: the end of the limb, a hand or a foot. The two bones above it bend. A name
  the skeleton doesn't have is an error at your line.
- `SetIKRotation` and `SetIKRotationWeight` turn the hand or foot itself.
- The head that looks is the bone named `Head`. On a skeleton with another name for it, call `anim.SetLookAtHead("skull")`
  in the same tick.
- Bones named as Godot's humanoid profile has them (**Skeleton Profile Humanoid**, in the import settings' **Retarget**) let
  the look turn the spine and the eyes too, by the second and fourth weights of `SetLookAtWeight`.
- For only this machine's screen, add one of Godot's skeleton modifiers, such as `LookAtModifier3D`, under the `Skeleton3D`. It
  works on the pose the match gives.
- This is for 3D. In 2D, turn the limb itself ([Move a bone](#move-a-bone)).

## Bones and time

- **Bones**: every frame shows the match's pose, on its way from the last tick to this one as the body is. Hitboxes have the
  tick's own pose.
- **What you read of a bone** in simulated code is this tick's pose, with what your code moved ([Where a bone is](#where-a-bone-is)).
- **Time**: the `PurrAnimator` advances by the match's scaled tick length, so pausing the match (a time scale of `0`)
  freezes animations and clip events on every machine (see [The match clock](time-scale.md)).
