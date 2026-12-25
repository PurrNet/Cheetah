// Methods of one class that share a name as C# lets them: handlers told apart by what they hear, a method the simulation
// runs beside a helper of its name, static properties with code outside a simulated class, and a command sent to an
// entity from another namespace.
using PurrNet;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }
public struct Hit : IEvent { public int damage; }
public struct Heal : IEvent { public int amount; }

public struct Health : IComponent
{
    const int Most = 10;
    public int value;

    public static int Full => Most * 2;
}

public static class Harm
{
    const int Base = 3;
    static int Cap => Base * 2;
    static float Share { get; } = 0.5f;                  // Nothing sets it, so it is its value
    public static int Floor { get { return Cap - Health.Full; } }

    [On<Events.EarlySpawned>, With<Main>] static void Setup()
    {
        var gate = Spawn(new Health { value = Health.Full }, new Doors.Locks.Gate());
        Spawn(new Halls.Guard());
        gate.Send(new Hit { damage = Cap });
        gate.Send(new Heal { amount = Floor });
    }

    [On<Hit>] static void Heard(Hit hit, ref Health health) => health.value -= hit.damage;
    [On<Heal>] static void Heard(Heal heal, ref Health health) => health.value += (int)(heal.amount * Share);

    // The one the simulation runs calls the helper of its name
    [Simulate] static void Tick(ref Health health) => health.value = Tick(health.value, 1);
    static int Tick(int value, int by) => value + by > Floor ? value + by : Floor;
}

namespace Doors.Locks
{
    public static class Keys
    {
        [Command] public static void Turn(int times, ref Health health, [Sender] PlayerID sender) => health.value += times;
    }
}

namespace Halls
{
    using Doors.Locks;

    public static class Hands
    {
        [View, Native] static void Ask(Health health, Entity entity)
        {
            if (health.value == 1) entity.Turn(3);
        }
    }
}
