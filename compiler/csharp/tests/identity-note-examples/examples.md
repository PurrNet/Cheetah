# Identity examples

The comment above a method is the Purr it lowers to: its system's, handler's or command's parameters, the name
aside (`Body.Move` is `system Body_Move(...)`), and after a colon what purrc says of its threads. Each class is a
file of its own under `using PurrNet.Cheetah; using UnityEngine; using static PurrNet.Cheetah.Match;`. What
they name and don't show (`Controls`, `Hit`, `Fighter`, `Placed`, `Arena`, the scene) is the test's `Support.cs`.

```csharp
public class Body : SimulatedIdentity
{
    public Vector2 velocity;
    [Default(20f)] public float radius;

    // system (mut Transform transform, Body body, Time time)
    [Simulate]
    void Move() => transform.localPosition += (Vector3)(velocity * Match.dt);
}

public class Ball : SimulatedIdentity             // no fields: being on the entity is the state
{
    // system (Transform transform, mut Body body, with Ball)
    [Simulate]
    void Bounce()
    {
        var body = GetComponent<Body>();          // needed: a Ball with no Body is an error where it is made
        var at = transform.localPosition;
        if (Mathf.Abs(at.x) > 160) body.velocity.x = -body.velocity.x;
        if (Mathf.Abs(at.y) > 160) body.velocity.y = -body.velocity.y;
    }
}

public class Player : SimulatedIdentity
{
    // system (Controls input, mut Body body, with Player)
    [Simulate]
    void Steer(in Controls input, Body body) => body.velocity = input.move.normalized * 250;
}

public static class Game                          // a player joining is the match's event, sent to no object: static
{
    // event(PlayerJoined joined) ()
    [On<Events.PlayerJoined>]
    static void Join(Events.PlayerJoined joined) => Spawn(new Player(), new Body(), new Owner { player = joined.player });
}
```

```csharp
using PurrNet;

public class Health : SimulatedIdentity
{
    [Default(100)] public int value;

    // system (mut Health health, without Poisoned)
    [Simulate]
    void Regenerate()
    {
        if (HasComponent<Poisoned>()) return;
        value = Mathf.Min(value + 1, 100);
    }

    // event(Hit hit) (mut Health health)
    [On<Hit>]
    void Hurt(Hit hit)
    {
        value -= hit.damage;
        if (value <= 0) Destroy(entity);
    }
}

public class Poisoned : SimulatedIdentity
{
    // system (mut Health health, with Poisoned)
    [Simulate]
    void Drain()
    {
        var health = GetComponent<Health>();
        health.value -= 1;
        if (health.value <= 0) Destroy(entity);
    }
}

public class Clickable : SimulatedIdentity
{
    // A command comes from a player, and says who may send it: here anyone, who is handed to it
    // command() (PlayerID sender, with Clickable)
    [Command]
    public void Poison([Sender] PlayerID sender = default) => AddComponent<Poisoned>();

    // command() (PlayerID sender, with Clickable)
    [Command]
    public void Cure([Sender] PlayerID sender = default) => RemoveComponent<Poisoned>();

    void OnMouseDown() { if (HasComponent<Poisoned>()) Cure(); else Poison(); }    // Unity's: plain C#
}
```

```csharp
public class Turret : SimulatedIdentity
{
    public Health target;                         // set in the Inspector, or by code
    public int power;
    public float reach;

    // system (Turret turret, mut World world): across threads, what its entities change of Health changed after them
    [Simulate]
    void Shoot()
    {
        if (target == null) return;
        target.value -= (int)(power * Mathf.Sqrt(reach));
    }

    // system (Turret turret, mut World world): on one thread, the change being most of what an entity does
    [Simulate]
    void Graze()
    {
        if (target == null) return;
        target.value -= 1;
    }
}

public class Chaser : SimulatedIdentity
{
    public Body target;
    public float speed;

    // system (mut Transform transform, Chaser chaser, Time time, World world): across threads, reading the tick's start
    [Simulate]
    void Chase()
    {
        var seen = target.Previous();
        if (seen == null) return;
        var to = seen.transform.localPosition - transform.localPosition;
        transform.localPosition += to.normalized * speed * Match.dt;
    }
}

public static class Rules                         // code that belongs to no one object: the static spelling
{
    // system (query (Transform transform, with Fighter) rivals, Arena arena): once a tick, its loop's steps on the threads
    [Simulate]
    static void Ring([With<Fighter>] Query<Placed> rivals, in Arena arena)
    {
        foreach (var r in rivals.Parallel())
        {
            if (Vector3.Distance(r.transform.localPosition, arena.center) < arena.radius) continue;
            r.entity.Send(new Hit { damage = 1 });
        }
    }
}
```
