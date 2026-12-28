---
title: A whole small game: an arena shooter
features: [demos, simulated-classes, entities-queries-refs, views-separation, physics-3d]
---

Players who move with WASD, shoot with Space, take 3 hits and come back at their spawn point, a score for each, a
HUD and a burst of particles where a shot lands. Four scripts and a scene. Each part says which rule of simulated
code it shows. [Testing it](testing.md) plays it in a test.

:::web
Start from a new project (`npm create purr arena`, then `cd arena` and `npm install`) and delete `src/runner.ts` and
`src/controls.ts`, the starter's own game. Save the scripts below in `src` as `player.ts`, `shot.ts`, `effects.ts`,
`spawner.ts`, `hud.ts` and `main.ts`, in that order: each imports the others by those names.
:::

## The player

```csharp unity
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Player : SimulatedIdentity
{
    public float speed = 6;
    public int health = 3;
    public int score;
    public Vector3 facing = Vector3.forward;
    public Vector3 spawnPoint;
    public PlayerID player;
    public Projectile projectilePrefab;

    // Where it was made (by the Spawner, or placed in a scene): where it comes back to
    [On<Events.EarlySpawned>]
    void Begin()
    {
        spawnPoint = transform.position;
    }

    // Once a tick, on every machine, with the keys of the player who owns this object
    [Simulate]
    void Control()
    {
        var move = new Vector3(Input.GetAxisRaw("Horizontal"), 0, Input.GetAxisRaw("Vertical"));
        if (move != Vector3.zero)
        {
            facing = move.normalized;
            transform.localPosition += facing * speed * Match.deltaTime;
        }

        if (Input.GetKeyDown(KeyCode.Space))
        {
            var shot = Instantiate(projectilePrefab, transform.position + facing, Quaternion.identity);
            shot.direction = facing;
            shot.shooter = this;
        }
    }

    // Called by a projectile that hit this player, inside the tick: whether the hit knocked it out
    public bool TakeHit()
    {
        health -= 1;
        return health == 0;
    }

    // Once a tick, for every player, owned or not: back to the spawn point at 0 health
    [Simulate]
    void Respawn()
    {
        if (health > 0) return;
        health = 3;
        transform.localPosition = spawnPoint;
        entity.Snap(); // shown there at once, not gliding across the arena
    }
}
```

```gdscript godot file=player.gd
class_name Player
extends Target

@export var speed := 6.0
@export var shot_scene: PackedScene
var facing := Vector3.FORWARD
var spawn_point := Vector3.ZERO


func _ready() -> void:
	Simulated.on(early_spawned, _begin)
	Simulated.on(tick, _control)
	Simulated.on(tick, _respawn)


# Where it was made (by the spawner, or placed in a scene): where it comes back to
func _begin() -> void:
	spawn_point = position


# Once a tick, on every machine, with the keys of the player who owns this node
func _control(_delta: float) -> void:
	var move := Input.get_vector("move_left", "move_right", "move_forward", "move_back")
	var direction := Vector3(move.x, 0.0, move.y)
	linear_velocity = direction * speed
	if direction != Vector3.ZERO:
		facing = direction.normalized()

	if Input.is_action_just_pressed("fire"):
		var shot := shot_scene.instantiate() as Shot
		shot.position = position + facing
		shot.direction = facing
		shot.shooter = self
		add_sibling(shot)


# Once a tick, for every player: back to the spawn point at 0 health
func _respawn(_delta: float) -> void:
	if health > 0:
		return
	health = 3
	position = spawn_point
	Simulated.snap(self)    # shown there at once, not gliding across the arena
```

```csharp godot-csharp file=Player.cs
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class Player : SimulatedRigidBody3D
{
    [Export] public float Speed = 6;
    [Export] public PackedScene ShotScene;
    public int Health = 3;
    public int Score;
    public Vector3 Facing = Vector3.Forward;
    public Vector3 SpawnPoint;

    // Where it was made (by the Spawner, or placed in a scene): where it comes back to
    [On<Events.EarlySpawned>]
    void Begin()
    {
        SpawnPoint = Position;
    }

    // Once a tick, on every machine, with the keys of the player who owns this node
    [Simulate]
    void Control()
    {
        var move = Input.GetVector("move_left", "move_right", "move_forward", "move_back");
        var direction = new Vector3(move.X, 0, move.Y);
        LinearVelocity = direction * Speed;
        if (direction != Vector3.Zero) Facing = direction.Normalized();

        if (Input.IsActionJustPressed("fire"))
        {
            var shot = ShotScene.Instantiate<Shot>();
            shot.Position = Position + Facing;
            shot.Direction = Facing;
            shot.Shooter = this;
            AddSibling(shot);
        }
    }

    // Called by a shot that hit this player, inside the tick: true when it was the last of its health
    public bool TakeHit()
    {
        Health -= 1;
        return Health == 0;
    }

    // Once a tick, for every player, owned or not: back to the spawn point at 0 health
    [Simulate]
    void Respawn()
    {
        if (Health > 0) return;
        Health = 3;
        Position = SpawnPoint;
        Entity.Snap(); // shown there at once, not gliding across the arena
    }
}
```

```ts web file=player.ts
import { defineEntity, Events, Input, Match, on, Physics3D, simulate, Simulated, Vec2, Vec3, type Devices, type i32 } from "@purrnet/cheetah";
import { Shot } from "./shot.js";

// What a player presses, once a tick
export class Controls extends Input {
    move = Vec2.zero;
    fire = false;

    sample(devices: Devices) {
        const k = devices.keyboard;
        this.move = new Vec2((k.d.pressed ? 1 : 0) - (k.a.pressed ? 1 : 0), (k.w.pressed ? 1 : 0) - (k.s.pressed ? 1 : 0));
        this.fire = k.space.down;
    }
}

export class PlayerState extends Simulated {
    speed = 6;
    health: i32 = 3;
    score: i32 = 0;
    facing = Vec3.back;
    spawnPoint = Vec3.zero;

    // Where it was made (by the spawner): where it comes back to
    @on(Events.EarlySpawned) begin() {
        this.spawnPoint = this.position;
    }

    // Once a tick, on every machine, for the player who owns this entity, with their keys
    @simulate control(controls: Controls, controller: Physics3D.CharacterController) {
        const move = new Vec3(controls.move.x, 0, -controls.move.y);
        if (move.lengthSq() > 0) {
            this.facing = move.normalized();
            controller.move(this.facing.scale(this.speed * Match.deltaTime));
        }

        if (controls.fire) {
            Shot.spawn({
                position: this.position.add(this.facing),
                state: { shooter: this },
                body: { velocity: this.facing.scale(12) },
            });
        }
    }

    // Called by a shot that hit this player, inside the tick
    takeHit(): void {
        this.health -= 1;
    }

    // Once a tick, for every player: back to the spawn point at 0 health
    @simulate respawn() {
        if (this.health > 0) return;
        this.health = 3;
        this.position = this.spawnPoint;
        this.snap(); // shown there at once, not gliding across the arena
    }
}

// A player: a capsule that walks, with its state
export const Player = defineEntity({
    state: PlayerState,
    controller: new Physics3D.CharacterController({ radius: 0.5, height: 2 }),
});
```

```cpp unreal file=ArenaPlayer.h
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "ArenaPlayer.generated.h"

class AProjectile;

UCLASS()
class AArenaPlayer : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) float Speed = 600;
	UPROPERTY(EditAnywhere) TSubclassOf<AProjectile> ProjectileClass;
	UPROPERTY() int32 Health = 3;
	UPROPERTY() int32 Score = 0;
	UPROPERTY() FVector Facing = FVector::ForwardVector;
	UPROPERTY() FVector SpawnPoint = FVector::ZeroVector;
	UPROPERTY() FPlayerID Player;

	// Where it was made (by the Spawner, or placed in a level): where it comes back to
	ON(EarlySpawned) void Begin()
	{
		SpawnPoint = GetActorLocation();
	}

	// Once a tick, on every machine, for the player who owns this Actor, with their keys
	SIMULATE(WithOwner) void Control();

	// Called by a projectile that hit this player, inside the tick: whether the hit knocked it out
	bool TakeHit()
	{
		Health -= 1;
		return Health == 0;
	}

	// Once a tick, for every player, owned or not: back to the spawn point at 0 health
	SIMULATE() void Respawn()
	{
		if (Health > 0) return;
		Health = 3;
		TeleportTo(SpawnPoint, GetActorRotation()); // Shown there at once, not gliding across the arena
	}
};
```

:::unreal
It makes projectiles, and they hit it. As in any Unreal project, the header that would include the other's says
`class AProjectile;`, and what needs the class whole goes in the `.cpp`:

```cpp unreal file=ArenaPlayer.cpp
#include "ArenaPlayer.h"

#include "Projectile.h"

void AArenaPlayer::Control()
{
	FVector Way = FVector::ZeroVector;
	if (Input::IsKeyDown(EKeys::W)) Way.X += 1;
	if (Input::IsKeyDown(EKeys::S)) Way.X -= 1;
	if (Input::IsKeyDown(EKeys::D)) Way.Y += 1;
	if (Input::IsKeyDown(EKeys::A)) Way.Y -= 1;
	if (!Way.IsZero())
	{
		Facing = Way.GetSafeNormal();
		AddActorWorldOffset(Facing * Speed * Match::DeltaTime());
	}

	if (Input::WasKeyJustPressed(EKeys::SpaceBar))
	{
		AProjectile* Shot = Match::Spawn(ProjectileClass, GetActorLocation() + Facing * 100);
		Shot->Direction = Facing;
		Shot->Shooter = this;
	}
}
```
:::

- **Every field is the match's**: health, score, where it faces. They are the same on every machine and rolled back
  with the match.
- **An object is shown gliding** from where it was to where the match has it, between ticks. A jump (a respawn, a
  teleport) is shown at once with {{snap}}.

:::unity godot-csharp
- **A method like `TakeHit`** is plain C# that a simulated method calls: it changes the match as the caller does.
:::

:::unity
- **`Control` reads the keys of the player who owns the object**: each machine steers its own player, and the
  server runs everyone's.
- **`Input.GetKeyDown`** is one tick's press, however long the key is held.
- **A simulated object is made with `Instantiate`**, and its values are set on the lines right after it.
:::

:::godot-csharp
- **`Control` reads the keys of the player who owns the node**: each machine steers its own player, and the server
  runs everyone's.
- **`Input.IsActionJustPressed`** is one tick's press, however long the key is held. The actions are the project's
  Input Map.
- **A simulated node is made with `Instantiate<T>()` and `AddSibling`**, and its values are set on the lines between.
:::

:::godot
What a shot can hit is the player's base class, in a script of its own:

```gdscript godot file=target.gd
class_name Target
extends SimulatedRigidBody3D

var health := 3
var score := 0


# Called by a shot that hit this one, inside the tick: whether the hit knocked it out
func take_hit() -> bool:
	health -= 1
	return health == 0
```

The player names `Shot`, so the shot names `Target` and not `Player`. On Windows, Godot can crash as it closes when two
scripts name each other ([Testing](testing.md)).

- **A function like `take_hit`** is called on another simulated node as in GDScript, typed with its class
  (`(body as Target).take_hit()`): it runs inside the tick and changes that node there.
- **Input is the keys of the player who owns the node** (`give_ownership`): each machine steers its own player, and
  the server runs everyone's. A node nobody owns reads the server's player.
- **`Input.is_action_just_pressed`** is one tick's press, however long the key is held. The actions are the project's
  Input Map.
- **A simulated node is made with `instantiate()` and `add_sibling`**, and its values are set on the lines between.
:::

:::web
- **A method like `takeHit`** is plain TypeScript that a simulated method calls: it changes the match as the caller
  does. One that changes another entity is called on its own line.
- **An `Input` class** says what a player presses. A `@simulate` method that takes it gets the input of the player who
  owns the entity: each machine steers its own player, and the server runs everyone's. An entity nobody owns reads the
  server's.
- **`k.space.down`** is one tick's press, however long the key is held.
- **A simulated entity is made with `spawn`**, its state's values given in `state`.
:::

:::unreal
- **A method like `TakeHit`** is plain C++ that a simulated method calls: it changes the match, inside the tick. A
  widget or a `Tick` that wants to change the match sends a [command](commands.md) instead.
- **`WithOwner`** runs `Control` only for an Actor a player owns, with that player's keys: on every machine, whoever
  owns it. `Input::` is that player's input, not this keyboard's.
:::

## The shot

```csharp unity
using PurrNet.Cheetah;
using UnityEngine;

public partial class Projectile : SimulatedIdentity
{
    public float speed = 12;
    public float age;
    public Vector3 direction;
    public Player shooter;
    public GameObject hitEffect; // a particle prefab: only shown, never part of the match

    [Simulate]
    void Fly()
    {
        var step = speed * Match.deltaTime;
        if (Physics.SphereCast(transform.position, 0.2f, direction, out RaycastHit hit, step))
        {
            var target = hit.transform.GetComponent<Player>();
            if (target != null && target != shooter && target.TakeHit() && shooter != null) shooter.score += 1;
            var point = hit.point;
            View(() => Instantiate(hitEffect, point, Quaternion.identity));
            Destroy(gameObject);
            return;
        }

        transform.localPosition += direction * step;
        age += Match.deltaTime;
        if (age >= 2) Destroy(gameObject);
    }
}
```

```gdscript godot file=shot.gd
class_name Shot
extends SimulatedArea3D

@export var speed := 12.0
@export var hit_effect: PackedScene     # a particle scene: only shown, never part of the match
var age := 0.0
var direction := Vector3.FORWARD
var shooter: Target


func _ready() -> void:
	Simulated.on(tick, _fly)
	Simulated.on(body_entered, _touched)


func _fly(delta: float) -> void:
	position += direction * speed * delta
	age += delta
	if age >= 2.0:
		queue_free()


func _touched(body: Node3D) -> void:
	if body == shooter:
		return
	if body is Target and (body as Target).take_hit() and shooter != null:
		shooter.score += 1
	var point := position
	Simulated.view(func(): _burst(point))
	queue_free()


func _burst(at: Vector3) -> void:
	var burst := hit_effect.instantiate() as Node3D
	burst.position = at
	add_sibling(burst)
```

```csharp godot-csharp file=Shot.cs
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class Shot : SimulatedArea3D
{
    [Export] public float Speed = 12;
    [Export] public PackedScene HitEffect; // a particle scene: only shown, never part of the match
    public float Age;
    public Vector3 Direction;
    public Player Shooter;

    [Simulate]
    void Fly()
    {
        Position += Direction * Speed * Match.DeltaTime;
        Age += Match.DeltaTime;
        if (Age >= 2) QueueFree();
    }

    [On<Events.Touched>]
    void Hit(Events.Touched touched)
    {
        if (touched.Other == Shooter) return;
        if (touched.Other is Player target && target.TakeHit() && Shooter != null) Shooter.Score += 1;
        var point = Position;
        View(() =>
        {
            var burst = HitEffect.Instantiate<Node3D>();
            burst.Position = point;
            AddSibling(burst);
        });
        QueueFree();
    }
}
```

```ts web file=shot.ts
import { defineEntity, Match, on, Physics3D, simulate, Simulated, View, type f32 } from "@purrnet/cheetah";
import { PlayerState } from "./player.js";
import { burst } from "./effects.js";

export class ShotState extends Simulated {
    age: f32 = 0;
    shooter: PlayerState | null = null;

    @simulate fly() {
        this.age += Match.deltaTime;
        if (this.age >= 2) this.destroy();
    }

    @on(Physics3D.Touched) hit(e: Physics3D.Touched) {
        const other = e.other;
        if (other === this.shooter) return;
        const shooter = this.shooter;
        if (other instanceof PlayerState) {
            other.takeHit();
            if (other.health === 0 && shooter !== null) shooter.score += 1;
        }
        const point = this.position;
        View(() => burst(point)); // particles on the page: only shown, never part of the match
        this.destroy();
    }
}

// A shot: a small sphere with no gravity that feels what it touches, and flies at the speed it was given
export const Shot = defineEntity({
    state: ShotState,
    body: new Physics3D.Body({ type: "dynamic", gravityScale: 0, bullet: true }),
    sphere: new Physics3D.SphereCollider({ radius: 0.2, trigger: true }),
});
```

```cpp unreal file=Projectile.h
#pragma once

#include "CoreMinimal.h"
#include "ArenaPlayer.h"
#include "Kismet/GameplayStatics.h"
#include "Projectile.generated.h"

UCLASS()
class AProjectile : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) float Speed = 1200;
	UPROPERTY(EditAnywhere) TObjectPtr<UParticleSystem> HitEffect; // Only shown, never part of the match
	UPROPERTY() float Age = 0;
	UPROPERTY() FVector Direction = FVector::ForwardVector;
	UPROPERTY() TObjectPtr<AArenaPlayer> Shooter;

	SIMULATE() void Fly()
	{
		const FVector From = GetActorLocation();
		const FVector Step = Direction * Speed * Match::DeltaTime();
		FHitResult Hit;
		if (Match::SphereTrace(Hit, From, From + Step, 20))
		{
			AArenaPlayer* Target = Cast<AArenaPlayer>(Hit.GetActor());
			if (Target && Target != Shooter && Target->TakeHit() && Shooter) Shooter->Score += 1;
			ShowHit(Hit.ImpactPoint);
			Destroy();
			return;
		}

		AddActorWorldOffset(Step);
		Age += Match::DeltaTime();
		if (Age >= 2) Destroy();
	}

	VIEW_CALL() UFUNCTION() void ShowHit(const FVector& At)
	{
		UGameplayStatics::SpawnEmitterAtLocation(this, HitEffect, At);
	}
};
```

- **{{view-lambda}}** is what only this machine shows: each machine makes the particles once, after the tick has
  run there. What the lambda reads of the match (`point`) is copied at that line. See [Effects](effects.md).
- **{{destroy}}** takes the shot out of the match on every machine.

:::unity
- **Physics queries** see the match's colliders where the match has them: the players' capsules here. A shot
  that casts ahead each tick can't pass through someone between two ticks. See [Physics](physics.md) for
  rigidbodies, `OnTriggerEnter` and the rest.
- The class is `partial` because of `View`.
:::

:::godot godot-csharp web
- **The match's physics** says what the shot touches: the players' capsules here, where the match has them. See
  [Physics](physics.md).
:::

:::web
The particles are the page's own, made with Three.js. `main.ts` adds `effects` to its scene:

```ts web file=effects.ts
import * as THREE from "three";
import type { Vec3 } from "@purrnet/cheetah";

export const effects = new THREE.Group();

const shape = new THREE.SphereGeometry(0.08);
const paint = new THREE.MeshBasicMaterial({ color: "#ffd75e" });

// Sparks that fly out from a point and are gone in 0.4 seconds
export function burst(at: Vec3): void {
    const ways = Array.from({ length: 12 }, () => new THREE.Vector3().randomDirection());
    const sparks = ways.map(() => new THREE.Mesh(shape, paint));
    const group = new THREE.Group().add(...sparks);
    group.position.set(at.x, at.y, at.z);
    effects.add(group);

    const began = performance.now();
    const fly = () => {
        const age = (performance.now() - began) / 1000;
        if (age > 0.4) return void group.removeFromParent();
        sparks.forEach((spark, i) => spark.position.copy(ways[i]!).multiplyScalar(age * 4));
        requestAnimationFrame(fly);
    };
    fly();
}
```
:::

:::godot-csharp
- The class is `partial` because of `View`.
:::

:::unreal
- **Traces** see the match's collision where the match has it: the players' here, whose Actors are Movable, and the level's
  floor and walls. A shape is met where its Collision Presets block the trace's channel, Visibility if none is given. The rest
  is in [Physics](physics.md).
:::

## Making a player for each person

```csharp unity
using PurrNet.Cheetah;
using UnityEngine;

public class Spawner : SimulatedIdentity
{
    public Player playerPrefab;
    public Vector3[] spawnPoints = { new Vector3(-6, 1, -6), new Vector3(6, 1, 6), new Vector3(-6, 1, 6), new Vector3(6, 1, -6) };
    public int joined;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        foreach (var theirs in FindAll<Player>())
            if (theirs.player == e.player) return; // They came back, and still have it

        var point = spawnPoints[joined % spawnPoints.Length];
        var body = Instantiate(playerPrefab, point, Quaternion.identity);
        body.player = e.player;
        body.GiveOwnership(e.player);
        joined++;
    }

    [On<Events.PlayerLeft>]
    void Leave(Events.PlayerLeft e)
    {
        foreach (var body in FindAll<Player>())
            if (body.player == e.player) Destroy(body.gameObject);
    }
}
```

```gdscript godot file=spawner.gd
class_name Spawner
extends SimulatedIdentity

@export var player_scene: PackedScene
var joined := 0


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _join)
	Simulated.on(Simulated.player_left, _leave)


func _join(player: int) -> void:
	for theirs: Player in Simulated.find_all(Player):
		if theirs.owner_id == player:
			return   # They came back, and still have it

	var body := player_scene.instantiate() as Player
	body.position = spawn_point(joined)
	body.give_ownership(player)
	add_sibling(body)
	joined += 1


func _leave(player: int) -> void:
	for body: Player in Simulated.find_all(Player):
		if body.owner_id == player:
			body.queue_free()


# The arena's four corners, in the order players join
func spawn_point(i: int) -> Vector3:
	var x := -6.0 if i % 2 == 0 else 6.0
	var z := -6.0 if i % 4 < 2 else 6.0
	return Vector3(x, 1.0, z)
```

```csharp godot-csharp file=Spawner.cs
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class Spawner : SimulatedIdentity
{
    [Export] public PackedScene PlayerScene;
    public int Joined;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        foreach (var theirs in FindAll<Player>())
            if (theirs.OwnerId == e.Player) return;   // They came back, and still have it

        var body = PlayerScene.Instantiate<Player>();
        body.Position = SpawnPoint(Joined);
        body.GiveOwnership(e.Player);
        AddSibling(body);
        Joined++;
    }

    [On<Events.PlayerLeft>]
    void Leave(Events.PlayerLeft e)
    {
        foreach (var body in FindAll<Player>())
            if (body.OwnerId == e.Player) body.QueueFree();
    }

    // The arena's four corners, in the order players join
    Vector3 SpawnPoint(int i)
    {
        float x = i % 2 == 0 ? -6 : 6;
        float z = i % 4 < 2 ? -6 : 6;
        return new Vector3(x, 1, z);
    }
}
```

```ts web file=spawner.ts
import { Events, on, Simulated, Vec3, type i32 } from "@purrnet/cheetah";
import { Player } from "./player.js";

export class Spawner extends Simulated {
    static joined: i32 = 0;

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        for (const theirs of Player.findAll())
            if (theirs.owner === e.player) return;   // They came back, and still have it

        const i: i32 = Spawner.joined;
        Player.spawn({ owner: e.player, position: new Vec3(i % 2 === 0 ? -6 : 6, 1, i % 4 < 2 ? -6 : 6) });
        Spawner.joined += 1;
    }

    @on(Events.PlayerLeft) static leave(e: Events.PlayerLeft) {
        for (const body of Player.findAll())
            if (body.owner === e.player) body.destroy();
    }
}
```

```tscn godot support file=shot.tscn
[gd_scene load_steps=4 format=3]

[ext_resource type="Script" path="res://shot.gd" id="1"]
[ext_resource type="PackedScene" path="res://burst.tscn" id="2"]
[sub_resource type="SphereShape3D" id="s"]
radius = 0.2

[node name="Shot" type="Area3D"]
script = ExtResource("1")
hit_effect = ExtResource("2")

[node name="Shape" type="CollisionShape3D" parent="."]
shape = SubResource("s")
```

```tscn godot support file=burst.tscn
[gd_scene format=3]

[node name="Burst" type="GPUParticles3D"]
emitting = true
one_shot = true
```

```tscn godot support file=player.tscn
[gd_scene load_steps=5 format=3]

[ext_resource type="Script" path="res://player.gd" id="1"]
[ext_resource type="PackedScene" path="res://shot.tscn" id="2"]
[sub_resource type="CapsuleShape3D" id="s"]
[sub_resource type="CapsuleMesh" id="m"]

[node name="Player" type="RigidBody3D"]
lock_rotation = true
script = ExtResource("1")
shot_scene = ExtResource("2")

[node name="Shape" type="CollisionShape3D" parent="."]
shape = SubResource("s")

[node name="Body" type="MeshInstance3D" parent="."]
mesh = SubResource("m")
```

```tscn godot support file=main.tscn
[gd_scene load_steps=3 format=3]

[ext_resource type="Script" path="res://spawner.gd" id="1"]
[ext_resource type="PackedScene" path="res://player.tscn" id="2"]

[node name="Main" type="Node3D"]

[node name="Spawner" type="Node3D" parent="."]
script = ExtResource("1")
player_scene = ExtResource("2")
```

```cpp unreal file=Spawner.h
#pragma once

#include "CoreMinimal.h"
#include "ArenaPlayer.h"
#include "Spawner.generated.h"

UCLASS()
class ASpawner : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TSubclassOf<AArenaPlayer> PlayerClass;
	UPROPERTY(EditAnywhere) TArray<FVector> SpawnPoints = { FVector(-600, -600, 100), FVector(600, 600, 100), FVector(-600, 600, 100), FVector(600, -600, 100) };
	UPROPERTY() int32 Joined = 0;

	ON(PlayerJoined) void Join(FPlayerID Player)
	{
		for (AArenaPlayer* Theirs : Match::FindAll<AArenaPlayer>())
		{
			if (Theirs->Player == Player) return; // They came back, and still have it
		}

		AArenaPlayer* Body = Match::Spawn(PlayerClass, SpawnPoints[Joined % SpawnPoints.Num()]);
		Body->Player = Player;
		Body->GiveOwnership(Player);
		Joined++;
	}

	ON(PlayerLeft) void Leave(FPlayerID Player)
	{
		for (AArenaPlayer* Body : Match::FindAll<AArenaPlayer>())
		{
			if (Body->Player == Player) Body->Destroy();
		}
	}
};
```

- **A player joining is an event of the match**: its handler runs on every machine as someone joins, the host too, as
  Play starts. Someone who comes back joins again, so it looks for a player of theirs first: a match loaded from a
  checkpoint still has it.
- **{{give-ownership}}** makes the new player theirs: the player's tick then runs with their input.
- **{{find-all}}** is every player in the match, in the same order on every machine.

## The HUD

:::unity
On Unity 6000.5 and newer, leave out `FindObjectsSortMode.None`: the form with it is deprecated there and
gives a warning.
:::

```csharp unity
using UnityEngine;
using UnityEngine.UI;

public class Hud : MonoBehaviour
{
    public Text scores;
    public Text health;

    void Update()
    {
        var text = "";
        foreach (var p in FindObjectsByType<Player>(FindObjectsSortMode.None))
        {
            text += $"Player {p.player}: {p.score}\n";
            if (p.isOwner) health.text = $"Health: {p.health}";
        }
        scores.text = text;
    }
}
```

```gdscript godot file=hud.gd
extends CanvasLayer

@export var scores: Label
@export var health: Label


func _process(_delta: float) -> void:
	var text := ""
	for p: Player in Simulated.find_all(Player):
		text += "Player %d: %d\n" % [p.owner_id, p.score]
		if p.is_owner:
			health.text = "Health: %d" % p.health
	scores.text = text
```

```csharp godot-csharp file=Hud.cs
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class Hud : CanvasLayer
{
    [Export] public Label Scores;
    [Export] public Label Health;

    public override void _Process(double delta)
    {
        var text = "";
        foreach (var p in Match.FindAll<Player>())
        {
            text += $"Player {p.OwnerId}: {p.Score}\n";
            if (p.IsOwner) Health.Text = $"Health: {p.Health}";
        }
        Scores.Text = text;
    }
}
```

```ts web file=hud.ts
import type { Simulation } from "@purrnet/three";
import { Player } from "./player.js";

// Called by the page each frame, after sim.frame()
export function showHud(sim: Simulation, scores: HTMLElement, health: HTMLElement): void {
    let text = "";
    for (const p of sim.entities(Player)) {
        text += `Player ${p.state.owner}: ${p.state.score}\n`;
        if (p.isOwner) health.textContent = `Health: ${p.state.health}`;
    }
    scores.textContent = text;
}
```

```cpp unreal file=ScoreHud.h
#pragma once

#include "CoreMinimal.h"
#include "ArenaPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "ScoreHud.generated.h"

UCLASS()
class AScoreHud : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override
	{
		Super::DrawHUD();
		float Y = 20;
		for (const AArenaPlayer* One : TActorRange<AArenaPlayer>(GetWorld()))
		{
			DrawText(FString::Printf(TEXT("Player %d: %d"), One->Player.Number, One->Score), FLinearColor::White, 20, Y, nullptr, 2);
			if (One->IsOwner()) DrawText(FString::Printf(TEXT("Health: %d"), One->Health), FLinearColor::White, 400, 20, nullptr, 2);
			Y += 40;
		}
	}
};
```

Plain code reads the match's objects as this frame shows them, and changes nothing of the match. {{is-owner}} is
true for the player this machine steers.

## The scene

:::unity
1. **The shot**: a sphere scaled to 0.4 with its collider removed (it casts for hits itself), with `Projectile`.
   Set **Hit Effect** to a prefab of a short `ParticleSystem` (not looping, **Stop Action** Destroy). Make it a
   prefab and delete it from the scene.
2. **The player**: a capsule, with `Player`, its **Projectile Prefab** set to the shot. Make it a prefab and delete
   it from the scene.
3. **The arena**: a plane for the floor, scaled to 2. An empty GameObject with `Spawner`, its **Player Prefab** set
   to the player.
4. **The HUD**: a Canvas with two `Text`s and `Hud`, its **Scores** and **Health** set to them.
5. Save the scene and press Play: you are a capsule, WASD moves it and Space shoots. Others join with the Host and
   Join menu ([Getting started](getting-started.md)).

An editor script can make all of this (`PrefabUtility.SaveAsPrefabAsset`, `EditorSceneManager.SaveScene`), as Unity's
editor API makes anything; the package needs nothing more of a scene than its simulated scripts.
:::

:::godot godot-csharp
1. **The actions**: in **Project Settings > Input Map**, add `move_left`, `move_right`, `move_forward` and
   `move_back` (A, D, W, S) and `fire` (Space).
2. **The shot**: an `Area3D` with the shot's script, a `CollisionShape3D` (a sphere of radius 0.2) and a small
   `MeshInstance3D`. Set **Hit Effect** to a scene of a short `GPUParticles3D` (**One Shot** on, **Emitting** on).
   Save it as `shot.tscn`.
3. **The player**: a `RigidBody3D` with the player's script and **Lock Rotation** on, a `CollisionShape3D` (a capsule)
   and a `MeshInstance3D` (a capsule). Set **Shot Scene** to `shot.tscn`. Save it as `player.tscn`.
4. **The arena**: the main scene, a `Node3D` with a floor (a `StaticBody3D` with a box shape and a mesh), a camera,
   a light, and a `Node3D` with the spawner's script, its **Player Scene** set to `player.tscn`.
5. **The HUD**: a `CanvasLayer` with two `Label`s and the HUD's script, its **Scores** and **Health** set to them.
6. Press Play: you are a capsule, WASD moves it and Space shoots. Others join as
   [Getting started](getting-started.md) says.
:::

:::web
The HUD needs two elements to write in. In `index.html`, replace the starter's `<div id="hud"></div>` with:

```html
<div id="hud"><div id="health"></div><pre id="scores"></pre></div>
```

The page loads the game and draws it with Three.js, on the canvas `index.html` has:

```ts web file=main.ts
import * as THREE from "three";
import { Simulation } from "@purrnet/three";
import { game } from "./game/game.js";   // written by the build
import { Player } from "./player.js";
import { Shot } from "./shot.js";
import { effects } from "./effects.js";
import { showHud } from "./hud.js";

const canvas = document.querySelector<HTMLCanvasElement>("#game")!;
const renderer = new THREE.WebGLRenderer({ canvas });
renderer.setSize(canvas.clientWidth, canvas.clientHeight, false);
const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(55, canvas.clientWidth / canvas.clientHeight, 0.1, 200);
camera.position.set(0, 14, 14);
camera.lookAt(0, 0, 0);
scene.add(new THREE.HemisphereLight("#ffffff", "#444444", 2), effects);
const floor = new THREE.Mesh(new THREE.BoxGeometry(20, 0.1, 20), new THREE.MeshStandardMaterial());
floor.position.y = -0.05;
scene.add(floor);

const scores = document.querySelector<HTMLElement>("#scores")!;
const health = document.querySelector<HTMLElement>("#health")!;

const sim = await Simulation.load(game, { scene, canvas, start: true });
sim.models(Player, () => new THREE.Mesh(new THREE.CapsuleGeometry(0.5, 1), new THREE.MeshStandardMaterial()));
sim.models(Shot, () => new THREE.Mesh(new THREE.SphereGeometry(0.2), new THREE.MeshStandardMaterial()));

renderer.setAnimationLoop(() => {
    sim.frame();
    showHud(sim, scores, health);
    renderer.render(scene, camera);
});
```

```ts web support file=game/game.ts
import type { Game } from "@purrnet/cheetah";

export declare const game: Game;
```

The match has no floor of its own here: players walk on a plane at the height they were made at. Run `npm run dev`:
you are a capsule, WASD moves it and Space shoots. Others join as [Getting started](getting-started.md) says.
:::

:::unreal
Build the project, then in the editor:

1. **The shot**: a Blueprint class of **Projectile**, with a **Sphere** component scaled to 0.4, its **Collision Presets**
   NoCollision (it traces for hits itself). Set **Hit Effect** to a short particle system, not looping.
2. **The player**: a Blueprint class of **Arena Player**, with a **Cylinder** component, its **Collision Presets**
   BlockAllDynamic. Set **Projectile Class** to the shot's Blueprint.
3. **The arena**: a level with a floor, a light and a **Camera Actor** looking down on it, its **Auto Activate for Player** set
   to Player 0. Drag in a **Spawner**, and set its **Player Class** to the player's Blueprint.
4. **The HUD**: a Game Mode Blueprint with **HUD Class** Score Hud and **Default Pawn Class** None, set as the level's
   **GameMode Override** in World Settings.
5. Save the level and press Play: you are a cylinder, WASD moves it and Space shoots. Others join as
   [Getting started](getting-started.md) says.
:::
