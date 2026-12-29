using PurrNet;
using PurrNet.Cheetah;

namespace Zoo
{
    // (in a namespace, which the functions made for its lookups are not in)
    public class Pet : Animal
    {
        public int friends;
        public Pet first;

        [Command]
        public static void Feed([Sender] PlayerID sender)
        {
            if (Match.TryGetPlayer(sender, out Pet pet)) pet.fed++;
            if (Match.TryGetPlayer<Animal>(sender, out var animal)) animal.fed += 10;
        }

        [Simulate]
        void Look()
        {
            friends = Match.AllPlayers<Pet>().Length;
            Keep(FindFirstObjectByType<Pet>());
        }

        void Keep(Pet found) => first = found;
    }
}
