---
title: Animation the match depends on
features: [animator]
---

Most animation is only looks: play it from this machine's code with the engine's own animation, and nothing changes
(see [What only this machine shows](views.md)).

Use a {{purr-animator}} when the match depends on the animation: a sword that hits at a certain frame, a hand bone that
holds a hitbox, a step that moves the character. It runs the state machine inside the match. It is rolled
back and replayed with the match, it follows the match's time scale, and the bones on screen follow the match's pose.

## Setting it up

:::unity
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

```csharp unity fragment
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
:::

:::godot godot-csharp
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
:::

:::web
Write the state machine in code with `AnimatorController.define`, and give the entity a `PurrAnimator` that uses it.
A state's clip can come from a `.glb` or `.gltf` file (`clips: "./knight.glb"` on the controller, `clip: "Swing"` on
the state), and the bones of the Three.js model follow the match. A state plays the file's animation of its own name
where it doesn't say another.

**To move the entity by its animation**, set `applyRootMotion`: `new PurrAnimator({ controller: KnightRig, applyRootMotion: true })`.
What the model's first bone travels along the ground, and how it turns, moves the entity instead of the bone. It needs a
`clips` file whose animations move that bone.
:::

:::unreal
1. Give the Actor a **Skeletal Mesh** component with your **Animation Blueprint** as its **Anim Class**, as you would without
   Cheetah.
2. Add a **Purr Animator** component beside it, in the Blueprint's **Components** panel or with `CreateDefaultSubobject`.

The match now plays the Animation Blueprint's **AnimGraph**: its state machines, blend spaces, layers and transitions, as they're
drawn. Its **Event Graph** doesn't run. Set the variables your graph reads from simulated code instead.

A transition's rule compares the Animation Blueprint's own variables, or how far its state has played. A node or a rule the match
can't play is an error on that node, which says what to draw in its place.

**To turn a hitbox on for part of a swing**, put a Notify State over that part, and set the hitbox's collision as it
[begins and ends](#clip-events).
:::

## Driving it from simulated code

Set its parameters and read its state in the match, as you would with the engine's own animator:

```csharp unity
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

```gdscript godot file=automaton.gd
class_name Automaton
extends SimulatedIdentity

signal swing_hit

@onready var anim: PurrAnimator = $PurrAnimator

var move_speed := 0.0
var swing_queued := false
var idle := false
var swing_hits := 0


#@command @sender
func swing(_sender: int) -> void:
	swing_queued = true


#@simulate
func _drive(_delta: float) -> void:
	anim.set_float("speed", move_speed)
	if swing_queued:
		anim.set_trigger("swing")
		swing_queued = false
	idle = anim.get_current_state_info(0).is_name("Idle")


# A Call Method key on the Swing animation that names swing_hit
#@on(swing_hit)
func _on_swing_hit() -> void:
	swing_hits += 1
```

```csharp godot-csharp file=Automaton.cs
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

```ts web
import {
    AnimatorController, command, defineEntity, MatchEvent, on, PurrAnimator, simulate, Simulated, type i32, type Sender,
} from "@purrnet/cheetah";

export class SwingHit extends MatchEvent {}

export const AutomatonRig = AnimatorController.define({
    params: { speed: "float", swing: "trigger" },
    layers: [{
        initial: "Idle",
        states: {
            Idle:  { duration: 1.0, loop: true },
            Walk:  { duration: 0.8, loop: true },
            Swing: { duration: 0.5, events: [{ time: 0.25, event: SwingHit }] },
        },
        transitions: [
            { from: "Idle",  to: "Walk",  when: [["speed", ">", 0.1]], duration: 0.1 },
            { from: "Walk",  to: "Idle",  when: [["speed", "<=", 0.1]], duration: 0.1 },
            { from: "*",     to: "Swing", when: ["swing"], duration: 0.05 },
            { from: "Swing", to: "Idle",  exitTime: 1.0, duration: 0.1 },
        ],
    }],
});

export class Automaton extends Simulated {
    moveSpeed = 0;
    swingQueued = false;
    idle = false;
    swingHits: i32 = 0;

    @command swing(_sender: Sender) {
        this.swingQueued = true;
    }

    @simulate drive(anim: PurrAnimator) {
        anim.setFloat("speed", this.moveSpeed);
        if (this.swingQueued) {
            anim.setTrigger("swing");
            this.swingQueued = false;
        }
        this.idle = anim.getCurrentStateInfo(0).isName("Idle");
    }

    // The Swing state's event at 0.25 s
    @on(SwingHit) onSwingHit(_e: SwingHit) {
        this.swingHits += 1;
    }
}

export const AutomatonEntity = defineEntity({
    automaton: Automaton,
    anim: new PurrAnimator({ controller: AutomatonRig }),
});
```

```cpp unreal file=Automaton.h
#pragma once

#include "CoreMinimal.h"
#include "PurrAnimator.h"
#include "Simulated.h"
#include "Automaton.generated.h"

USTRUCT() struct FSwingHit : public FMatchEvent { GENERATED_BODY() };

UCLASS()
class AAutomaton : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrAnimatorComponent> Animator;
	UPROPERTY() float MoveSpeed = 0;
	UPROPERTY() bool bSwingQueued = false;
	UPROPERTY() bool bIdle = false;
	UPROPERTY() int32 SwingHits = 0;

	AAutomaton() { Animator = CreateDefaultSubobject<UPurrAnimatorComponent>(TEXT("Animator")); }

	COMMAND(WithSender) void Swing(FPlayerID Sender) { bSwingQueued = true; }

	SIMULATE() void Drive()
	{
		Animator->SetFloat(TEXT("Speed"), MoveSpeed);    // the Animation Blueprint's own variables, by name
		if (bSwingQueued)
		{
			Animator->SetTrigger(TEXT("Swing"));     // a bool of its that one transition takes
			bSwingQueued = false;
		}
		bIdle = Animator->GetCurrentAnimatorStateInfo().IsName(TEXT("Idle"));
	}

	// An Anim Notify on the Swing animation named SwingHit
	ON(SwingHit) void OnSwingHit(const FSwingHit& Hit) { SwingHits++; }
};
```

:::unity
Take `PurrAnimator` as a parameter of a `[Simulate]` or `[On<T>]` method, or get it with
`GetComponent<PurrAnimator>()` (or keep it in a field set in `Awake()`). Its members are those of Unity's `Animator`:
`SetFloat`, `SetBool`, `SetInteger`, `SetTrigger`, `ResetTrigger`, `GetCurrentAnimatorStateInfo`,
`GetNextAnimatorStateInfo`, `GetAnimatorTransitionInfo`, `IsInTransition`, `Play`, `CrossFade`, layer weights.

**The `PurrAnimator` is on a child**, as when the player's script is on the root and the model is under it: put it in a
field and drag the model into it in the Inspector, or search for it with `GetComponentInChildren<PurrAnimator>()`:

```csharp unity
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
:::

:::godot
Read the child with `@onready var anim: PurrAnimator = $PurrAnimator`, or take an `anim: PurrAnimator` parameter in a
`SimulatedSystem` function. It has `set_float`, `set_bool`, `set_integer`, `set_trigger`, `reset_trigger`,
`get_current_state_info`, `get_next_state_info`, `get_transition_info`, `is_in_transition`, `play`, `cross_fade` and
layer weights. A state that `play` or `cross_fade` starts shows its first frame for that tick and moves on in the next.
:::

:::godot-csharp
Take `PurrAnimator` as a parameter of a `[Simulate]` or `[On<T>]` method, or keep it in a field set with
`GetNode<PurrAnimator>("PurrAnimator")` when the node spawns. It has `SetFloat`, `SetBool`, `SetInteger`, `SetTrigger`,
`ResetTrigger`, `GetCurrentAnimatorStateInfo`, `GetNextAnimatorStateInfo`, `GetAnimatorTransitionInfo`,
`IsInTransition`, `Play`, `CrossFade` and layer weights. A state that `Play` or `CrossFade` starts shows its first frame
for that tick and moves on in the next.
:::

:::web
Take `PurrAnimator` as a parameter of a `@simulate`, `@on` or `@command` method; spawn the entity with
`AutomatonEntity.spawn({ automaton: {} })`. It has `setFloat`, `setBool`, `setInteger`, `setTrigger`, `resetTrigger`,
`getCurrentStateInfo`, `getNextStateInfo`, `getTransitionInfo`, `isInTransition`, `play`, `crossFade` and layer
weights. A state that `play` or `crossFade` starts shows its first frame for that tick and moves on in the next.
:::

:::unreal
Its functions are `SetFloat`, `SetBool`, `SetInteger` (an enum too), `SetTrigger`, `ResetTrigger`,
`GetCurrentAnimatorStateInfo`, `GetNextAnimatorStateInfo`, `GetAnimatorTransitionInfo`, `IsInTransition`, `Play`, `CrossFade` and layer
weights. `GetSocketLocation(TEXT("hand_r"))` is where the match has a bone or a socket this tick, for a hit or for what a hand
throws. `GetCurveValue(TEXT("Reach"))` is what an animation's curve has this tick, blended as your AnimGraph blends it, and 0
while nothing that plays has one. In a simulated graph they are the nodes under **Cheetah > Animator**.

A name the Animation Blueprint doesn't have is an error at your line, with the names it has (`PUE0018`).

Root motion moves the Actor in the match when the Animation Blueprint's **Root Motion Mode** is **Root Motion from
Everything**. Call `Animator->SetApplyRootMotion(...)` to change it as the game runs.
:::

### Reading it from this machine's code

:::unity godot unreal
A HUD, a sound or a {{view-method}} reads the {{purr-animator}} by the same functions: they answer as the last frame showed
the match's animator, where it is in a blend included. It changes nothing of the match there, so a change ({{set-parameter}})
is left undone and an error says so. Send a [command](commands.md) to ask the match for it.
:::

:::web
A HUD, a sound or a {{view-method}} reads the {{purr-animator}} by the same functions, `hero.anim.getFloat("speed")` of an
entity whose animator is `anim`: they answer as the last frame showed the match's animator, where it is in a blend included.
It changes nothing of the match there, so a change ({{set-parameter}}) throws. Send a [command](commands.md) to ask the
match for it.
:::

:::godot-csharp
A HUD, a sound or a `[View]` method asks the scene's node by name, as it is the addon's own, a GDScript one:
`GetNode("Hero/PurrAnimator").Call("get_float", "speed")`. It answers as the last frame showed the match's animator, where it
is in a blend included. It changes nothing of the match there, so a change (`set_float`, `play`) is left undone and an error
says so. Send a [command](commands.md) to ask the match for it.
:::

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

:::unity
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

```csharp unity fragment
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

```csharp unity fragment
var before = fighter.swingHits;
fighter.Swing();
var deadline = UnityEngine.Time.realtimeSinceStartup + 5f;
while (fighter.swingHits == before && UnityEngine.Time.realtimeSinceStartup < deadline)
    yield return null;
Assert.AreEqual(before + 1, fighter.swingHits);
```
:::

:::godot
A **Call Method** track key that names one of your script's signals emits it in the match, so
a function with `#@on(swing_hit)` above it runs at that frame on every machine.
:::

:::godot-csharp
A **Call Method** track key that names one of your `IEvent` structs sends it in the match, so its `[On<T>]` methods
run at that frame on every machine.
:::

:::web
A state's `events` each name a `MatchEvent` class and a `time` in seconds into the state. Its `@on` methods on that
entity run when the match crosses that time. An event can also carry a `float`, an `int` and a `string`.
:::

:::unreal
Add a **New Notify** to an animation and name it as one of your events, without the `F`: `SwingHit` for `FSwingHit`. The `ON(SwingHit)`
methods on that Actor run when the match crosses it. A notify of a class with fields hands them to the event's fields of the same
names.

A **Notify State** is two events: one named `Slash` sends `FSlashBegin` as it starts and `FSlashEnd` as it ends, or as its
animation is left. Both take its fields.

```cpp unreal file=Blademaster.h
#pragma once

#include "Components/BoxComponent.h"
#include "CoreMinimal.h"
#include "PurrAnimator.h"
#include "Simulated.h"
#include "Blademaster.generated.h"

USTRUCT() struct FSlashBegin : public FMatchEvent { GENERATED_BODY() };
USTRUCT() struct FSlashEnd : public FMatchEvent { GENERATED_BODY() };

UCLASS()
class ABlademaster : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrAnimatorComponent> Animator;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Blade;

	ABlademaster()
	{
		Animator = CreateDefaultSubobject<UPurrAnimatorComponent>(TEXT("Animator"));
		Blade = CreateDefaultSubobject<UBoxComponent>(TEXT("Blade"));
		SetRootComponent(Blade);
		Blade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	ON(SlashBegin) void Slashes() { Blade->SetCollisionEnabled(ECollisionEnabled::QueryOnly); }
	ON(SlashEnd) void Slashed() { Blade->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
};
```

A class of notify with nothing to say to the match, such as **Play Sound**, runs on this machine, as Unreal has it.
:::

## Where a bone is

:::unity
Read a bone's `Transform` in simulated code as you would any other: drag it into a field. Its `position`, `rotation`,
`localPosition` and `localEulerAngles` are the pose this tick plays. This works with a Generic and a Humanoid avatar.

```csharp unity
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
:::

:::godot godot-csharp
Put a `Marker3D` under a `BoneAttachment3D` of the `Skeleton3D`, and set a field to it. It needs no script. In simulated
code its global position and rotation are where this tick's pose has the bone.

In 2D, put a `Marker2D` under the limb, a `Bone2D` or a `Node2D`. The field can be set to the limb itself too, as a
`Node2D`.

```gdscript godot
class_name Shooter
extends SimulatedIdentity

@export var muzzle: Marker3D   # under the hand's BoneAttachment3D
var aimed_from := Vector3.ZERO


#@simulate
func _aim(_delta: float) -> void:
	if muzzle != null:
		aimed_from = muzzle.global_position
```

```csharp godot-csharp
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
:::

:::unreal
`GetSocketLocation(TEXT("hand_r"))` on the animator is where this tick's pose has a bone or a socket, and
`GetSocketRotation` and `GetSocketTransform` say the rest.
:::

:::web
Simulated code reads the animator's states, and not its bones. Give the state's time to what depends on the pose: a hit
that lands at a part of the swing.
:::

:::unity godot godot-csharp
A method that reads one through a field runs after the animator step by itself, so you never write the order. Three
things to know:

- A method that also **sets the animator** (a parameter, a trigger) runs before the step, so there a bone is where the
  last tick had it. Read it in a second method.
- One that gets the bone by a **raycast or a search** isn't moved after the step. Read the {{purr-animator}} in it too,
  or order it after a method that does.
- **The animation places the bone every tick.** To move it yourself, see [Move a bone](#move-a-bone). An object that
  code gives another parent is off the skeleton, and stays where you put it.
:::

:::unity godot godot-csharp
### Move a bone
:::

:::unity
Set the bone's `Transform` in a method that runs after the animation. The bones and hitboxes under it go with it, in the
match and on every player's screen:

```csharp unity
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
:::

:::godot godot-csharp
Set a field to the bone's `BoneAttachment3D`, and turn or move that in a function that runs after the animation. In 2D, set
it to the limb: a `Bone2D` or a `Node2D`. Neither needs a script. The bones and hitboxes under it go with it, in the match
and on every player's screen:

```gdscript godot
class_name Recoil
extends SimulatedIdentity

@export var upper_arm: Node3D   # the bone's BoneAttachment3D
@export var kick := 0.0   # radians


#@simulate @after(Stages.ANIMATION)
func _kick(_delta: float) -> void:
	if upper_arm != null:
		upper_arm.quaternion = upper_arm.quaternion * Quaternion(Vector3.BACK, kick)
```

```csharp godot-csharp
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
:::

:::unity godot godot-csharp
- **Set it every tick.** Each tick starts from the animation again, so `+=` never adds up, and a bone you stop setting
  goes back.
- **Set the animator in another method.** One that does both runs before the animation, which then places the bone over
  what you set.
:::

:::unity
- **An object under a bone** that isn't a bone itself, such as a sword, stays where your code puts it on the bone.
- **`animator.GetBoneTransform(...)`** is for reading. In the tick you move a bone, it has the animation's place until the
  physics step has run. A field has yours at once.
:::

:::godot godot-csharp
- **A node under the `BoneAttachment3D` or the limb**, such as a sword, isn't the bone: it stays where your code puts it on the bone, so you set it
  once.
- **`position` and `rotation`** in simulated code are relative to the nearest node above that is in the match: one with a
  simulated script, or one a simulated field is set to.
:::

:::unity godot godot-csharp
## Reach for a place

A hand that holds a ledge, a foot that stays on a step, a head that follows a player: give the {{purr-animator}} a place in
the world, and it turns the bones to get there. The match and every player's screen have the hand in the same place, and so
does a hitbox on it.

```csharp unity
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

```gdscript godot
class_name Climber
extends SimulatedIdentity

@onready var anim: PurrAnimator = $PurrAnimator

var ledge := Vector3.ZERO
var elbow := Vector3.ZERO
var watched := Vector3.ZERO


#@simulate
func _hold(_delta: float) -> void:
	anim.set_ik_position("RightHand", ledge)
	anim.set_ik_position_weight("RightHand", 1.0)
	anim.set_ik_hint_position("RightHand", elbow)   # where the elbow points
	anim.set_ik_hint_position_weight("RightHand", 1.0)
	anim.set_look_at_position(watched)
	anim.set_look_at_weight(1.0)
```

```csharp godot-csharp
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
:::

:::unity
- `SetIKRotation` and `SetIKRotationWeight` turn the hand or foot itself.
- On a Generic rig, name the bone by its path: `anim.SetIKPosition("Hips/LeftUpperLeg/LeftLowerLeg/LeftFoot", place)`.
- For only this machine's screen, make the same calls in a `[View]` method. They hold for one frame.
:::

:::godot
- The name is the bone's in the `Skeleton3D`: the end of the limb, a hand or a foot. The two bones above it bend. A name
  the skeleton doesn't have is an error at your line.
- `set_ik_rotation` and `set_ik_rotation_weight` turn the hand or foot itself.
- The head that looks is the bone named `Head`. On a skeleton with another name for it, call
  `anim.set_look_at_head("skull")` in the same tick.
- Bones named as Godot's humanoid profile has them (**Skeleton Profile Humanoid**, in the import settings' **Retarget**) let
  the look turn the spine and the eyes too, by the second and fourth weights of `set_look_at_weight`.
- For only this machine's screen, add one of Godot's skeleton modifiers, such as `LookAtModifier3D`, under the `Skeleton3D`. It
  works on the pose the match gives.
- This is for 3D. In 2D, turn the limb itself ([Move a bone](#move-a-bone)).
:::

:::godot-csharp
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
:::

## Bones and time

- **Bones**: every frame shows the match's pose, on its way from the last tick to this one as the body is. Hitboxes have the
  tick's own pose.
- **What you read of a bone** in simulated code is this tick's pose, with what your code moved ([Where a bone is](#where-a-bone-is)).
- **Time**: the {{purr-animator}} advances by the match's scaled tick length, so pausing the match (a time scale of `0`)
  freezes animations and clip events on every machine (see [The match clock](time-scale.md)).

:::unreal
- **Hit shapes**: the bodies of the mesh's **Physics Asset** follow the match's bones, so a trace meets the arm where it is, and
  `Hit.BoneName` says which bone it met.
- **Montages** played on the mesh from this machine's code show over the match's pose, in their **Slot**, and change nothing in
  the match.
- **The first update**: a state machine picks its state by what your code has set in that tick, where Unreal's goes by your
  variables' defaults.
:::
