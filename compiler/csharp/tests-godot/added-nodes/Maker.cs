using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// Where a node code adds goes, and the lines right after it's added, which are part of what it's made with
public partial class Maker : SimulatedIdentity
{
    [Export] public PackedScene BoxScene;
    [Export] public PackedScene CrateScene;
    [Export] public Box Other;
    public int Seen;
    public Box Last;
    public Crate Pushes;
    public List<Crate> Crates = new();

    [On<Events.Spawned>]
    void Places()
    {
        var under = BoxScene.Instantiate<Box>();
        under.Position = new Vector3(1f, 0f, 0f);
        AddChild(under);
        var beside = BoxScene.Instantiate<Box>();
        AddSibling(beside);
        var above = BoxScene.Instantiate<Box>();
        GetParent().AddChild(above);
        if (Other == null) return;
        var others = BoxScene.Instantiate<Box>();
        Other.AddChild(others);
        var next = BoxScene.Instantiate<Box>();
        Other.AddSibling(next);
    }

    [Simulate]
    void Cased()
    {
        switch (Seen)
        {
            case 1:
                var first = BoxScene.Instantiate<Box>();
                first.Position = Vector3.Up;
                AddSibling(first);
                break;
        }
    }

    // A body is under nothing in the match
    [On<Events.Spawned>]
    void Bodies()
    {
        var crate = CrateScene.Instantiate<Crate>();
        AddChild(crate);
        crate.GlobalPosition = Vector3.Up;
        crate.LinearVelocity = Vector3.Up;
        crate.Hp = Seen;
        var next = CrateScene.Instantiate<Crate>();
        AddSibling(next);
    }

    // What any body can be asked and told, one just made can too: before it's added and after, by another name, and in a method
    // that is given it
    [On<Events.Spawned>]
    void Pushed()
    {
        var crate = CrateScene.Instantiate<Crate>();
        crate.Position = Vector3.Up;
        crate.LinearVelocity = Vector3.Up;
        crate.ApplyCentralImpulse(Vector3.Right);
        crate.CollisionLayer = 4;
        crate.LinearVelocity += Vector3.Right;
        float up = crate.Position.Y;
        crate.Hp = Seen;
        AddSibling(crate);
        crate.ApplyCentralImpulse(Vector3.Up * up);
        crate.LinearVelocity *= 0.5f;
        crate.CollisionMask = 2;
        Pushes = crate;
        Pushes.AngularVelocity = Vector3.Up;
        if (crate.Hp > 3) Slow(crate);
        Seen = crate.Hp + (int)crate.LinearVelocity.Length();
    }

    static void Slow(Crate crate) => crate.LinearVelocity = crate.LinearVelocity * 0.5f;

    // Used by another name, by a list and by a method before it's added: made there, and added where the code adds it
    [On<Events.Spawned>]
    void KeptFirst()
    {
        var crate = CrateScene.Instantiate<Crate>();
        crate.LinearVelocity = Vector3.Up;
        Pushes = crate;
        Crates.Add(crate);
        Slow(crate);
        Seen = crate.Hp;
        crate.Hp++;
        crate.Position = Vector3.Up;
        AddChild(crate);
        Pushes.Hp += 1;
    }

    // A place under the node it's added to, moved before it's there and after
    [On<Events.Spawned>]
    void Moved()
    {
        var box = BoxScene.Instantiate<Box>();
        box.Position = Vector3.Up;
        box.Position += Vector3.Right;
        AddChild(box);
        box.Position += Vector3.Right;
        box.GlobalPosition += Vector3.Up;
        Seen = box.Position.X > 0f ? 1 : 0;
    }

    // The last value of a field is the one it's made with, and its fields read back are what it's made with
    [On<Events.Spawned>]
    void After()
    {
        var box = BoxScene.Instantiate<Box>();
        box.Hp = 3;
        AddChild(box);
        box.Hp = 5;
        float up = 2f;
        box.GlobalPosition = Vector3.Up * up;
        box.GlobalRotation = Vector3.Up;
        box.GiveOwnership(default);
        Seen = box.Hp + box.Armor;
        Last = box;
        if (box.Hp > 3) Seen++;
        box.AddComponent(new Visibility { Group = box.Group });
    }

    [On<Events.Spawned>]
    void Shown()
    {
        var box = BoxScene.Instantiate<Box>();
        AddSibling(box);
        box.GlobalPosition = GlobalPosition;
        Seen = box.Armor;
    }

    // It's in the match once the method has waited
    [On<Events.Spawned>]
    async void Later()
    {
        var box = BoxScene.Instantiate<Box>();
        box.Hp = 3;
        AddChild(box);
        await Wait.Seconds(1f);
        if (!box.Alive) return;
        box.Hp = 5;
        box.Position = Vector3.Up;
        Seen = box.Hp;
        box.Heal(3);
    }

    // Other lines between those of a node are written where they are, and what it was given before them is as it was then
    public bool Skip;
    [On<Events.Spawned>]
    void Between()
    {
        var one = BoxScene.Instantiate<Box>();
        one.Hp = Seen;
        one.Armor = 7;
        Seen++;
        if (Skip) return;
        one.Position = Position;
        var two = BoxScene.Instantiate<Box>();
        two.Hp = Seen;
        AddChild(one);
        one.Heal(2);
        two.Next = one;
        two.Heal(two.Next.Hp); // expect: PCS0938
        AddChild(two);
        Seen = two.Heal(1) + one.Hp;
    }

    // Added in a branch, freed in one, and added by each once the match has it
    [On<Events.Spawned>]
    void Branches()
    {
        var one = BoxScene.Instantiate<Box>();
        one.Hp = Seen;
        if (Skip)
            AddChild(one);
        else if (Other != null)
        {
            one.Hp = 4;
            Other.AddChild(one);
            one.GlobalPosition = Vector3.Up;
        }
        else
            one.QueueFree();
        var two = BoxScene.Instantiate<Box>();
        Last = two;
        var under = Other;
        switch (Seen)
        {
            case 1:
                AddChild(two);
                break;
            case 2:
                two.QueueFree();
                return;
            default:
                under.AddChild(two); // expect: PCS0938
                break;
        }
        two.Hp++;
    }

    [On<Events.Spawned>]
    void Whole()
    {
        AddChild(BoxScene.Instantiate<Box>());
        AddSibling(CrateScene.Instantiate<Crate>());
    }

    // One a method makes and another adds
    Box Boxed(int hp)
    {
        var box = BoxScene.Instantiate<Box>();
        box.Hp = hp;
        return box;
    }

    [On<Events.Spawned>]
    void Handed()
    {
        var box = Boxed(3);
        box.Heal(1);
        AddChild(box);
    }

    int Next()
    {
        Seen++;
        return Seen;
    }

    // What working out a value does is done once, where its line is, whether the node is made with it, with a later one or never
    [On<Events.Spawned>]
    void Counted()
    {
        var one = BoxScene.Instantiate<Box>();
        one.Hp = Next();
        one.Hp = 5;
        one.Position = Vector3.Up * Next();
        one.Armor = Next();
        AddChild(one);
        one.Armor = 2;
        one.Hp = Next();
        var two = BoxScene.Instantiate<Box>();
        two.Hp = Next();
        if (Skip)
            AddSibling(two);
        else
        {
            two.Hp = Next();
            two.QueueFree();
        }
    }

    // What a branch says once it added the node is of that branch's
    [On<Events.Spawned>]
    void Told()
    {
        var one = BoxScene.Instantiate<Box>();
        one.Armor = Seen;
        if (Skip)
        {
            AddSibling(one);
            one.Hp = 4;
            one.Armor = Next();
        }
        else
            AddSibling(one);
    }

    // A node only drawn is Godot's own
    [Simulate]
    void Drawn()
    {
        Seen++;
        Vector3 at = GlobalPosition;
        View(() =>
        {
            var fx = BoxScene.Instantiate<Node3D>();
            GetTree().CurrentScene.AddChild(fx);
            fx.GlobalPosition = at;
        });
    }
}
