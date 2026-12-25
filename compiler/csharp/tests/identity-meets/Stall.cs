using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// A class of the game's that is data (step 3b: the simulation keeps it as a value), made by its constructors, which
// only set fields (step 3c: each is a function that makes the value; the field a constructor leaves has the value it
// is declared with)
[Serializable]
public class Order
{
    public int cost;
    public float time = 2f;
    public Order(int cost) { this.cost = cost; }
    public Order(int cost, float time) { this.cost = cost; this.time = time; }
}

// ...kept in a Queue and a List (step 3c's collections), and the one of its class (step 3b's `Instance`)
public class Stall : SimulatedIdentity
{
    public static Stall Only;
    public Queue<Order> orders = new Queue<Order>();
    public List<Order> done = new List<Order>();
    public Order last;
    public int age, paid, waiting, big;
    public float lastTime;

    void Awake()
    {
        Only = this;
    }

    [Simulate] public void OnTick()
    {
        age++;
        if (age == 1)
        {
            orders.Enqueue(new Order(3));
            orders.Enqueue(new Order(4, 1.5f));
            orders.Enqueue(new Order(5));
        }
        waiting = 0;
        foreach (var order in orders) waiting += order.cost;
        if (age % 2 == 0 && orders.Count > 0)
        {
            var first = orders.Peek();
            paid += first.cost;
            last = orders.Dequeue();
            lastTime = last.time;
            done.Add(last);
        }
        big = done.Count(o => o.cost > 3);
    }
}
