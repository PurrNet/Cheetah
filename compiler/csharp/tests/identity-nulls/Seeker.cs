using PurrNet.Cheetah;
using UnityEngine;

// `null` as C# writes it. For a reference to another entity (`target`, `spare`) each form is what
// `if (target != null)` is, the World asked whether the entity has the component now; for a value that may be
// missing (`int? best`) it is Purr's `T?`.
public class Seeker : SimulatedIdentity
{
    public Health target;
    public Health spare;
    public Health either;
    public Entity named;
    public int age;

    // What reading through `target` gave
    public int read, next, peek, total;
    public float x, py;
    public bool above, nothing, something, dead, notDead, same, differ, more, isNull, nextThere;
    public int? kept;
    public int? late;
    public int fromLocal, asked, told;

    // Values that may be missing
    public int? best;
    public int? worst;
    public Vector3? aim;
    public Pair? pair;
    public int flags, given, sum;
    public float ax, far, length;
    public bool aimed;

    // What may be missing, handed on, worked on and declared
    public int half, halfSum, lifted, liftedBoth, minus, found, chained;
    public bool liftedAbove, liftedNull;
    public int? keptSum, keptDeep;

    // The entity's own Health, which a seeker may lack
    public int own, ownInline;
    public bool ownAbove;

    [Simulate]
    void Count() => age += 1;

    // `x?.field` given its other value, compared, and tested; `x?.M()`; `x ?? y`
    [Simulate]
    void Reads()
    {
        read = target?.hp ?? -1;
        above = target?.hp > 2;
        nothing = target?.hp == null;
        something = target?.hp != null;
        isNull = target?.hp is null;
        dead = target?.IsDead == true;
        notDead = target?.IsDead != true;
        same = target?.hp == spare?.hp;
        differ = target?.hp != spare?.hp;
        more = spare?.hp > target?.hp;
        x = target?.transform.localPosition.x ?? -1f;
        next = target?.next?.hp ?? -4;
        peek = target?.Peek(2) ?? -5;
    }

    static int Half(int? of) => (of ?? -8) / 2;

    // A `?.` where nothing takes it at once (an argument, `is int hp`): kept before the line. And arithmetic on what
    // may be missing, which is missing where either side is: given its other value, compared, kept and handed on.
    [Simulate]
    void Works()
    {
        half = Half(target?.hp);
        halfSum = Half(target?.hp + 1);
        lifted = (target?.hp + 1) ?? -9;
        liftedBoth = (target?.hp + spare?.hp * 2) ?? -10;
        minus = -target?.hp ?? -13;
        liftedAbove = target?.hp * 2 > best;
        liftedNull = target?.hp + best == null;
        keptSum = best + 1;
        if (target?.hp is int hp) found = hp;
        else found = -11;
        chained = target?.next?.Peek(1) ?? -12;
        keptDeep = target?.next?.hp;
    }

    // `a?.b?.M();`: the call where both are there. (The hint: the Health it reads `next` of and the one it changes
    // may be one entity's.)
    [Simulate]
    void Pokes() => target?.next?.Poke(1); // expect: PCS0902

    // ...and one that changes nothing of the entity it is called for: each reference is asked for
    [Simulate]
    void Breeds()
    {
        if (age == 1 || age == 8) target?.next?.Breed();
    }

    // `x ?? y`, alone in its method: the World is asked for it, so the method is handed the World
    [Simulate]
    void Picks() => either = target ?? spare;

    // A reference's entity
    [Simulate]
    void Names() => named = target?.entity ?? entity;

    // A `?.` kept as it is: Purr's `T?`, made by statements
    [Simulate]
    void Keeps()
    {
        kept = target?.hp;
        if (age > 1) late = target?.hp;
        int? h = target?.hp;
        if (h is int v) fromLocal = v;
        else fromLocal = -2;
        asked = Ask() ?? -3;
        told = Tell() ?? -3;
        var following = target?.next;
        nextThere = following != null;
        Vector3? p = target?.transform.localPosition;
        py = p != null ? p.Value.y : -1f;
    }

    int? Ask() => target?.hp;

    int? Tell()
    {
        if (age > 100) return null;
        return target?.hp;
    }

    // `x?.M();`, under a test of its own and as a method's whole body
    [Simulate]
    void Strike()
    {
        if (age == 2) target?.Hurt(1);
        if (age == 9) Hit();
    }

    void Hit() => spare?.Hurt(2);

    void Refill() => target ??= spare;

    // A `T?` against null and against values, `??=`, GetValueOrDefault, and `test ? value : null`
    [Simulate]
    void Values()
    {
        flags = 0;
        if (best == null) flags += 1;
        if (best != null) flags += 2;
        if (best > 2) flags += 4;
        if (best == 2) flags += 8;
        if (best != worst) flags += 16;
        if (best == worst) flags += 32;
        if (3 < best) flags += 64;
        if (best <= worst) flags += 128;
        given = best.GetValueOrDefault(7);
        if (age == 2) best = 2;
        if (age == 3) best ??= 5;
        if (age == 4) worst ??= 5;
        if (age == 5) best = age > 9 ? age : null;
        if (age == 6) best = age > 9 ? null : (int?)age;
    }

    // A vector and a struct that may be missing
    [Simulate]
    void Aims()
    {
        aimed = aim != null;
        ax = aim?.x ?? -1f;
        far = aim?.sqrMagnitude ?? -1f;
        length = aim?.magnitude ?? -1f;
        sum = pair?.Sum ?? -1;
        if (age == 2)
        {
            aim = new Vector3(3f, 4f, 5f);
            pair = new Pair { a = 1, b = 2 };
        }
        if (age == 4)
        {
            aim = null;
            pair = null;
        }
    }

    // The entity's own component that it may lack: asked of the World where it is read
    [Simulate]
    void Owns()
    {
        var mine = GetComponent<Health>(); // expect: PCS0901
        own = mine?.hp ?? -6;
        ownAbove = mine?.hp > 6;
        ownInline = GetComponent<Health>()?.hp ?? -7; // expect: PCS0901
    }

    // A row of a query is there
    [Simulate]
    void Finds()
    {
        total = 0;
        foreach (var found in FindAll<Health>())
            total += found?.hp ?? 0;
    }

    // `x ??= y;`, last: what the methods above read is the reference as the tick found it
    [Simulate]
    void Fill()
    {
        if (age == 5) spare ??= target;
        if (age == 6) Refill();
    }
}
