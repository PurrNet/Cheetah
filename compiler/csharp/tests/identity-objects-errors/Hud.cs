using System.Collections.Generic;
using System.Linq;
using UnityEngine;

public class Hud : MonoBehaviour
{
    public Guard guard;
    readonly Item mine = new Item();
    int total;

    void Changes()
    {
        if (guard.mood is Angry angry) angry.with.count = 1; // expect: PCS0506
        var mood = guard.mood;
        mood.Age(); // expect: PCS0506
        var part = ((Angry)guard.mood).with;
        part.marks.Add(3); // expect: PCS0506
        foreach (var item in guard.bag) item.count = 0; // expect: PCS0506
        foreach (var (key, item) in guard.named) item.count = key.Length; // expect: PCS0506
        foreach (var pair in guard.named) pair.Value.count++; // expect: PCS0506
        var first = guard.bag.First(one => one.count > 3);
        first.count = 2; // expect: PCS0506
        if (guard.named.TryGetValue("a", out var found)) found.count = 3; // expect: PCS0506
        guard.bag.ForEach(one => one.count = 0); // expect: PCS0506
        var next = guard?.line.Peek();
        next.count = 5; // expect: PCS0506
        var slot = guard.slot;
        slot.item.count = 6; // expect: PCS0506
        switch (guard.mood)
        {
            case Angry { with: Item with }: with.count = 8; break; // expect: PCS0506
            case Calm calm: calm.since = 9; break; // expect: PCS0506
        }
        Empty(part); // expect: PCS0506
    }

    static void Empty(Item item) => item.count = 0;

    // Read, or this machine's own
    void Reads()
    {
        total = guard.mood is Angry angry ? angry.level + angry.with.count : guard.mood.Years();
        foreach (var item in guard.bag) total += item.count;
        var slot = guard.slot;
        slot.size = 3;
        slot.item = mine;
        var held = guard.item;
        total += held.count;
        held = mine;
        held.count = 4;
        var made = guard.bag.Select(item => new Item { count = item.count }).ToList();
        foreach (var item in made) item.count = 0;
        var sum = guard.bag.Aggregate(new Item(), (all, item) => { all.count += item.count; return all; });
        sum.count = total;
        var friend = guard.friend;
        total += friend.hp;
        var own = guard.own;
        own.count = 3;
    }
}
