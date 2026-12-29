// A method handed a component of any object's that only reads it is handed the component itself (`in Duelist from`): what
// it reads is what that object has then, whether it is this very object, was changed by what the method did, or by
// something it called. A value that is nobody's (`Previous()`, a struct's copy) stays what it was. Each duelist does all
// of it once: compiler/tests/e2e/identity_handed_itself_test.c runs it, and the same of what .NET can run is held to
// .NET's answers in tests/same_answers/cases/csharp/beside.txt.
using System;
using PurrNet.Cheetah;

public partial class Duelist : SimulatedIdentity
{
    public int hp = 100, team;
    public Duelist target;
    public bool done;
    public int damaged, heard, weighed, before, hurt, looped;
    public Blow blow = new Blow { power = 3 };
    public event Action<Duelist> Hit;

    [On<Events.Spawned>]
    void Born()
    {
        if (target == null)
            target = this;
        Hit += OnHit;
    }

    [Simulate]
    void Duel()
    {
        if (done)
            return;
        done = true;
        target.TakeDamage(5, this); // expect: PCS0906 PCS0938
        Hit?.Invoke(this); // expect: PCS0920 PCS0936
        weighed = Weigh(target); // expect: PCS0902
        before = Before(target.Previous());
        hurt = blow.Hurt(this);
        looped = Looped(target); // expect: PCS0902
    }

    // Two of any objects' beside this one, which may each be it
    public void TakeDamage(int amount, Duelist from)
    {
        hp -= amount;
        damaged += from.hp + team;
    }

    // Subscribed: reads its own beside the one it is handed
    void OnHit(Duelist from)
    {
        hp--;
        heard = from.hp * 1000 + hp;
    }

    void Strike() => target.hp -= 10; // expect: PCS0906 PCS0938

    int Weigh(Duelist from)
    {
        Strike();
        return from.hp;
    }

    int Before(Duelist was)
    {
        Strike();
        return was.hp;
    }

    int Looped(Duelist from)
    {
        int all = 0;
        for (int i = 0; i < 3; i++)
        {
            all = all * 100 + from.hp;
            Strike();
        }
        return all;
    }
}
