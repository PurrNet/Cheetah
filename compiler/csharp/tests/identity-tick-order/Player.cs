using PurrNet.Cheetah;

public class Player : SimulatedIdentity
{
    public int step;
    public int hp = 10;
    public int flashes;
    [Local] public int pings;
    [Local] public int confirmedPings;

    [On<Events.Spawned>]
    void Ready() => step = 1;

    [Simulate]
    public void Move()
    {
        step += 1;
        entity.Send(new Hit { damage = 1 });
    }

    [On<Hit>]
    void Flash() => flashes += 1;

    [On<Hit>]
    void Hurt(Hit h) => hp -= h.damage;

    [On<Hit>, Local]
    void Ping() => pings += 1;

    [On<Hit>, Local, Verified]
    void ConfirmedPing() => confirmedPings += 1;
}
