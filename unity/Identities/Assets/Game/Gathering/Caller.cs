using PurrNet.Cheetah;

namespace Identities
{
    // Sent by a Caller to itself, each tick
    public struct Called : IEvent
    {
        public int number;
        public float loud;
    }

    // One that sends an event each tick while told to, which its own handler on this machine hears
    public class Caller : SimulatedIdentity
    {
        public int number;
        public bool calling;
        [Local] public int heard; // This machine's
        [Local] public float loudest;

        [Simulate]
        void Call()
        {
            if (calling) entity.Send(new Called { number = number, loud = number + 0.5f });
        }

        [On<Called>, Local]
        void Hear(Called called)
        {
            heard++;
            loudest = called.loud;
        }
    }
}
