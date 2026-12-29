// Values whose constructors are handed an object and read it, as a Unity script writes them: a Transform, the object's
// own and another's, a simulated script, one that may be none, through its method and a helper, and by `: base(...)`. Each is what the
// object is where the `new` stands, so one made after a change has it.

using PurrNet.Cheetah;
using UnityEngine;

public readonly ref struct Pose
{
    public Pose(Transform at)
    {
        position = at.position;
        up = at.rotation * Vector3.up;
    }

    public readonly Vector3 position;
    public readonly Vector3 up;
}

public struct Report
{
    public int hp, twice;
    public Vector3 place;

    public Report(Post of, int scale)
    {
        hp = of != null ? of.Left() : -1;
        twice = of != null ? Scaled(of, scale) : 0;
        place = of != null ? of.transform.position : Vector3.zero;
    }

    static int Scaled(Post of, int scale) => of.hp * scale;
}

public abstract class Order
{
    public int cost;

    protected Order(Scout by)
    {
        cost = by.taken;
    }

    public abstract int Total();
}

public class March : Order
{
    int steps;

    public March(Scout by, int steps) : base(by)
    {
        this.steps = steps;
    }

    public override int Total() => cost + steps;
}

public class Scout : SimulatedIdentity
{
    public Post post;
    public int taken, before, after, hp, twice, total;
    public Vector3 mine, up, place;

    [Simulate]
    void Look()
    {
        var pose = new Pose(transform);
        mine = pose.position;
        up = pose.up;
        var report = new Report(post, 2);
        hp = report.hp;
        twice = report.twice;
        place = report.place;
    }

    // The value is what this object is where each is made
    [Simulate]
    void Take()
    {
        before = new March(this, 100).Total();
        taken += 5;
        after = new March(by: this, steps: 100).Total();
    }

    [Simulate]
    void Sum()
    {
        Order order = new March(this, 1);
        total = order.Total();
    }
}
