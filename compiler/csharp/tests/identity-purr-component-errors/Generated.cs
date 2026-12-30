// What purr writes of a .purr file's component for Unity's scenes, where that is all this test needs of it
namespace PurrNet.Cheetah.Unity
{
    public abstract class PurrComponent : UnityEngine.MonoBehaviour { }
}

namespace PurrNet.Cheetah.Authoring.Duel
{
    public class Player : PurrNet.Cheetah.Unity.PurrComponent
    {
        public int health;
        public void Heal(int amount) { }
    }
}
