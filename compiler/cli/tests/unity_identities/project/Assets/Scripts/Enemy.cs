using PurrNet.Cheetah;
using UnityEngine;

namespace Game
{
    // Needs a Health on its object (its system takes one) and moves its object (its facts' "transform")
    public class Enemy : SimulatedIdentity
    {
        public float speed;
        public Kind kind;

        [Simulate]
        void Chase(Health health)
        {
            if (health.hp > 0) speed += 1;
            transform.localPosition += new Vector3(speed, 0, 0) * Match.deltaTime;
        }

        [Command, WithOwnership]
        void Poison(int ticks, float strength) => speed -= ticks * strength;

        [Command, WithOwnership]
        void Heal() => speed = 1;
    }
}
