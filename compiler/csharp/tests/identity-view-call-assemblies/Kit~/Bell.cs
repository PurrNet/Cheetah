// Another assembly of the game's (uses.txt names it `Kit`): a class and a static class with [ViewCall] methods, which
// the folder above calls from its own simulated code.
using PurrNet.Cheetah;
using UnityEngine;

namespace Kit
{
    public enum Peal { Soft, Loud }

    public partial class Bell : SimulatedIdentity
    {
        public int rung;
        public AudioSource sound;

        [ViewCall]
        public void Chime(float volume, int times = 2, string by = "nobody") => sound.volume = volume * times;

        [ViewCall, Verified]
        public void Crack() => sound.Stop();

        // An enum of this assembly's: its own code hands it, another assembly's can't
        [ViewCall]
        public void Ring(float volume, Peal peal = Peal.Loud)
        {
            sound.volume = peal == Peal.Loud ? volume : volume * 0.5f;
            sound.Play();
        }

        [Simulate]
        void Swing()
        {
            rung++;
            if (rung == 9) Ring(1f, Peal.Soft);
        }
    }

    public static partial class Tower
    {
        public static int tolls;

        [ViewCall]
        public static void Toll(int times, string by) => tolls += times;
    }
}
