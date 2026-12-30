using Godot;
using PurrNet.Cheetah;

public struct ViewTime : IComponent // expect: PCS0038
{
    public int Frames;
}

public struct Pressed : IInput
{
    public bool Fire;
}

public struct Wave : IPacket
{
    public byte[] Sound;
}

public partial class BadNode : SimulatedIdentity
{
    static void Waved(PlayerID sender, Wave wave) => GD.Print(wave.Sound.Length);

    public int Score;
    public double Clock;
    [Export] Label scoreLabel;
    [Export] public MeshInstance3D Shell;
    public Vector3 At;

    [Simulate]
    void _Process(double delta) // expect: PGC0001
    {
        Score += 1;
    }

    [Rpc]
    public void BadRpc() // expect: PGC0005
    {
    }

    [Simulate]
    void BadSimulation()
    {
        Clock %= 2; // expect: PCS0200
        Clock = Clock % 1.5; // expect: PCS0200
        if (IsOwner) Score += 1; // expect: PCS0587
        var ms = Time.GetTicksMsec(); // expect: PCS0588
        SetMultiplayerAuthority(1); // expect: PGC0004
        scoreLabel.Text = "hi"; // expect: PCS0548
        if (OwnerId.Id == 0) Score += 1; // expect: PCS0586
        Session.Disconnected += Left; // expect: PCS0506
        Session.SendPacket(new Wave()); // expect: PCS0506
        Session.Subscribe<Wave>(Waved); // expect: PCS0506
        Session.SetInput(new Pressed()); // expect: PCS0506
        PlayerID guess = new PlayerID(1); // expect: PCS0586
        if (OwnerId == guess) Score += 1;
    }

    public override void _PhysicsProcess(double delta)
    {
        Score = (int)OwnerId.Id; // expect: PCS0506
        Rounds = 0; // expect: PCS0506
    }

    public override void _ExitTree() => AsAButton(); // expect: PCS0506

    void AsAButton()
    {
        Score = 0;
    }

    static void Left(DisconnectReason reason, string message) => GD.Print(message);

    static int Rounds;

    // What a node shows isn't the match's: a Node3D field has its place
    [Simulate]
    void Reach() => At = Shell.GlobalPosition; // expect: PCS0542

    [Simulate]
    void Count() => Rounds += 1; // expect: PCS0931

    [View]
    void BadFinish() => Match.Finish(); // expect: PCS0553

    [View]
    void BadView()
    {
        Score = 42; // expect: PCS0506
        Match.TimeScale = 0.5f; // expect: PCS0553
    }
}

public static class BadParameters
{
    [Simulate] static void Step(SimulatedRigidBody3D rb) { } // expect: PCS0017
}
