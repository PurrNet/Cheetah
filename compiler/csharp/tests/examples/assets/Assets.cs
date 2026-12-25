// A sprite from a file: an image the match reads as a grid, and a view turns into quads. Written in C#. Its sprite
// is art/sprite.png in this folder (root.txt), found next to the lowered file.

using System.Collections.Generic;
using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Time = PurrNet.Cheetah.Builtins.Time;

[assembly: Settings(title = "A sprite from a file", maxPlayers = 1)]

public static class Art
{
    // The file is read as the game is built and packed with it: every machine has
    // the same pixels, so match code can read them too.
    [Asset("art/sprite.png")] public static readonly Grid2<Color> sprite;
}

public struct Bouncer : IComponent
{
    public float2 position;
    public float2 velocity;
}

public struct Arena : ISingleton
{
    [Default(5f, 4f)] public float2 half;
}

public struct Main : IScene { }

// How this machine looks at the arena, which its host engine reads.
[Local]
public struct Camera : ISingleton
{
    public float2 center;
    public float size; // Half the height of the world it shows
}

// A quad for each sprite, as one mesh: the host engine draws it with the sprite's pixels as its texture.
[Local]
public struct Batch : ISingleton
{
    public List<Vertex> vertices;
    public List<int> indices;
}

public static class Assets
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Bouncer { position = new float2(-2, 1), velocity = new float2(3, 2) });
        Spawn(new Bouncer { position = new float2(2, -1), velocity = new float2(-2, 3) });
    }

    // The match reads the sprite like any grid: here its size, to bounce by its edges.
    [Simulate]
    static void Move(ref Bouncer bouncer, in Arena arena, in Time time)
    {
        var extent = new float2(Art.sprite.size.x, Art.sprite.size.y) / 8 * 0.5f;
        bouncer.position += bouncer.velocity * time.dt;
        if (bouncer.position.x < -arena.half.x + extent.x || bouncer.position.x > arena.half.x - extent.x) bouncer.velocity.x = -bouncer.velocity.x;
        if (bouncer.position.y < -arena.half.y + extent.y || bouncer.position.y > arena.half.y - extent.y) bouncer.velocity.y = -bouncer.velocity.y;
    }

    [View, Native]
    static void Begin(in Arena arena, ref Camera camera, ref Batch batch)
    {
        camera.center = new float2(0);
        camera.size = arena.half.y * 2;
        batch.vertices.Clear();
        batch.indices.Clear();
    }

    // A view reads the sprite too: each bouncer is a quad the sprite's size, eight pixels a unit.
    [View, Native]
    static void Sprites(in Bouncer bouncer, ref Batch batch)
    {
        var p = bouncer.position;
        var h = new float2(Art.sprite.size.x, Art.sprite.size.y) / 8 * 0.5f;
        var first = batch.vertices.Count;
        var corners = new List<Vertex>
        {
            new Vertex { position = p + new float2(-h.x, h.y), uv = new float2(0, 0), color = Color.white },
            new Vertex { position = p + new float2(h.x, h.y), uv = new float2(1, 0), color = Color.white },
            new Vertex { position = p + new float2(h.x, -h.y), uv = new float2(1, 1), color = Color.white },
            new Vertex { position = p + new float2(-h.x, -h.y), uv = new float2(0, 1), color = Color.white },
        };
        var triangles = new List<int> { 0, 1, 2, 0, 2, 3 };
        foreach (var corner in corners) batch.vertices.Add(corner);
        foreach (var index in triangles) batch.indices.Add(first + index);
    }
}
