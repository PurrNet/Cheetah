using PurrNet.Cheetah;
using UnityEngine;

// What its states ask of it and have it do: the clock, a search, a ray, its place, another of its components, a sheep's
// field, a method its class overrides
public class Cat : Animal
{
    public Mode mode = new Rest();
    public Sheep target;
    public float since;
    public int entered, left;

    [Simulate]
    void Tick() => mode.Tick(this);

    public void Go(Mode next)
    {
        mode.Exit(this);
        mode = next;
        since = Match.time;
        mode.Enter(this);
    }

    public bool Rested() => Match.time - since > 0.09f;

    public bool Grounded() => Physics.Raycast(transform.position, Vector3.down, 2f);

    public Sheep Closest()
    {
        Sheep best = null;
        float least = 100f;
        foreach (var sheep in FindAll<Sheep>())
        {
            float away = Vector3.Distance(sheep.transform.position, transform.position);
            if (sheep.hp > 0 && away < least)
            {
                best = sheep;
                least = away;
            }
        }
        return best;
    }

    public float Away => target.transform.position.x - transform.position.x; // expect: PCS0938

    public void Step() => transform.position += new Vector3(1, 0, 0);

    public void Bite()
    {
        target.hp--; // expect: PCS0938
        GetComponent<Stomach>().food++;
    }

    public override void Scare(int by) => fear += 2 * by;
}
