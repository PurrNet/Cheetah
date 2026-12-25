// Input: what a player does in a tick, sampled from this machine's devices and its local state. Written in C#.

using PurrNet.Cheetah;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;
using Time = PurrNet.Cheetah.Builtins.Time;

[assembly: Settings(title = "Input", tickRate = 30, maxPlayers = 1)]

// A drag of the pointer, which a view turns into a stick for the input.
[Local]
public struct Stick : ISingleton
{
    public float2 start;
    public float2 drag;
    public bool up;
}

// What a player does in one tick. It's the only thing a machine sends the others.
public struct Pad : IInput
{
    [Clamp(-1, 1)] public float2 move;
    public bool jump;

    void Sample(in Devices devices, in Stick stick)
    {
        var keys = devices.keyboard;
        if (keys.d.pressed || keys.rightArrow.pressed) move.x += 1;
        if (keys.a.pressed || keys.leftArrow.pressed) move.x -= 1;
        move += devices.gamepad.leftStick + stick.drag;
        jump = keys.space.pressed || keys.w.pressed || keys.upArrow.pressed
            || devices.gamepad.buttonSouth.pressed || stick.up;
    }
}

public struct Hero : IComponent
{
    public float2 position;
    public float2 velocity;
    public float2 move; // What the views show of the input, which only the match reads
    public bool jump;
    public int jumps;
}

public struct Main : IScene { }

// What this machine shows of the hero, which its host engine reads.
[Local]
public struct Hud : ISingleton
{
    public float2 hero;
    public float2 lean; // The end of the line from above the hero that says which way its input pulls
    public string status;
    public string hint; // How to play, until the hero has jumped
}

public static class InputExample
{
    // The hero is its player's, so it reads that player's input.
    [On<Events.PlayerJoined>]
    static void GiveHero(Events.PlayerJoined joined)
    {
        Spawn(new Hero(), new Owner { player = joined.player });
    }

    [Simulate]
    static void Walk(in Pad pad, ref Hero hero, in Time time)
    {
        hero.velocity.x = pad.move.x * 3;
        // The input says held. The match works out `down` against the tick before.
        if (pad.jump.Down() && hero.position.y <= 0)
        {
            hero.velocity.y = 6;
            hero.jumps += 1;
        }
        hero.velocity.y -= 16 * time.dt;
        hero.position += hero.velocity * time.dt;
        if (hero.position.y < 0)
        {
            hero.position.y = 0;
            hero.velocity.y = 0;
        }
        hero.position.x = Math.Clamp(hero.position.x, -1.7f, 1.7f);
        hero.move = pad.move;
        hero.jump = pad.jump;
    }

    [View, Native]
    static void Drag(in Devices devices, ref Stick stick)
    {
        var pointer = devices.pointer;
        if (pointer.press.down) stick.start = pointer.position;
        var pull = pointer.press.pressed ? pointer.position - stick.start : new float2(0);
        stick.drag = new float2(Math.Clamp(pull.x / 50, -1, 1), 0);
        stick.up = pull.y > 40; // The devices count y up
    }

    [View, Native]
    static void ShowHero(in Hero hero, ref Hud hud)
    {
        hud.hero = hero.position + new float2(0, 0.05f);
        hud.lean = hero.position + new float2(hero.move.x * 0.6f, 0.6f);
        hud.status = $"move.x = {hero.move.x:F1}   jump = {hero.jump}   jumps: {hero.jumps}";
        hud.hint = hero.jumps > 0 ? "" : "A and D or the arrows, and space.\nOn a touchscreen, drag sideways, and up to jump.";
    }
}
