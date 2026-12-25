using PurrNet.Cheetah;

// The class of the file's name: an object's script. This file held two more simulated classes, one declared before
// Pair and one inside it, neither of which Unity gives a script: the lowering refuses both now (PCS0526), so no facts
// it writes name such a class. What the bake says of facts that do is held by the faults project's, kept by hand
// (Game.Sidekick, and Game.Enemy's Inner).
public class Pair : SimulatedIdentity
{
    public int left;
}
