<!-- Written by the framework's docs tool from its shared page animator.md: edit that page and write it again, not this file. -->

# Animation the match depends on

Most animation is only looks: play it from this machine's code with the engine's own animation, and nothing changes
(see [What only this machine shows](views.md)).

Use a `PurrAnimator` when the match depends on the animation: a sword that hits at a certain frame, a hand bone that
holds a hitbox, a step that moves the character. It runs the state machine inside the match. It is rolled
back and replayed with the match, it follows the match's time scale, and the bones on screen follow the match's pose.

## Setting it up

1. Select the model (`.fbx` or `.dae`) in the Project window. Under **Rig**, choose **Generic** or **Humanoid**,
   set **Avatar Definition** to **Create From This Model**, then **Apply**. Expand the model and look for its Avatar.
2. On the model instance, replace Unity's `Animator` with `PurrAnimator` (right-click > **Make Simulated**). On a
   prefab, its variants and the ones placed in your scenes keep what they changed.
   The simulated script that drives it can be on the same GameObject, or on the player above it (below). Assign the
   model's Avatar and your controller.
3. For a fighter you spawn from a prefab field, use **Unpack Completely** on the instance before saving it as a
   regular prefab if saving it directly would make a Prefab Variant. Keep the Avatar reference pointing to the model.

The exporter samples the hierarchy in the Avatar's asset. A loose Avatar has no hierarchy. An Avatar inside
the gameplay prefab itself is a local reference that the bake cannot follow. For a rig made in the editor,
save the bone hierarchy as a **separate model prefab**, add the Avatar made by `AvatarBuilder.BuildGenericAvatar`
to it with `AssetDatabase.AddObjectToAsset`, then save and reimport it. Assign that prefab's Avatar to the fighter.

For a timing clip you can make a simple model without an FBX. In an editor script, start with a temporary
GameObject called `model` with a child named `Arm`, a controller and a separate gameplay object with a
`PurrNet.Cheetah.PurrAnimator` called `animator`. Use a new asset path and import `UnityEditor` and `UnityEngine`.

```csharp
const string path = "Assets/MetronomeModel.prefab";
var avatar = AvatarBuilder.BuildGenericAvatar(model, "");
avatar.name = "MetronomeAvatar";
PrefabUtility.SaveAsPrefabAsset(model, path);
UnityEngine.Object.DestroyImmediate(model);
AssetDatabase.AddObjectToAsset(avatar, path);
AssetDatabase.SaveAssets();
AssetDatabase.ImportAsset(path);
animator.avatar = AssetDatabase.LoadAssetAtPath<Avatar>(path);
animator.runtimeAnimatorController = controller;
animator.applyRootMotion = true; // Enable this if the clips should move the object in the match.
```

In the Inspector, the same setting is **Apply Root Motion**. Leave it off for in-place playback.
Save the gameplay object in your scene or prefab. A constant position curve on `Arm` can set the duration
of a clip that only needs to send events. If you recreate the model, assign the Avatar again before saving.

For Generic clips, read each Transform path from the imported model root. For example, `Pelvis/Hand` needs a
child named `Pelvis` with a child named `Hand`. If the importer made `Pelvis` the root, the path is now `Hand`.
Every Transform path must exist, even if other bones move correctly. The empty path targets the root.
For example, an editor script can animate forward travel on a Generic clip with
`clip.SetCurve("", typeof(Transform), "m_LocalPosition.z", zCurve);`.
Rigs can share a clip when each has all the paths the clip animates. If a path is missing, choose the matching
Avatar, preserve the original hierarchy on import, or update the clip paths. Humanoid muscle animation uses
Unity's Avatar mapping.

**To put a hitbox on a bone**, add a collider to the bone's object, or to a child of it: `BoxCollider`, `BoxCollider2D` and
the others. It goes with the animation. It can be a part of the character's `PurrRigidbody` or `PurrRigidbody2D`, or
have one of its own that is kinematic (**Is Kinematic**, or **Body Type: Kinematic** in 2D). A dynamic one is moved by
physics and not by the bone, and the build says so.

**To turn a hitbox on for part of a swing**, record it in the clip, as you would without Cheetah: turn its object on and off,
or its collider's **Enabled**. A clip can change the collider's size, center or offset and **Is Trigger** too. It has to be on for
at least one tick to hit anything, and the build tells you where it isn't.

**A clip can set fields of your simulated class**: numbers, bools, enums, vectors and colors. Read them in a
`[Simulate, After(Stages.Animation)]` method to get this tick's value.

**What else a clip changes** shows on every machine as Unity's Animator shows it: sprites, colours, materials, lights, blend
shapes, a renderer that goes off. Simulated code can't read it.

A 2D character works the same way, with a Generic avatar.

The match ignores **Write Defaults** turned off for what moves bones, **IK Pass**, a state's behaviours and a clip's
**Additive Reference Pose**. The build warns you where a controller has one.

## Driving it from simulated code

Set its parameters and read its state in the match, as you would with the engine's own animator:

```csharp
using PurrNet;
using PurrNet.Cheetah;

public struct SwingHit : IEvent { }

public class Automaton : SimulatedIdentity
{
    public float moveSpeed;
    public bool swingQueued;
    public bool idle;
    public int swingHits;

    [Command]
    public void Swing([Sender] PlayerID sender = default) => swingQueued = true;

    [Simulate]
    void Drive(PurrAnimator anim)
    {
        anim.SetFloat("speed", moveSpeed);
        if (swingQueued)
        {
            anim.SetTrigger("swing");
            swingQueued = false;
        }
        idle = anim.GetCurrentAnimatorStateInfo(0).IsName("Idle");
    }

    // An AnimationEvent on the Swing clip whose Function is "SwingHit"
    [On<SwingHit>]
    void OnSwingHit(SwingHit e)
    {
        swingHits += 1;
    }
}
```

Take `PurrAnimator` as a parameter of a `[Simulate]` or `[On<T>]` method, or get it with
`GetComponent<PurrAnimator>()` (or keep it in a field set in `Awake()`). Its members are those of Unity's `Animator`:
`SetFloat`, `SetBool`, `SetInteger`, `SetTrigger`, `ResetTrigger`, `GetCurrentAnimatorStateInfo`,
`GetNextAnimatorStateInfo`, `GetAnimatorTransitionInfo`, `IsInTransition`, `Play`, `CrossFade`, layer weights.

**The `PurrAnimator` is on a child**, as when the player's script is on the root and the model is under it: put it in a
field and drag the model into it in the Inspector, or search for it with `GetComponentInChildren<PurrAnimator>()`:

```csharp
using PurrNet.Cheetah;
using UnityEngine;

public class Hero : SimulatedIdentity
{
    public PurrAnimator characterAnimator;   // drag the model, the child with the PurrAnimator, in here
    public Vector3 move;

    [Simulate]
    void Animate()
    {
        if (characterAnimator == null) return;
        characterAnimator.SetFloat("Speed", move.magnitude);
    }
}
```

`GetComponent<PurrAnimator>()` only looks on the script's own object, as in Unity, so on the root it finds none. Any other
object's animator works the same way, everything above included: a field, a list, `other.GetComponent<PurrAnimator>()`.
Test it for `null` first: where there is none, the line does nothing and logs an error once.

### Reading it from this machine's code

A HUD, a sound or a `[View]` method reads the `PurrAnimator` by the same functions: they answer as the last frame showed
the match's animator, where it is in a blend included. It changes nothing of the match there, so a change (`SetFloat`, `Play`, `speed = 2f`)
is left undone and an error says so. Send a [command](commands.md) to ask the match for it.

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

Add an `AnimationEvent` to a clip whose **Function** is the name of a `public struct MyEvent : IEvent`. Its
`[On<MyEvent>]` methods on that object run when the match crosses the event's time. The event's float, int and string
go into the struct's one field of each kind. An event whose **Function** names no such struct, like the `FootStep`
of a bought animation, is ignored.

For the example above, add a trigger named `swing` and an Idle to Swing transition conditioned on it. Turn off
**Has Exit Time**, set duration and offset to zero and put `SwingHit` at 0.25 seconds on a half-second Swing clip.
At normal speed and 40 ticks per second, if `Drive` sets the trigger before the animator steps on tick 30,
Swing starts at time zero on tick 30 and `OnSwingHit` runs on tick 40. If another system queues the swing
after `Drive`, the trigger waits until tick 31 and the hit lands on tick 41.

A state that `Play` or `CrossFade` starts shows its first frame for that tick and moves on in the next, as in
Unity. For example, at 60 Hz with normal speed and a zero start offset, a marker at 0.25 seconds needs
15 steps. If the state starts on tick 30, by either of them or by a zero-duration transition, the marker
fires on tick 45. On a looping clip with markers at both endpoints, the time-zero marker is delivered first
when both fire on the same tick.

Call them before the animator steps, as `[Simulate]` methods do. If several do so for one layer in a tick, the last one
counts, and `GetCurrentAnimatorStateInfo` names the new state once the animator has stepped.

A trigger set inside a clip event handler has to wait for the next animator step. For example, take an
Any State transition with **Can Transition To Self** enabled, zero duration and zero offset. If a marker
on tick 26 triggers the same clip, it restarts at time zero on tick 27. A marker that takes 24 steps
to reach fires again on tick 51. In the tick of a zero-duration transition the old clip still plays its step, and the
markers in that step fire, as in Unity. Its later ones are skipped.

That zero duration applies once the transition starts. During an active blend, the animator skips
Any State transitions. If you need to cancel the blend immediately, call `anim.Play("Idle", 0, 0f)`
on the simulated animator before it steps. This starts Idle on layer 0 at time zero. Test the cut
both before and after the marker to check that an action already triggered stays counted.

To check a triggered clip's timing, record `Match.tick` at `SetTrigger` and in the handler.
Assert the difference for your clip.

For a standalone `.anim` clip created by an editor script, save the clip as an asset before setting
its events. In an `Editor` folder, with `using UnityEditor;` and `using UnityEngine;`, set the full
event list. This replaces any existing markers on the clip.

```csharp
AnimationUtility.SetAnimationEvents(clip, new[] {
    new AnimationEvent { time = 0.25f, functionName = "SwingHit" }
});
EditorUtility.SetDirty(clip);
AssetDatabase.SaveAssets();
```

In a fresh editor process, load it with `AssetDatabase.LoadAssetAtPath<AnimationClip>("Assets/Swing.anim")`
and check `clip.events` for the expected function and time. If the build says nothing sends the event,
check the saved clip and the controller's motion first.

In a [PlayMode test](testing.md), wait for the handler's counter with a timeout. For example, with `fighter` bound to
the `Automaton` above in a running local match, use this inside a `[UnityTest]` coroutine with NUnit assertions.

```csharp
var before = fighter.swingHits;
fighter.Swing();
var deadline = UnityEngine.Time.realtimeSinceStartup + 5f;
while (fighter.swingHits == before && UnityEngine.Time.realtimeSinceStartup < deadline)
    yield return null;
Assert.AreEqual(before + 1, fighter.swingHits);
```

## Where a bone is

Read a bone's `Transform` in simulated code as you would any other: drag it into a field. Its `position`, `rotation`,
`localPosition` and `localEulerAngles` are the pose this tick plays. This works with a Generic and a Humanoid avatar.

```csharp
using System;
using UnityEngine;
using PurrNet.Cheetah;

[Serializable]
public struct Limb
{
    public Transform upper;      // drag the bones in here
    public Transform muzzle;     // an object under a bone goes with it
}

public class Shooter : SimulatedIdentity
{
    public Limb arm;
    public Vector3 aimedFrom;
    public float bend;

    [Simulate]
    void Aim()
    {
        aimedFrom = arm.muzzle.position;
        bend = arm.upper.localEulerAngles.z;
    }
}
```

What you put under a bone goes with it: `sword.SetParent(hand)`. With a Humanoid avatar,
`animator.GetBoneTransform(HumanBodyBones.RightHand).position` needs no field.

A method that reads one through a field runs after the animator step by itself, so you never write the order. Three
things to know:

- A method that also **sets the animator** (a parameter, a trigger) runs before the step, so there a bone is where the
  last tick had it. Read it in a second method.
- One that gets the bone by a **raycast or a search** isn't moved after the step. Read the `PurrAnimator` in it too,
  or order it after a method that does.
- **The animation places the bone every tick.** To move it yourself, see [Move a bone](#move-a-bone). An object that
  code gives another parent is off the skeleton, and stays where you put it.

### Move a bone

Set the bone's `Transform` in a method that runs after the animation. The bones and hitboxes under it go with it, in the
match and on every player's screen:

```csharp
using UnityEngine;
using PurrNet.Cheetah;

public class Recoil : SimulatedIdentity
{
    public Transform upperArm;   // drag the bone in here
    public float kick;           // degrees

    [Simulate, After(Stages.Animation)]
    void Kick()
    {
        upperArm.localRotation *= Quaternion.Euler(0f, 0f, kick);
    }
}
```

- **Set it every tick.** Each tick starts from the animation again, so `+=` never adds up, and a bone you stop setting
  goes back.
- **Set the animator in another method.** One that does both runs before the animation, which then places the bone over
  what you set.

- **An object under a bone** that isn't a bone itself, such as a sword, stays where your code puts it on the bone.
- **`animator.GetBoneTransform(...)`** is for reading. In the tick you move a bone, it has the animation's place until the
  physics step has run. A field has yours at once.

## Reach for a place

A hand that holds a ledge, a foot that stays on a step, a head that follows a player: give the `PurrAnimator` a place in
the world, and it turns the bones to get there. The match and every player's screen have the hand in the same place, and so
does a hitbox on it.

```csharp
using UnityEngine;
using PurrNet.Cheetah;

public class Climber : SimulatedIdentity
{
    public Vector3 ledge, elbow, watched;

    [Simulate]
    void Hold(PurrAnimator anim)
    {
        anim.SetIKPosition(AvatarIKGoal.RightHand, ledge);
        anim.SetIKPositionWeight(AvatarIKGoal.RightHand, 1f);
        anim.SetIKHintPosition(AvatarIKHint.RightElbow, elbow);   // where the elbow points
        anim.SetIKHintPositionWeight(AvatarIKHint.RightElbow, 1f);
        anim.SetLookAtPosition(watched);
        anim.SetLookAtWeight(1f);
    }
}
```

- **Set it every tick.** A tick with no goal has the animation's pose again.
- **The weight** is how far the bone goes, from `0`, where the animation has it, to `1`. It starts at `0`, so a place with no
  weight does nothing. Move it over a few ticks to ease in and out.
- **Move first, then reach.** In a character that moves in the same method, set the place after the move.
- **Too far away**, the arm or leg is straight and points there.

- `SetIKRotation` and `SetIKRotationWeight` turn the hand or foot itself.
- On a Generic rig, name the bone by its path: `anim.SetIKPosition("Hips/LeftUpperLeg/LeftLowerLeg/LeftFoot", place)`.
- For only this machine's screen, make the same calls in a `[View]` method. They hold for one frame.

## Bones and time

- **Bones**: every frame shows the match's pose, on its way from the last tick to this one as the body is. Hitboxes have the
  tick's own pose.
- **What you read of a bone** in simulated code is this tick's pose, with what your code moved ([Where a bone is](#where-a-bone-is)).
- **Time**: the `PurrAnimator` advances by the match's scaled tick length, so pausing the match (a time scale of `0`)
  freezes animations and clip events on every machine (see [The match clock](time-scale.md)).
