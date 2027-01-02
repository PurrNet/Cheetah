using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

[Serializable]
public class Post
{
    public int id, asked;
    public Sailor owner;
    public Duty duty;
    public float? aim;
    public Vector2? at;

    public Sailor Owner() { asked++; return owner; }
}

// `posts.Find(...)?.owner ?? spare`: `spare` where no post is found, and where the one that is has no owner
public class Crew : SimulatedIdentity
{
    public List<Post> posts = new List<Post>();
    public Sailor spare;
    public Duty usual;
    public int n, hp, cost;
    public float aim;
    public Vector2 at;

    [Simulate]
    void Owners()
    {
        var owner = posts.Find(p => p.id == n)?.owner ?? spare;
        if (owner != null) hp = owner.hp;
    }

    [Simulate]
    void Duties()
    {
        var duty = posts.Find(p => p.id == n)?.duty ?? usual;
        if (duty != null) cost = duty.cost;
    }

    [Simulate]
    void Numbers()
    {
        aim = posts.Find(p => p.id == n)?.aim ?? 7f;
        at = posts.Find(p => p.id == n)?.at ?? Vector2.one;
    }

    // What does something to give it is called once
    [Simulate]
    void Asked()
    {
        var owner = posts.Find(p => p.id == n)?.Owner() ?? spare;
        if (owner != null) hp += owner.hp;
    }

    [Simulate]
    void Named()
    {
        var post = posts.Find(p => p.id == n);
        var owner = post?.owner ?? spare;
        if (owner != null) hp -= owner.hp;
        aim += post?.aim ?? 1f;
        n = (post?.id ?? -1) + 1;
    }
}
