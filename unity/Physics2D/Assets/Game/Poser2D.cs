using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A figure of the Looks2D scene (Assets/Editor/LooksSetup2D.cs), whose animator goes to the state it's told
    public class Poser2D : SimulatedIdentity
    {
        public int told;

        PurrAnimator anim;
        int soon, layer;
        float blend, cover;
        string state;

        void Awake() => anim = GetComponent<PurrAnimator>();

        // A blend of 0 is a cut
        [Command]
        public void Go(string state, int layer, float blend, [Sender] PlayerID sender = default)
        {
            told += 1;
            if (blend > 0) anim.CrossFadeInFixedTime(state, blend, layer, 0f);
            else anim.Play(state, layer, 0f);
        }

        // The same some ticks later, which a machine that plays ahead then has in the tick it's in
        [Command]
        public void Soon(string state, int layer, float blend, float cover, [Sender] PlayerID sender = default)
        {
            (this.state, this.layer, this.blend, this.cover) = (state, layer, blend, cover);
            soon = 10;
        }

        [Simulate]
        void Later()
        {
            if (soon == 0 || --soon > 0) return;
            anim.SetLayerWeight(1, cover);
            Go(state, layer, blend);
        }

        [Command]
        public void Turn(bool on, [Sender] PlayerID sender = default)
        {
            told += 1;
            gameObject.SetActive(on);
        }
    }
}
