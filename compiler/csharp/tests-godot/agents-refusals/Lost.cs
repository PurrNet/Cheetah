using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

// What a PurrNavigationAgent3D's code can't say in simulated code, each with what to write
public partial class Lost : SimulatedIdentity
{
    [Export] public NavigationAgent3D Godots;
    [Export] public PackedScene Scene;
    static PurrNavigationAgent3D shared;
    public bool Any;

    [Simulate]
    void Walk(PurrNavigationAgent3D agent)
    {
        Godots.TargetPosition = Position; // expect: PCS0548
        Any = (agent.TargetPosition = Position) == Position; // expect: PCS0533
        agent.QueueFree(); // expect: PGC0003
        Any = agent.Name == "Agent"; // expect: PCS0542
        shared.TargetPosition = Position; // expect: PCS0530
    }

    // What's under a node code makes is there from the line that makes it, found as any node's is: by a field
    [Simulate]
    void Made()
    {
        var one = Scene.Instantiate<Lost>();
        one.GetNode<PurrNavigationAgent3D>("PurrNavigationAgent3D").TargetPosition = Position; // expect: PCS0200
        AddChild(one);
        var two = Scene.Instantiate<Lost>();
        AddChild(two);
        two.GetNode<PurrNavigationAgent3D>("PurrNavigationAgent3D").TargetPosition = Position; // expect: PCS0200
    }

    [Simulate]
    void All()
    {
        foreach (var agent in FindAll<PurrNavigationAgent3D>()) // expect: PCS0525
            Any |= agent.IsNavigationFinished();
    }

    // What a machine shows reads the match's agent and changes nothing of it
    [View]
    void Seen(PurrNavigationAgent3D agent) => GD.Print(agent.IsNavigationFinished(), agent.GetNextPathPosition());

    [View]
    void Told(PurrNavigationAgent3D agent) => agent.PathMaxDistance = 2f; // expect: PCS0553

    [View]
    void Lets(PurrNavigationAgent3D agent) => agent.SetNavigationLayerValue(2, true); // expect: PCS0553
}
