using PurrNet.Cheetah;

// What the Inspector wires Health's events to in the scene, with code's own listeners beside them
public class Manager : SimulatedIdentity
{
    public int overs, score, hits;
    public long order;
    public float scale = 1;
    public bool flagged;
    public string said = "";
    public Health watching;
    public Health seen;
    public Spare spare;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        watching.onHit.AddListener(Score); // expect: PCS0938
        watching.onHit.AddListener(Hit);
        watching.onDeath.AddListener(Done);
    }

    public void GameOver()
    {
        overs += 1;
        order = order * 10 + 1;
    }

    public void Score(int points)
    {
        score += points;
        order = order * 10 + 2;
    }

    public void Scale(float by) => scale *= by;

    public void Flag(bool on) => flagged = on;

    public void Shout(string word) => said += word;

    // Not wired yet: a hint, so it compiles and the Inspector can list it (PCS0937)
    public void Bonus(int points) => score += points * 2; // expect: PCS0937

    public void Watch(Health health)
    {
        seen = health;
        order = order * 10 + 3;
    }

    void Hit(int left)
    {
        hits += 1;
        order = order * 10 + 4;
        // Code's own Score goes; the one the Inspector wired stays, as Unity's RemoveListener leaves it
        if (hits == 1) watching.onHit.RemoveListener(Score); // expect: PCS0938
        if (hits == 2 && spare != null) Destroy(spare.gameObject);
    }

    void Done()
    {
        order = order * 10 + 5;
    }

    // A command and a method the simulation runs, which the Inspector names and the simulation doesn't call: the
    // bake says why (the facts' "listeners")
    [Command, WithOwnership]
    public void Restart() => overs = 0;

    [Simulate]
    void Tick() { }
}
