using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

// Properties that reach what a method reaches:
// each `get` is a function, handed what it reaches, and a read of the property is the call.
public class Tower : SimulatedIdentity
{
    public Enemy target;
    public Tower partner;
    public int shots;
    public float cool = 0.15f;

    public int has, dead, cooled, twice, level, can, sum, me, weighed, guard, armed;
    public int partnerHas, partnerLevel, maybe, partnerGuard, bare;
    public float place;
    [Local] public float glow;

    // A reference, asked whether its entity is there
    public bool HasTarget => target != null;

    // The entity's own Transform, in its own space and in the world's
    public Vector3 Position => transform.localPosition;
    public float Height => transform.position.y;

    // Another component of the entity, which it has
    public bool IsDead => GetComponent<Health>().hp <= 0;

    // ...and one it is asked for
    public int Guard => TryGetComponent(out Health health) ? health.hp : -1; // expect: PCS0901

    // The clock
    public bool Cooled => Match.time >= cool;

    // A method of the class
    public int Twice => Double(shots);

    // The entity itself, and the object handed on
    public Entity Me => entity;
    public int Weighed => Weigh(this);

    // A `get` with statements, which reads another such property
    public int Level
    {
        get
        {
            if (shots > 2) return 2;
            if (HasTarget) return 1;
            return 0;
        }
    }

    // Three of them together
    public bool CanShoot => HasTarget && Cooled && !IsDead;

    // What a reference names, read
    public int TargetWorth => target != null ? target.worth : -1;

    // A field that is this machine's: a view's to read
    public bool Lit => glow > 0f;

    int Double(int of) => of * 2;

    static int Weigh(Tower of) => of.shots + 1;

    [Simulate]
    void Look()
    {
        has = HasTarget ? 1 : 0;
        place = Position.x + Height;
        dead = IsDead ? 1 : 0;
        cooled = Cooled ? 1 : 0;
    }

    [Simulate]
    void Count()
    {
        twice = Twice;
        level = Level;
        can = this.CanShoot ? 1 : 0;
        if (CanShoot) shots += 1;
        sum = TargetWorth + Twice;
        me = Me == entity ? 1 : 0;
        weighed = Weighed;
        guard = Guard;
    }

    // Through a reference: the partner's `get` is handed the partner's component
    [Simulate]
    void Ask()
    {
        partnerHas = partner != null && partner.HasTarget ? 1 : 0; // expect: PCS0902
        partnerLevel = partner != null ? partner.Level : -1; // expect: PCS0902
        maybe = partner?.TargetWorth ?? -2; // expect: PCS0902
        partnerGuard = partner != null ? partner.Guard : -3; // expect: PCS0902
        // With no test, a partner that isn't there is read as zeros, as a field of it is (C# throws)
        bare = partner.Level; // expect: PCS0902 PCS0938
    }

    // A query's rows: each row's `get` is handed the row's component
    [Simulate]
    void Survey()
    {
        int found = 0;
        foreach (var tower in FindAll<Tower>())
            if (tower.HasTarget) found += 1;
        armed = found;
    }

    // A view reads what the simulation's code reads, and what is this machine's
    [View]
    void Show()
    {
        glow = Twice + (partner != null ? partner.Twice : 0) + (Lit ? 1f : 0f);
    }

    // Plain C# reads a property as C# does
    void Update()
    {
        if (HasTarget) glow += Height;
    }
}
