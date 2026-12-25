using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

// Made, stored and changed after: in a list, at a number, at a key, in a field
public class Orders : SimulatedIdentity
{
    List<Stack> queue = new List<Stack>();
    Dictionary<int, Stack> byDesk = new Dictionary<int, Stack>();
    Stack[] shown = { new Stack(), new Stack() };
    Stack last = new Stack();
    public int ticks, state, read, queued, desks, sum, turn;

    int Turn() { turn = (turn + 1) % 3; return turn; }
    void Late() { queue.Add(new Stack { item = 50 }); }

    [Simulate]
    void Tick()
    {
        ticks++;
        state = (state * 1103 + 12345) % 65536;

        var order = new Stack { item = state % 11 };
        queue.Add(order);
        order.count = state % 7;
        order.added.Add(ticks);
        order.Put(2, ticks + 1);
        read = read * 3 % 10007 + order.count + order.added.Count;

        for (int i = 0; i < 2; i++)
        {
            var first = new Stack();
            queue.Insert(0, first);
            first.item = i + ticks;
            first.count++;
        }

        // A number worked out once, where the name is bound
        var final = queue[queue.Count - 1];
        Late();
        final.count += Turn();
        var end = queue[^2];
        queue.Add(new Stack { item = 60 });
        end.item++;
        var picked = queue[Turn()];
        picked.count += 2;
        var turned = queue[turn];
        turn = 0;
        turned.item += 5;

        int desk = state % 5;
        var at = new Stack();
        byDesk[desk] = at;
        at.count = ticks;
        at.item += desk;

        var newest = new Stack { count = 3 };
        last = newest;
        newest.count *= ticks % 4;
        var show = new Stack();
        shown[ticks % 2] = show;
        show.count = newest.count + 1;

        if (queue.Count > 12) queue.RemoveRange(2, 7);
        queued = 0;
        foreach (var o in queue) queued = (queued * 7 + o.item * 3 + o.count + o.added.Count) % 100003;
        desks = byDesk.Values.Sum(o => o.count * 3 + o.item);
        sum = last.count * 100 + shown[0].count * 10 + shown[1].count;
    }
}
