---
title: VR: a headset and hands
features: [input-devices]
---

A headset and two hands are a player's input, like a stick or a button: the player's machine says where they are, and the
match hands them to the objects that player owns. Hold each in a `TrackedTransform`, a position and a rotation that are
sent small and that other players see move smoothly.

:::unity
```csharp unity file=VrInput.cs project=vr
public struct VrInput : IInput
{
    public TrackedTransform head;                       // where each is in the play area, and how it's turned
    public TrackedTransform leftHand;
    public TrackedTransform rightHand;
    public Vector2 stick;                               // walks
    public float turn;                                  // turns the body
}
```
:::

:::godot-csharp
```csharp godot-csharp file=VrInput.cs project=vr
public struct VrInput : IInput
{
    public TrackedTransform Head;                       // where each is in the play area, and how it's turned
    public TrackedTransform LeftHand;
    public TrackedTransform RightHand;
    public Vector2 Stick;                               // walks
    public float Turn;                                  // turns the body
}
```
:::

:::godot
```gdscript godot file=vr_input.gd project=vr
class_name VrInput
extends SimulatedInput

var head := TrackedTransform.new()                      # where each is in the play area, and how it's turned
var left_hand := TrackedTransform.new()
var right_hand := TrackedTransform.new()
var stick := Vector2.ZERO                               # walks
var turn := 0.0                                         # turns the body
```
:::

:::web
```ts web file=vr-input.ts project=vr
import { Input, Quat, Vec2, Vec3, type TrackedTransform } from "@purrnet/cheetah";

export class VrInput extends Input {
    // where each is in the play area, and how it's turned
    head: TrackedTransform = { position: Vec3.zero, rotation: Quat.identity };
    leftHand: TrackedTransform = { position: Vec3.zero, rotation: Quat.identity };
    rightHand: TrackedTransform = { position: Vec3.zero, rotation: Quat.identity };
    stick = Vec2.zero;                                  // walks
    turn = 0;                                           // turns the body
}
```
:::

:::unreal
```cpp unreal file=VrAvatar.h project=vr
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "VrAvatar.generated.h"

USTRUCT(BlueprintType)
struct FVrInput : public FMatchInput
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite) FTrackedTransform Head;           // where each is in the play area, and how it's turned
	UPROPERTY(BlueprintReadWrite) FTrackedTransform LeftHand;
	UPROPERTY(BlueprintReadWrite) FTrackedTransform RightHand;
	UPROPERTY(BlueprintReadWrite) FVector2D Stick = FVector2D::ZeroVector;      // X walks forward, Y to the right
	UPROPERTY(BlueprintReadWrite) float Turn = 0;                               // turns the body
};

UCLASS()
class AVrAvatar : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(meta = (Position)) FVector HeadAt = FVector::ZeroVector;          // the match's
	UPROPERTY(meta = (Position)) FVector LeftAt = FVector::ZeroVector;
	UPROPERTY(meta = (Position)) FVector RightAt = FVector::ZeroVector;
	UPROPERTY(meta = (Rotation)) FQuat HeadTurn = FQuat::Identity;
	UPROPERTY(meta = (Rotation)) FQuat LeftTurn = FQuat::Identity;
	UPROPERTY(meta = (Rotation)) FQuat RightTurn = FQuat::Identity;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Head;                // the models other players see
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> LeftHand;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> RightHand;

	AVrAvatar();
	virtual void Tick(float DeltaSeconds) override;                             // this machine, every frame

	SIMULATE(WithOwner) void Follow(const FVrInput& In);                        // the owner's, on every machine
};
```
:::

## Tell the match where they are

Each frame, a script of your own reads the headset and the hands and sets the input
([Input from your own script](input.md#input-from-your-own-script)).

:::unity
This one goes on the XR Origin. Give it the camera and the two controllers, which the **Tracked Pose Driver** moves:

```csharp unity file=VrRig.cs project=vr
using PurrNet.Cheetah.Unity;                            // PurrRunner

public class VrRig : MonoBehaviour                      // plain Unity, every frame
{
    public static VrRig current;
    public Transform head;
    public Transform leftHand;
    public Transform rightHand;

    void Awake() => current = this;

    void Update()
    {
        PurrRunner.current.SetInput(new VrInput
        {
            head = InPlayArea(head),
            leftHand = InPlayArea(leftHand),
            rightHand = InPlayArea(rightHand),
            stick = new Vector2(Input.GetAxis("Horizontal"), Input.GetAxis("Vertical")),
            turn = Input.GetAxis("Turn"),
        });
    }

    TrackedTransform InPlayArea(Transform tracked) => new TrackedTransform(
        transform.InverseTransformPoint(tracked.position),
        Quaternion.Inverse(transform.rotation) * tracked.rotation);
}
```
:::

:::godot
This one goes on the `XROrigin3D`, over its `XRCamera3D` and its two `XRController3D`:

```gdscript godot file=vr_rig.gd project=vr
class_name VrRig
extends XROrigin3D                                      # plain Godot, every frame

static var mine: VrRig
var input := VrInput.new()

@onready var head: XRCamera3D = $Head
@onready var left_hand: XRController3D = $LeftHand
@onready var right_hand: XRController3D = $RightHand


func _ready() -> void:
	mine = self


func _process(_delta: float) -> void:
	input.head = TrackedTransform.new(head.position, head.quaternion)
	input.left_hand = TrackedTransform.new(left_hand.position, left_hand.quaternion)
	input.right_hand = TrackedTransform.new(right_hand.position, right_hand.quaternion)
	input.stick = left_hand.get_vector2("primary")
	input.turn = right_hand.get_vector2("primary").x
	Purr.set_input(input)
```
:::

:::godot-csharp
This one goes on the `XROrigin3D`, over its `XRCamera3D` and its two `XRController3D`:

```csharp godot-csharp file=VrRig.cs project=vr
public partial class VrRig : XROrigin3D                 // plain Godot, every frame
{
    public static VrRig Mine;
    [Export] public XRCamera3D Head;
    [Export] public XRController3D LeftHand;
    [Export] public XRController3D RightHand;

    public override void _Ready() => Mine = this;

    public override void _Process(double delta)
    {
        Session.SetInput(new VrInput
        {
            Head = new TrackedTransform(Head.Position, Head.Quaternion),
            LeftHand = new TrackedTransform(LeftHand.Position, LeftHand.Quaternion),
            RightHand = new TrackedTransform(RightHand.Position, RightHand.Quaternion),
            Stick = LeftHand.GetVector2("primary"),
            Turn = RightHand.GetVector2("primary").X,
        });
    }
}
```
:::

:::web
The rig is a group of the page's scene with the camera and the two controllers in it:

```ts web file=rig.ts project=vr
import { Group, PerspectiveCamera, WebGLRenderer } from "three";

export const renderer = new WebGLRenderer({ antialias: true });
renderer.xr.enabled = true;
export const camera = new PerspectiveCamera(70, 1, 0.05, 200);
export const leftHand = renderer.xr.getControllerGrip(0);
export const rightHand = renderer.xr.getControllerGrip(1);
export const rig = new Group().add(camera, leftHand, rightHand);
```

The page reads it each frame:

```ts web file=main.ts project=vr
import { Quat, Simulation, Vec3, type TrackedTransform } from "@purrnet/cheetah";
import type { Object3D } from "three";
import { game } from "./game/game.js";
import { camera, leftHand, renderer, rightHand } from "./rig.js";
import { VrInput } from "./vr-input.js";

const sim = await Simulation.load(game, { start: true });
const input = new VrInput();

function tracked(o: Object3D): TrackedTransform {
    const p = o.position, q = o.quaternion;             // in the rig, which is the play area
    return { position: new Vec3(p.x, p.y, p.z), rotation: new Quat(q.x, q.y, q.z, q.w) };
}

renderer.setAnimationLoop(() => {
    input.head = tracked(camera);
    input.leftHand = tracked(leftHand);
    input.rightHand = tracked(rightHand);
    sim.setInput(input);                                // and stick and turn, from the controllers' gamepads
    sim.frame();
});
```
:::

:::unreal
This one is an Actor with the camera and the two motion controllers under its root:

```cpp unreal file=VrRig.h project=vr
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VrRig.generated.h"

UCLASS()
class AVrRig : public AActor                                                    // plain Unreal, every frame
{
	GENERATED_BODY()

public:
	static inline TWeakObjectPtr<AVrRig> Current;
	UPROPERTY(BlueprintReadWrite) TObjectPtr<USceneComponent> Head;             // the camera
	UPROPERTY(BlueprintReadWrite) TObjectPtr<USceneComponent> LeftHand;         // the motion controllers
	UPROPERTY(BlueprintReadWrite) TObjectPtr<USceneComponent> RightHand;
	UPROPERTY(BlueprintReadWrite) FVector2D Stick = FVector2D::ZeroVector;      // from your Input Actions
	UPROPERTY(BlueprintReadWrite) float Turn = 0;

	AVrRig() { PrimaryActorTick.bCanEverTick = true; }
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
};
```

Its `Tick` reads them:

```cpp unreal file=VrRig.cpp project=vr
#include "VrRig.h"

#include "Components/SceneComponent.h"
#include "VrAvatar.h"

void AVrRig::BeginPlay()
{
	Super::BeginPlay();
	Current = this;
}

void AVrRig::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Head || !LeftHand || !RightHand) return;
	FVrInput In;
	In.Head = FTrackedTransform(Head->GetRelativeTransform());
	In.LeftHand = FTrackedTransform(LeftHand->GetRelativeTransform());
	In.RightHand = FTrackedTransform(RightHand->GetRelativeTransform());
	In.Stick = Stick;
	In.Turn = Turn;
	Session::SetInput(In);
}
```
:::

**Set where they are in the play area, not in the world.** The match knows where the player's body is, and moves it by
the stick, a teleport or a push. A hand set in the world would be where the body was when it was sent, so it would trail
behind a player who walks.

## Move the body and its hands

The avatar walks where the head looks and keeps where its head and hands are, for everyone to see:

```csharp unity file=VrAvatar.cs project=vr
public class VrAvatar : SimulatedIdentity
{
    public float speed = 2f;
    [Position] public Vector3 headAt, leftAt, rightAt;  // the match's
    [Rotation] public Quaternion headTurn = Quaternion.identity;
    [Rotation] public Quaternion leftTurn = Quaternion.identity;
    [Rotation] public Quaternion rightTurn = Quaternion.identity;
    public Transform head;                              // three children, the models other players see
    public Transform leftHand;
    public Transform rightHand;

    [Simulate]
    void Follow(in VrInput input)                       // the owner's, on every machine
    {
        transform.Rotate(0f, input.turn * 90f * Match.deltaTime, 0f);
        Vector3 walk = transform.localRotation * input.head.rotation * new Vector3(input.stick.x, 0f, input.stick.y);
        walk.y = 0f;
        transform.localPosition += walk * speed * Match.deltaTime;

        headAt = input.head.position;
        headTurn = input.head.rotation;
        leftAt = input.leftHand.position;
        leftTurn = input.leftHand.rotation;
        rightAt = input.rightHand.position;
        rightTurn = input.rightHand.rotation;
    }

    [View]
    void Show()                                         // this machine, every frame
    {
        head.gameObject.SetActive(!isOwner);
        leftHand.gameObject.SetActive(!isOwner);
        rightHand.gameObject.SetActive(!isOwner);
        if (isOwner)                                    // you: only where your play area is
        {
            VrRig.current.transform.SetPositionAndRotation(transform.position, transform.rotation);
            return;
        }
        head.localPosition = headAt;
        head.localRotation = headTurn;
        leftHand.localPosition = leftAt;
        leftHand.localRotation = leftTurn;
        rightHand.localPosition = rightAt;
        rightHand.localRotation = rightTurn;
    }
}
```

```gdscript godot file=vr_avatar.gd project=vr
class_name VrAvatar
extends SimulatedIdentity

@export var speed := 2.0
var head_at := Vector3.ZERO                             # the match's
var left_at := Vector3.ZERO
var right_at := Vector3.ZERO
var head_turn := Quaternion.IDENTITY
var left_turn := Quaternion.IDENTITY
var right_turn := Quaternion.IDENTITY


func _ready() -> void:
	Simulated.position(head_at)
	Simulated.position(left_at)
	Simulated.position(right_at)
	Simulated.rotation(head_turn)
	Simulated.rotation(left_turn)
	Simulated.rotation(right_turn)
	Simulated.on(tick, _follow)


func _follow(delta: float, input: VrInput) -> void:     # the owner's, on every machine
	quaternion = quaternion * Quaternion(Vector3.UP, -input.turn * PI * 0.5 * delta)
	var walk := quaternion * input.head.rotation * Vector3(input.stick.x, 0.0, -input.stick.y)
	walk.y = 0.0
	position += walk * speed * delta

	head_at = input.head.position
	head_turn = input.head.rotation
	left_at = input.left_hand.position
	left_turn = input.left_hand.rotation
	right_at = input.right_hand.position
	right_turn = input.right_hand.rotation


func _process(_delta: float) -> void:                   # this machine, every frame
	var head := $Head as Node3D                         # three children, the models other players see
	var left_hand := $LeftHand as Node3D
	var right_hand := $RightHand as Node3D
	head.visible = not is_owner
	left_hand.visible = not is_owner
	right_hand.visible = not is_owner
	if is_owner:                                        # you: only where your play area is
		VrRig.mine.global_position = global_position
		VrRig.mine.quaternion = quaternion
		return
	head.position = head_at
	head.quaternion = head_turn
	left_hand.position = left_at
	left_hand.quaternion = left_turn
	right_hand.position = right_at
	right_hand.quaternion = right_turn
```

```csharp godot-csharp file=VrAvatar.cs project=vr
public partial class VrAvatar : SimulatedIdentity
{
    [Export] public float Speed = 2f;
    [Position] public Vector3 HeadAt, LeftAt, RightAt;  // the match's
    [Rotation] public Quaternion HeadTurn = Quaternion.Identity;
    [Rotation] public Quaternion LeftTurn = Quaternion.Identity;
    [Rotation] public Quaternion RightTurn = Quaternion.Identity;
    [Export] public Node3D Head;                        // three children, the models other players see
    [Export] public Node3D LeftHand;
    [Export] public Node3D RightHand;

    [Simulate]
    void Follow(in VrInput input)                       // the owner's, on every machine
    {
        Quaternion = Quaternion * new Quaternion(Vector3.Up, -input.Turn * Mathf.Pi * 0.5f * Match.DeltaTime);
        Vector3 walk = Quaternion * input.Head.Rotation * new Vector3(input.Stick.X, 0f, -input.Stick.Y);
        walk.Y = 0f;
        Position += walk * Speed * Match.DeltaTime;

        HeadAt = input.Head.Position;
        HeadTurn = input.Head.Rotation;
        LeftAt = input.LeftHand.Position;
        LeftTurn = input.LeftHand.Rotation;
        RightAt = input.RightHand.Position;
        RightTurn = input.RightHand.Rotation;
    }

    [View]
    void ShowHands()                                    // this machine, every frame
    {
        Head.Visible = !IsOwner;
        LeftHand.Visible = !IsOwner;
        RightHand.Visible = !IsOwner;
        if (IsOwner)                                    // you: only where your play area is
        {
            VrRig.Mine.GlobalPosition = GlobalPosition;
            VrRig.Mine.Quaternion = Quaternion;
            return;
        }
        Head.Position = HeadAt;
        Head.Quaternion = HeadTurn;
        LeftHand.Position = LeftAt;
        LeftHand.Quaternion = LeftTurn;
        RightHand.Position = RightAt;
        RightHand.Quaternion = RightTurn;
    }
}
```

```ts web file=vr-avatar.ts project=vr
import { Match, position, Quat, rotation, simulate, Simulated, Vec3, view } from "@purrnet/cheetah";
import type { Object3D } from "three";
import { rig } from "./rig.js";
import { VrInput } from "./vr-input.js";

export class VrAvatar extends Simulated {
    speed = 2;
    @position headAt = Vec3.zero;                       // the match's
    @position leftAt = Vec3.zero;
    @position rightAt = Vec3.zero;
    @rotation headTurn = Quat.identity;
    @rotation leftTurn = Quat.identity;
    @rotation rightTurn = Quat.identity;

    @simulate follow(input: VrInput) {                  // the owner's, on every machine
        this.rotation = this.rotation.mul(Quat.euler(0, -input.turn * Math.PI * 0.5 * Match.deltaTime, 0));
        const walk = this.rotation.mul(input.head.rotation).rotate(new Vec3(input.stick.x, 0, -input.stick.y));
        this.position = this.position.add(new Vec3(walk.x, 0, walk.z).scale(this.speed * Match.deltaTime));

        this.headAt = input.head.position;
        this.headTurn = input.head.rotation;
        this.leftAt = input.leftHand.position;
        this.leftTurn = input.leftHand.rotation;
        this.rightAt = input.rightHand.position;
        this.rightTurn = input.rightHand.rotation;
    }

    @view show(model: Object3D) {                       // this machine, every frame
        for (const child of model.children) child.visible = !this.isOwner;
        if (this.isOwner) {                             // you: only where your play area is
            rig.position.copy(model.position);
            rig.quaternion.copy(model.quaternion);
            return;
        }
        place(model.getObjectByName("Head")!, this.headAt, this.headTurn);
        place(model.getObjectByName("LeftHand")!, this.leftAt, this.leftTurn);
        place(model.getObjectByName("RightHand")!, this.rightAt, this.rightTurn);
    }
}

function place(o: Object3D, p: Vec3, q: Quat) {
    o.position.set(p.x, p.y, p.z);
    o.quaternion.set(q.x, q.y, q.z, q.w);
}
```

```cpp unreal file=VrAvatar.cpp project=vr
#include "VrAvatar.h"

#include "Components/SceneComponent.h"
#include "VrRig.h"

AVrAvatar::AVrAvatar()
{
	Head = CreateDefaultSubobject<USceneComponent>(TEXT("Head"));
	LeftHand = CreateDefaultSubobject<USceneComponent>(TEXT("LeftHand"));
	RightHand = CreateDefaultSubobject<USceneComponent>(TEXT("RightHand"));
	Head->SetupAttachment(RootComponent);
	LeftHand->SetupAttachment(RootComponent);
	RightHand->SetupAttachment(RootComponent);
}

void AVrAvatar::Follow(const FVrInput& In)
{
	AddActorWorldRotation(FRotator(0, In.Turn * 90 * Match::DeltaTime(), 0));
	FVector Walk = GetActorQuat().RotateVector(In.Head.Rotation.RotateVector(FVector(In.Stick.X, In.Stick.Y, 0)));
	Walk.Z = 0;
	AddActorWorldOffset(Walk * 200 * Match::DeltaTime());

	HeadAt = In.Head.Location;
	HeadTurn = In.Head.Rotation;
	LeftAt = In.LeftHand.Location;
	LeftTurn = In.LeftHand.Rotation;
	RightAt = In.RightHand.Location;
	RightTurn = In.RightHand.Rotation;
}

void AVrAvatar::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Head->SetHiddenInGame(IsOwner(), true);
	LeftHand->SetHiddenInGame(IsOwner(), true);
	RightHand->SetHiddenInGame(IsOwner(), true);
	if (IsOwner())                                                              // you: only where your play area is
	{
		if (AVrRig* Rig = AVrRig::Current.Get()) Rig->SetActorLocationAndRotation(GetActorLocation(), GetActorRotation());
		return;
	}
	Head->SetRelativeLocationAndRotation(HeadAt, HeadTurn);
	LeftHand->SetRelativeLocationAndRotation(LeftAt, LeftTurn);
	RightHand->SetRelativeLocationAndRotation(RightAt, RightTurn);
}
```

## Draw your own hands from the headset

Your own hands are drawn from the headset, never from the match. A tick is some 16 ms and the headset draws every 8 to 14,
so hands drawn from the match would lag behind the ones you feel. Put your hand models under the rig's controllers, as
above: they move with your hands every frame, and the avatar only says where the play area is.

The match still has your hands, a tick later. What they do is decided there: what a hand grabs, hits or pushes is the
match's, tested against `leftHand` and `rightHand` in simulated code, so everyone agrees on it.

## What is sent

- **Its position is a tenth of a millimetre and its rotation about a hundredth of a degree.** The match has the rounded
  values on every machine, yours too. A headset and two hands in use take about a third of what the same values take
  as plain vectors and quaternions.
- **On a bad connection it stays where it was last known.** It never goes back to its default as other fields do, so it
  needs no absolute mark. A guess of another player's follows its motion for a moment first and then comes to rest, so a
  moving hand slows down instead of stopping dead.
- **What needn't be exact can be sent coarser**, in metres a step from 0.0001 to 0.1. Its rotation is rounded more too:

:::unity godot-csharp
```csharp unity file=BodyInput.cs project=vrcoarse
public struct BodyInput : IInput
{
    [Precision(0.001f)] public TrackedTransform hips;   // a millimetre
}

public class Body : SimulatedIdentity
{
    [Position] public Vector3 hipsAt;

    [Simulate] void Follow(in BodyInput input) => hipsAt = input.hips.position;
}
```

```csharp godot-csharp file=Body.cs project=vrcoarse
public struct BodyInput : IInput
{
    [Precision(0.001f)] public TrackedTransform Hips;   // a millimetre
}

public partial class Body : SimulatedIdentity
{
    [Position] public Vector3 HipsAt;

    [Simulate] void Follow(in BodyInput input) => HipsAt = input.Hips.Position;
}
```
:::

:::godot
```gdscript godot file=body_input.gd project=vrcoarse
class_name BodyInput
extends SimulatedInput

var hips := TrackedTransform.new()


func _init() -> void:
	Simulated.precision(hips, 0.001)                    # a millimetre
```
:::

:::web
```ts web file=body-input.ts project=vrcoarse
import { Input, precision, Quat, simulate, Simulated, Vec3, type TrackedTransform } from "@purrnet/cheetah";

export class BodyInput extends Input {
    @precision(0.001) hips: TrackedTransform = { position: Vec3.zero, rotation: Quat.identity };    // a millimetre
}

export class Body extends Simulated {
    hipsAt = Vec3.zero;

    @simulate follow(input: BodyInput) { this.hipsAt = input.hips.position; }
}
```
:::

:::unreal
```cpp unreal file=Body.h project=vrcoarse
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Body.generated.h"

USTRUCT(BlueprintType)
struct FBodyInput : public FMatchInput
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, meta = (Precision = 0.001)) FTrackedTransform Hips;   // a millimetre
};

UCLASS()
class ABody : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(meta = (Position)) FVector HipsAt = FVector::ZeroVector;

	SIMULATE(WithOwner) void Follow(const FBodyInput& In) { HipsAt = In.Hips.Location; }
};
```
:::

## What to know

- **A teleport or a snap turn is a press, not a stick.** Send it as a [command](commands.md), or as a bool that a guess
  lets go of at once.
- **The body turns about the middle of the play area.** A player who stands away from it swings around. To turn them where
  they stand, move the body back by as much as the turn moved the head.
- **The hands come from the player's machine**, so a cheater can put them anywhere. Where a hand reaches something that
  matters, check in the match how far it is from the head ([What a cheater can send](input.md#what-a-cheater-can-send)).
- **Anything tracked is the same**: a phone, a gun, a tracker on a foot. Give each a `TrackedTransform`.
