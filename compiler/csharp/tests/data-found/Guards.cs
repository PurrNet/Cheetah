using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// A class nothing changes: found the same way
[Serializable]
public class Post
{
    public int id;
    public Vector2 at;
    public string name = "";
}

public class Guards : SimulatedIdentity
{
    [SerializeField] List<Post> posts = new List<Post>
    {
        new Post { id = 1, at = new Vector2(3, 0), name = "gate" }, new Post { id = 2, at = new Vector2(0, 4), name = "yard" }, new Post { id = 3, at = new Vector2(-6, 1), name = "arch" },
    };
    public int ticks, nearest, named, none, turns;
    public Vector2 at;

    [Simulate]
    void Tick()
    {
        ticks++;
        at += new Vector2(ticks % 5 - 2, ticks % 3 - 1);
        Post near = null;
        float best = 6f;
        foreach (Post post in posts)
        {
            float far = Mathf.Abs(post.at.x - at.x) + Mathf.Abs(post.at.y - at.y);
            if (far >= best) continue;
            best = far;
            near = post;
        }
        if (near == null) { none++; return; }
        nearest = nearest * 3 + near.id;
        if (near.name == "yard") turns++;
        var byName = posts.OrderBy(p => p.name).FirstOrDefault(p => p.id != near.id);
        if (byName != null) named = named * 3 + byName.id;
        at = Vector2.zero;
    }
}
