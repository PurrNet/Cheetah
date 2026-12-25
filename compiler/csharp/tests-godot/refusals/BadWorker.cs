using Godot;
using PurrNet.Cheetah;

// What starts a worker's call is written beside the game's classes, so it has to be able to name what the worker
// takes and gives. The worker itself may be private.
public partial class BadWorker : SimulatedIdentity
{
    struct Hidden { public int seed; }

    [Worker]
    static PurrTask<int> Dig(Hidden plan) => plan.seed * 2; // expect: PCS0597

    [Worker]
    static PurrTask<int> Fill(int seed) => seed * 2;

    System.Func<int, PurrTask<int>> Indirect() => Fill; // expect: PCS0597
}
