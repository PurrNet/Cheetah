// An event whose struct refers to another object, however deep: plain C# that hears it is handed the object showing it,
// so its class is one the runtime keeps from the start, as a class a method takes is (IdentityWeaver.RefersWithin).

using PurrNet.Cheetah;

namespace Views
{
    public class Gong : SimulatedIdentity { }

    public struct Blow
    {
        public Gong gong;
        public int strength;
    }

    public struct Struck : IEvent
    {
        public Blow blow;
    }

    public class Ringer : SimulatedIdentity
    {
        [On<Struck>, Local]
        void Toll(Struck struck)
        {
            Seen.Amount = struck.blow.strength;
        }
    }
}
