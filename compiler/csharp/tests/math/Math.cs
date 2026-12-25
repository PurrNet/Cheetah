// The twin of ../identity-math in static methods, whose schedule must be this one's. Unity's math is the same C# in
// both: a SmoothDamp with no step given is handed the tick's length here too, and its method the clock, with no
// parameter written. `Time` here is Purr's, whose `deltaTime` is the tick's as Unity's is in an identity.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Debug = UnityEngine.Debug;
using Random = UnityEngine.Random;
using Time = PurrNet.Cheetah.Builtins.Time;
using Transform = PurrNet.Cheetah.Builtins.Transform;

[assembly: Settings(title = "Math", tickRate = 60, maxPlayers = 1)]

public struct Main : IScene { }

public struct Mark : IComponent
{
    public Vector3 at;
    public int worth;
}

public struct MarkRow : IRow
{
    public Entity entity;
    public Mark mark;
}

public struct Scout : IComponent
{
    public Vector3 at;
    public Entity nearest, richest;
    public float nearestDistance, farthest, least;
    public bool none;
    [Default(0.05f)] public float countdown;
    [Default(2f)] public float reach;
    public Vector2 spot;
    public Vector3 inside;
    public Vector2 low, high;
    public Rect bounds;
    public int ticks;
}

public struct Follower : IComponent
{
    [Default(10f)] public float target;
    [Default(0.3f)] public float smoothTime;
    [Default(5f)] public float maxSpeed;
    [Default(200f)] public float turnSpeed;
    [Default(0.02f)] public float step;
    public Vector2 target2;
    public Vector3 target3;

    public float all, allVelocity;
    public float limited, limitedVelocity;
    public float free, freeVelocity;
    public float unlimited, unlimitedVelocity;
    [Default(350f)] public float angle;
    public float angleVelocity;
    [Default(350f)] public float angleLimited;
    public float angleLimitedVelocity;
    [Default(350f)] public float angleFree;
    public float angleFreeVelocity;
    public Vector2 flat, flatVelocity, flatLimited, flatLimitedVelocity, flatFree, flatFreeVelocity;
    public Vector3 at, atVelocity, atLimited, atLimitedVelocity, atFree, atFreeVelocity;
}

public struct Turret : IComponent
{
    public Quaternion rotation;
    public Quaternion made;
    public Quaternion doubled;
    public Vector3 angles, set, own;
    public float yaw, tilt;
}

public static class Lines
{
    [Simulate]
    static void Ease(ref Follower follower)
    {
        follower.all = Mathf.SmoothDamp(follower.all, follower.target, ref follower.allVelocity, follower.smoothTime, follower.maxSpeed, follower.step);
        follower.limited = Mathf.SmoothDamp(follower.limited, follower.target, ref follower.limitedVelocity, follower.smoothTime, follower.maxSpeed);
        follower.free = Mathf.SmoothDamp(follower.free, follower.target, ref follower.freeVelocity, follower.smoothTime);
        follower.unlimited = Mathf.SmoothDamp(follower.unlimited, follower.target, ref follower.unlimitedVelocity, follower.smoothTime, Mathf.Infinity, Match.deltaTime);
    }

    [Simulate]
    static void Turn(ref Follower follower)
    {
        follower.angle = Mathf.SmoothDampAngle(follower.angle, follower.target, ref follower.angleVelocity, follower.smoothTime, follower.turnSpeed, follower.step);
        follower.angleLimited = Mathf.SmoothDampAngle(follower.angleLimited, follower.target, ref follower.angleLimitedVelocity, follower.smoothTime, follower.turnSpeed);
        follower.angleFree = Mathf.SmoothDampAngle(follower.angleFree, follower.target, ref follower.angleFreeVelocity, follower.smoothTime);
    }

    [Simulate]
    static void Glide(ref Follower follower)
    {
        follower.flat = Vector2.SmoothDamp(follower.flat, follower.target2, ref follower.flatVelocity, follower.smoothTime, follower.maxSpeed, follower.step);
        follower.flatLimited = Vector2.SmoothDamp(follower.flatLimited, follower.target2, ref follower.flatLimitedVelocity, follower.smoothTime, follower.maxSpeed);
        follower.flatFree = Vector2.SmoothDamp(follower.flatFree, follower.target2, ref follower.flatFreeVelocity, follower.smoothTime);
        follower.at = Vector3.SmoothDamp(follower.at, follower.target3, ref follower.atVelocity, follower.smoothTime, follower.maxSpeed, follower.step);
        follower.atLimited = Vector3.SmoothDamp(follower.atLimited, follower.target3, ref follower.atLimitedVelocity, follower.smoothTime, follower.maxSpeed);
        follower.atFree = Vector3.SmoothDamp(follower.atFree, follower.target3, ref follower.atFreeVelocity, follower.smoothTime);
    }

    [Simulate]
    static void Settle(ref Transform transform, in Follower follower)
    {
        Vector3 speed = Vector3.zero;
        transform.localPosition = Vector3.SmoothDamp(transform.localPosition, follower.target3, ref speed, follower.smoothTime);
    }

    [Simulate]
    static void Nearest(ref Scout scout, Query<MarkRow> everyMark)
    {
        float shortestDistance = Mathf.Infinity;
        Entity found = default;
        foreach (var mark in everyMark)
        {
            float distance = Vector3.Distance(scout.at, mark.mark.at);
            if (distance < shortestDistance && distance <= scout.reach)
            {
                shortestDistance = distance;
                found = mark.entity;
            }
        }
        scout.nearest = found;
        scout.none = shortestDistance == Mathf.Infinity;
        if (shortestDistance < Mathf.Infinity) scout.nearestDistance = shortestDistance;
    }

    [Simulate]
    static void Farthest(ref Scout scout, Query<MarkRow> everyMark)
    {
        float longest = float.NegativeInfinity;
        float shortest = float.PositiveInfinity;
        float most = -Mathf.Infinity;
        float fewest = -Mathf.NegativeInfinity;
        Entity best = default;
        foreach (var mark in everyMark)
        {
            float distance = (mark.mark.at - scout.at).magnitude;
            if (distance > longest) longest = distance;
            shortest = Mathf.Min(shortest, distance);
            if (mark.mark.worth > most)
            {
                most = mark.mark.worth;
                best = mark.entity;
            }
            if (mark.mark.worth < fewest) fewest = mark.mark.worth;
        }
        scout.richest = best;
        if (longest != Mathf.NegativeInfinity) scout.farthest = longest;
        scout.least = Mathf.Min(fewest, 100f) + (shortest < scout.reach ? 0f : 0.5f);
    }

    [Simulate]
    static void Counts(ref Scout scout, in Time time)
    {
        scout.ticks += 1;
        scout.countdown -= time.dt;
        scout.countdown = Mathf.Clamp(scout.countdown, 0f, Mathf.Infinity);
        scout.reach = Mathf.Max(scout.reach, Mathf.NegativeInfinity);
    }

    [Simulate]
    static void Scatter(ref Scout scout)
    {
        scout.spot = Random.insideUnitCircle * 3f;
        scout.inside = Random.insideUnitSphere;
    }

    [Simulate]
    static void Bounds(ref Scout scout) => scout.bounds = Rect.MinMaxRect(scout.low.x, scout.low.y, scout.high.x, scout.high.y);

    [Simulate]
    static void Warns(in Scout scout)
    {
        if (scout.ticks == 2) Debug.LogWarning("nothing in reach");
        if (scout.ticks == 3) Debug.LogError(scout.ticks);
        if (scout.ticks == 4) Debug.LogWarning($"reach {scout.reach}");
        if (scout.ticks == 5) Debug.LogError("lost " + scout.ticks);
    }

    [Simulate]
    static void Reads(in Transform transform, ref Turret turret)
    {
        turret.angles = turret.rotation.eulerAngles;
        turret.yaw = turret.rotation.eulerAngles.y;
        turret.tilt = ((Quaternion)transform.localRotation).eulerAngles.x;
        turret.own = ((Quaternion)transform.localRotation).eulerAngles;
        if (turret.tilt > 180f) turret.tilt -= 360f;
    }

    [Simulate]
    static void Sets(ref Transform transform, ref Turret turret)
    {
        turret.made.eulerAngles = turret.set;
        turret.doubled.eulerAngles = turret.set + turret.set;
        var turned = Quaternion.identity;
        turned.eulerAngles = new Vector3(turret.set.x, turret.yaw + 90f, 0f);
        transform.localRotation = turned;
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Mark { at = new Vector3(3, 0, 4), worth = 2 });
        Spawn(new Mark { at = new Vector3(-1, 0, 1), worth = 5 });
        Spawn(new Mark { at = new Vector3(6, 0, -8), worth = 3 });
        Spawn(new Scout { low = new Vector2(-2f, -1f), high = new Vector2(2f, 3f) });
        Spawn(new Follower { target2 = new Vector2(3f, -4f), target3 = new Vector3(1f, 2f, -2f) }, new Transform());
        Spawn(new Turret { rotation = Quaternion.identity, made = Quaternion.identity, doubled = Quaternion.identity }, new Transform());
    }
}
