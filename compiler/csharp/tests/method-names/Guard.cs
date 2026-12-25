using PurrNet.Cheetah;

namespace Halls
{
    public class Guard : SimulatedIdentity
    {
        public Doors.Locks.Gate gate;

        [View, Native] static void Ask(Guard guard)
        {
            if (guard.gate) guard.gate.Open(2);
        }
    }
}
