using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

// A search of a class nothing changes that no line tests is a copy: the list may move under it
public class Rota : SimulatedIdentity
{
    List<Post> posts = new List<Post>();
    public int ticks, taken, left;

    [Simulate]
    void Tick()
    {
        ticks++;
        posts.Add(new Post { id = ticks * 7 % 10 });
        if (posts.Count < 4) return;
        var least = posts.OrderBy(p => p.id).First();
        posts.RemoveAll(p => p.id == least.id);
        taken = taken * 3 + least.id;
        left = left * 3 + posts.Count;
    }
}
