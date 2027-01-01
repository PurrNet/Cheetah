// What purr writes of a .purr file's events for Unity's plain C#, where that is all this test needs of them
namespace PurrNet.Cheetah.Authoring.Duel
{
    public class Hit : IEvent
    {
        public int damage;
    }

    public class RoundOver : IEvent
    {
        public int number;
    }
}
