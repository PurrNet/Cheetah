using System;
using PurrNet.Cheetah;

// Code kept as one value: in fields, an auto-property, a parameter, a local and a method's result, each which method
// or lambda it holds
public class Door : SimulatedIdentity
{
    public Hero hero;
    public Helper helper;
    public Action onDone;
    public Func<int, int> scale;
    public Action wave;
    public Func<int> Bonus { get; set; }
    public int done;
    public int ticks;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        onDone = Finish;
        // A lambda that takes a local, kept by value with it
        int factor = 3;
        scale = x => x * factor;
        // Another object's method: called for that object
        wave = helper.Wave;
        // A lambda that reads its own object's field when it is called
        Bonus = () => ticks;
    }

    [Simulate] public void OnTick()
    {
        ticks++;
        // Called once, then nothing
        if (ticks == 2 && onDone != null)
        {
            onDone(); // expect: PCS0936
            onDone = null;
        }
        done += scale(1);
        // A parameter: each call hands the method it is given
        Later(ticks > 100 ? (Action)Finish : new Action(Count));
        // A local, from a method's result
        Action step = Pick();
        step(); // expect: PCS0936
        wave?.Invoke();
        if (ticks == 2)
            Destroy(helper.gameObject); // expect: PCS0938
        // A static method's parameter, handed a lambda
        done += Rules.Twice(v => v + 1, 0);
        done += Bonus();
    }

    Action Pick()
    {
        if (ticks % 2 == 0)
            return Finish;
        return Count;
    }

    void Finish() { done += 100; }
    void Count() { done += 1000; }
    void Later(Action then) { then(); } // expect: PCS0936
}
