using Godot;
using PurrNet.Cheetah;

// An agent that leaps over the links on its way, and what the events of its agent say of them
public partial class Leaper : SimulatedCharacterBody3D
{
    [Export] public Node3D Goal;
    [Export] public float Speed = 4f;
    [Export] public PackedScene LadderScene;
    public bool Leaping;
    public int Ladders;
    public Vector3 Landed;

    PurrNavigationAgent3D agent;
    NavigationLink3D bridge;

    public override void _Ready()
    {
        agent = GetNode<PurrNavigationAgent3D>("PurrNavigationAgent3D");
        bridge = GetNode("../Bridge") as NavigationLink3D;
    }

    [On<Events.Spawned>]
    void Start() => agent.TargetPosition = Goal.Position; // expect: PCS0938

    [Simulate]
    void Run()
    {
        if (Leaping) Velocity += GetGravity() * Match.DeltaTime;
        else if (agent.IsNavigationFinished()) return;
        else Velocity = Position.DirectionTo(agent.GetNextPathPosition()) * Speed;
        MoveAndSlide();
        Leaping = Leaping && !IsOnFloor();
    }

    [On<Events.LinkReached>]
    void Leap(Events.LinkReached e)
    {
        Velocity = (e.LinkExitPosition - Position) / 0.8f - GetGravity() * 0.4f;
        Leaping = true;
    }

    [On<Events.LinkReached>]
    void Climb(Events.LinkReached e)
    {
        if (e.Owner is Ladder || e.Owner == Goal) Ladders++;
        if (e.Owner is NavigationLink3D way && way.TravelCost > 2f && e.Type == NavigationPathQueryResult3D.PathSegmentType.Link) way.Enabled = false;
        Landed = e.LinkExitPosition - e.LinkEntryPosition + e.Position;
    }

    // What's added to the link goes under that, and beside it
    [On<Events.LinkReached>]
    void Raise(Events.LinkReached e)
    {
        e.Owner.AddChild(LadderScene.Instantiate<Ladder>()); // expect: PCS0938
        var way = e.Owner;
        if (way == null) return;
        var beside = LadderScene.Instantiate<Ladder>();
        way.AddSibling(beside);
    }

    // Which link it is, by its path
    [On<Events.LinkReached>]
    void Which(Events.LinkReached e)
    {
        if (e.Owner == GetNode<NavigationLink3D>("../Ladder")) Ladders = 1;
        if (GetNode<NavigationLink3D>("../Ladder") != e.Owner && e.Owner != bridge) Ladders = 2;
        if (e.Owner == GetNode("../Jump") || e.Owner == GetNode<Node3D>("%Rope")) Ladders = 3;
        if (e.Owner == (NavigationLink3D)GetNode("../Jump") || e.Owner == GetNode("Rig/Hook") as NavigationLink3D) Ladders = 4;
        if (e.Owner == GetNodeOrNull<NavigationLink3D>("../Secret")) Ladders = 5;
        var way = GetNode("../Ladder");
        var from = e.Owner;
        if (e.Owner == way || from == GetNode("../Jump")) Ladders = 6;
        var rope = (NavigationLink3D)GetNode("%Rope");
        rope.Enabled = e.Owner != rope;
    }

    [On<Events.WaypointReached>]
    void Corner(Events.WaypointReached at)
    {
        if (at.Type == NavigationPathQueryResult3D.PathSegmentType.Link && at.Owner != null) Landed = at.LinkExitPosition;
        if (at.Type != NavigationPathQueryResult3D.PathSegmentType.Region) Landed = at.LinkEntryPosition;
        if (at.Owner == GetNode("../Jump")) Ladders = 7;
    }

    [On<Events.LinkReached>, Local]
    void Shout(Events.LinkReached e) => GD.Print(e.Owner, e.LinkExitPosition);
}
