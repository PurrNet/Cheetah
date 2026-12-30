using Godot;

// A plain node's own AddChild and AddSibling, with nothing before them, which simulated code reaches (BadShelfUser.cs)
public partial class BadShelf : CharacterBody2D
{
    public void Put()
    {
        AddChild(new Node2D());
    }

    public void Beside()
    {
        AddSibling(new Node2D());
    }
}
