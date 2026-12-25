using PurrNet.Cheetah;
using UnityEngine.Events;

// Taking listeners off a UnityEvent no simulated code adds one to would take off nothing, so it is refused, with where
// listeners come off instead (the trial's `onHit.RemoveAllListeners()`). Where simulated code does add one
// (`onScore`), RemoveAllListeners and RemoveListener of what it added take it off, and a method it never added, or a
// lambda written at the removal, is refused the same way.
public partial class Target : SimulatedIdentity
{
    public int hp = 3, score;
    public UnityEvent<int> onHit;
    public UnityEvent onDeath = new UnityEvent();
    public UnityEvent<int> onScore = new UnityEvent<int>();

    [On<Events.Spawned>]
    void Started(Events.Spawned e)
    {
        onScore.AddListener(Scored);
    }

    [Simulate]
    void Update()
    {
        if (hp <= 0) return;
        hp -= 1;
        onHit.Invoke(hp); // expect: PCS0920
        onScore.Invoke(hp); // expect: PCS0920 PCS0936
        if (hp == 0)
        {
            onHit.RemoveAllListeners(); // expect: PCS0108
            onDeath.RemoveListener(Spent); // expect: PCS0108
            this.onDeath.RemoveAllListeners(); // expect: PCS0108
            onScore.RemoveListener(Spent); // expect: PCS0580
            onScore.RemoveListener(s => score += s); // expect: PCS0580
            onScore.RemoveListener(Scored);
            onScore.RemoveAllListeners();
        }
    }

    void Scored(int s) => score += s;

    // Never added by simulated code
    void Spent(int s) { }
    void Spent() { }
}
