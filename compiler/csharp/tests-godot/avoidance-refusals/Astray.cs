using Godot;
using PurrNet.Cheetah;

// What can't be said of agents going around each other, each with what to write
public partial class Astray : SimulatedCharacterBody3D
{
    public Vector3 Wanted;
    PurrNavigationAgent3D agent;

    public override void _Ready() => agent = GetNode<PurrNavigationAgent3D>("PurrNavigationAgent3D");

    [Simulate]
    void Walk()
    {
        Safe(new Events.VelocityComputed { SafeVelocity = Wanted }); // expect: PCS0106
    }

    [On<Events.VelocityComputed>]
    void Safe(Events.VelocityComputed e)
    {
        e.SafeVelocity = Vector3.Zero; // expect: PCS0015 PCS0533
        Wanted = new Events.VelocityComputed().SafeVelocity; // expect: PCS0533
    }

    [On<Events.VelocityComputed>]
    void Other(Events.TargetReached e) => Wanted = Vector3.Zero; // expect: PCS0013

    [On<Events.VelocityComputed>, Verified]
    void Sure() => Wanted = Vector3.Zero; // expect: PCS0519

    [On<Events.VelocityComputed>, Before(Stages.Physics)]
    void Early() => Wanted = Vector3.Zero; // expect: PCS0519

    [On<Events.VelocityComputed>]
    async PurrTask Waits() => await Wait.Seconds(1f); // expect: PCS0012

    [On<Events.VelocityComputed>, Local, Verified]
    void Shown() => GD.Print("there"); // expect: PCS0553

    [View]
    void Told(PurrNavigationAgent3D agent) => agent.Velocity = Vector3.Up; // expect: PCS0553
}

public static class Shows
{
    [On<Events.VelocityComputed>, Local]
    static void Shown(Astray astray) => GD.Print(astray.Wanted); // expect: PCS0519
}
