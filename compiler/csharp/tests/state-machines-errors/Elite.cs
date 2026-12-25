using PurrNet.Cheetah;

// A script under Brute: its machine, field and methods belong together, on one class
public class Elite : Brute
{
    static readonly StateMachine<Elite, Mood> Inherits = StateMachine<Elite, Mood>.Of(e => e.mood); // expect: PCS0700

    [Simulate]
    void Go() => Machine.Run(this); // expect: PCS0700
}
