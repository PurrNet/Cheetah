<!-- Written by the framework's docs tool from its shared page shooter.md: edit that page and write it again, not this file. -->

# A whole small game: an arena shooter

Players who move with WASD, shoot with Space, take 3 hits and come back at their spawn point, a score for each, a
HUD and a burst of particles where a shot lands. Four scripts and a scene. Each part says which rule of simulated
code it shows. [Testing it](testing.md) plays it in a test.

## The player

```csharp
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

- **Every field is the match's**: health, score, where it faces. They are the same on every machine and rolled back
  with the match.
- **An object is shown gliding** from where it was to where the match has it, between ticks. A jump (a respawn, a
  teleport) is shown at once with `entity.Snap()`.

- **A method like `TakeHit`** is plain C# that a simulated method calls: it changes the match as the caller does.

- **`Control` reads the keys of the player who owns the object**: each machine steers its own player, and the
  server runs everyone's.
- **`Input.GetKeyDown`** is one tick's press, however long the key is held.
- **A simulated object is made with `Instantiate`**, and its values are set on the lines right after it.

## The shot

```csharp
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

- **`View(() => ...)`** is what only this machine shows: each machine makes the particles once, after the tick has
  run there. What the lambda reads of the match (`point`) is copied at that line. See [Effects](effects.md).
- **`Destroy(gameObject)`** takes the shot out of the match on every machine.

- **Physics queries** see the match's colliders where the match has them: the players' capsules here. A shot
  that casts ahead each tick can't pass through someone between two ticks. See [Physics](physics.md) for
  rigidbodies, `OnTriggerEnter` and the rest.
- The class is `partial` because of `View`.

## Making a player for each person

```csharp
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

- **A player joining is an event of the match**: its handler runs on every machine as someone joins, the host too, as
  Play starts. Someone who comes back joins again, so it looks for a player of theirs first: a match loaded from a
  checkpoint still has it.
- **`GiveOwnership(player)`** makes the new player theirs: the player's tick then runs with their input.
- **`FindAll<T>()`** is every player in the match, in the same order on every machine.

## The HUD

On Unity 6000.5 and newer, leave out `FindObjectsSortMode.None`: the form with it is deprecated there and
gives a warning.

```csharp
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

Plain code reads the match's objects as this frame shows them, and changes nothing of the match. `isOwner` is
true for the player this machine steers.

## The scene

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
