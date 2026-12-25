using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// A test of a reference and the read it guards: one look for the entity each.
// Every method is one form, named for it; the last four are the forms left as they are.
public class Looker : SimulatedIdentity
{
    public Mark target, spare;
    public Tag tag;
    public List<Mark> marks = new List<Mark>();

    public int and, chain, or, choice, turned, maybe, under, underOne, underBraced, underElse;
    public int guard, guardOne, guardSecond, loop, then, argued;
    public int tagged, wrote, after, afterRolls, between, mixed, beside, stays, staysSum, either, noisy;

    // The list the loop goes through: the target and the spare, or two that name nothing
    [Simulate]
    void Fill()
    {
        if (marks.Count > 0) return;
        marks.Add(target);
        marks.Add(spare);
    }

    // `x != null && x.f > 0`
    [Simulate]
    void And()
    {
        if (target != null && target.worth > 3) and += 1;
    }

    // ...with a second read under the same test
    [Simulate]
    void Chain()
    {
        chain = target != null && target.worth > 3 && target.rank > 1 ? 1 : 0;
    }

    // `x == null || x.f < 3`
    [Simulate]
    void Or()
    {
        or = target == null || target.worth < 3 ? 1 : 0;
    }

    // `x != null ? x.f : d`, and turned round
    [Simulate]
    void Choice()
    {
        choice = target != null ? target.worth : -1;
        turned = target == null ? -2 : target.rank;
    }

    // `x?.f ?? d`
    [Simulate]
    void Maybe()
    {
        maybe = target?.worth ?? -3;
    }

    // An `if` and the reads it holds, which a local keeps
    [Simulate]
    void Under()
    {
        if (target != null)
        {
            under = target.worth;
            under += target.rank;
        }
        else under = -4;
    }

    // ...one statement on the `if`'s own line, in brackets, and with an `else`
    [Simulate]
    void UnderOne()
    {
        if (target != null) underOne = target.worth;
        else underOne = -5;
        if (target != null)
        {
            underBraced = target.rank;
        }
        if (target != null)
            underElse = target.worth + target.rank;
        else
            underElse = -6;
    }

    // A guard and the reads after it
    [Simulate]
    void Guard()
    {
        guard = -7;
        if (target == null) return;
        guard = target.worth;
        guard += target.rank;
    }

    // ...one read after it, and a second guard between that only reads
    [Simulate]
    void GuardOne()
    {
        guardOne = -8;
        guardSecond = -9;
        if (target == null) return;
        guardOne = target.rank;
        if (spare == null) return;
        if (guardOne > 100) return;
        guardSecond = spare.worth + spare.rank;
    }

    // A loop that goes on past what is not there
    [Simulate]
    void Loop()
    {
        loop = 0;
        foreach (var each in marks)
        {
            if (each == null) continue;
            loop += each.worth;
            loop += each.rank;
        }
    }

    // A test with a read in it, and reads under it: one look for all
    [Simulate]
    void Then()
    {
        if (target != null && target.worth > 3)
        {
            then = target.worth;
            then += target.rank;
        }
        else then = -10;
    }

    // As an argument
    [Simulate]
    void Argued()
    {
        argued = Mathf.Max(target != null ? target.worth : -11, -12);
    }

    // ---- Left as they are ----

    // A component with a list in it: a copy of it would copy the list
    [Simulate]
    void Tagged()
    {
        tagged = tag != null ? tag.worth : -13;
    }

    // A method that changes another entity: its reads of the World are put off with what follows them
    [Simulate]
    void Wrote()
    {
        wrote = target != null ? target.worth : -14; // expect: PCS0902
        if (target != null) target.touched += 1;
    }

    // A test that is not the last thing its line works out, where what follows it changes something
    [Simulate]
    void After()
    {
        if (target != null && Roll() > 0)
        {
            after = target.worth;
            after += target.rank;
        }
    }

    int Roll()
    {
        afterRolls += 1;
        return afterRolls;
    }

    // ...nor a read right after it on a line that changes something before it reads
    [Simulate]
    void Beside()
    {
        beside = -16;
        if (target == null) return;
        beside = Roll() * 0 + target.rank;
    }

    // A test that does not leave: what follows it runs either way, and reads nothing where the entity is gone
    [Simulate]
    void Stays()
    {
        if (target == null) stays += 1;
        staysSum = target.worth + target.rank; // expect: PCS0938
    }

    // `x != null && x.f > 100 || x.g > 1`: the read after `||` is under no test, and is a look of its own
    [Simulate]
    void Either()
    {
        either = target != null && target.worth > 100 || target.rank > 1 ? 1 : 0; // expect: PCS0938
    }

    // One statement on the `if`'s line that changes something before it reads
    [Simulate]
    void Noisy()
    {
        if (target != null) noisy = Roll() * 0 + target.rank;
    }

    // `a && x == null || x.f < 3`: what stands after `||` runs where `a` is false too, whatever the test found
    [Simulate]
    void Mixed()
    {
        mixed = and > 100 && target == null || target.worth < 3 ? 1 : 0; // expect: PCS0938
    }

    // A read that is not right after its guard: what stands between may change what it reads
    [Simulate]
    void Between()
    {
        between = -15;
        if (target == null) return;
        Roll();
        between = target.rank;
    }
}
