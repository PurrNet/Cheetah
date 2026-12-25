using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

// The ones that are done, removed each way it is written
public class Culls : SimulatedIdentity
{
    List<Card> live = new List<Card>(), done = new List<Card>();
    public int ticks, state, one, copied, tested, listed, found, back, sum;

    [Simulate]
    void Tick()
    {
        ticks++;
        for (int i = 0; i < 3; i++) { state = (state * 1103 + 12345) % 65536; live.Add(new Card { id = ticks * 3 + i, power = state % 13 }); }

        foreach (var card in live)
            if (card.power == 7) { live.Remove(card); one = one * 3 % 10007 + card.id; break; }

        foreach (var card in live.ToList())
        {
            card.power--;
            if (card.power < 0) live.Remove(card);
        }
        copied = copied * 3 % 10007 + live.Count;

        foreach (var card in live.Where(c => c.power == 3 && c.id != ticks).ToList())
        {
            live.Remove(card);
            card.Play(ticks);
            done.Add(card);
        }
        tested = tested * 3 % 10007 + done.Count + live.Count;

        var dead = live.Where(c => c.power == 1).ToList();
        foreach (var d in dead) live.Remove(d);
        listed = listed * 3 % 10007 + live.Count;

        var most = live.Find(c => c.power > 9);
        if (most != null)
        {
            live.Remove(most);
            most.name = "most";
            done.Add(most);
            found = found * 3 % 10007 + most.id;
        }

        for (int i = live.Count - 1; i >= 0; i--)
        {
            var card = live[i];
            card.power -= card.id % 2;
            if (card.power == 5) { live.RemoveAt(i); done.Insert(0, card); }
        }
        if (done.Count > 12) { var last = done[3]; done.Remove(last); back = back * 3 % 10007 + last.id; }
        if (done.Count > 12) done.RemoveRange(5, 6);
        sum = 0;
        foreach (var card in live) sum = (sum * 5 + card.id + card.power) % 100003;
        foreach (var card in done) sum = (sum * 5 + card.id + card.power * 3 + card.name.Length) % 100003;
        if (live.Count > 10) live.RemoveRange(0, 4);
    }
}
