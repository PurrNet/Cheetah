using PurrNet;
using PurrNet.Cheetah;

namespace Doors.Locks
{
    public class Gate : SimulatedIdentity
    {
        public int opened;

        [On<Hit>] void Heard(Hit hit) => opened -= hit.damage;
        [On<Heal>] void Heard(Heal heal) => opened += Harm.Floor;

        [Command] public void Open(int by, [Sender] PlayerID sender = default) => opened += by;
    }
}
