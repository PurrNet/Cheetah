using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    public enum DoseKind { Regular, Double }

    public struct Portion
    {
        public DoseKind kind;
        public int quantity;
    }

    // What a placed object can lose and get back: poisoned, it loses a point a tick down to one; cured, it recovers
    public class Health : SimulatedIdentity
    {
        public int value = 100;

        [Command]
        public void Poison([Sender] PlayerID sender = default) => AddComponent<Poisoned>();

        [Command]
        public void Cure([Sender] PlayerID sender = default) => RemoveComponent<Poisoned>();

        // A command that takes a list: what the doses came to, a hundred times, and how many there were
        public int dosed;

        [Command]
        public void Dose(System.Collections.Generic.List<int> amounts, [Sender] PlayerID sender = default)
        {
            int total = 0;
            foreach (var amount in amounts) total += amount;
            dosed = total * 100 + amounts.Count;
            GiveOwnership(sender);
        }

        // Only the player who sent the doses may prescribe a course, and only once.
        [Command, WithOwnership]
        public void Prescribe(Portion first, System.Collections.Generic.List<Portion> more)
        {
            int course = first.kind == DoseKind.Double ? first.quantity * 2 : first.quantity;
            foreach (var portion in more)
            {
                int amount = portion.kind == DoseKind.Double ? portion.quantity * 2 : portion.quantity;
                course = course * 10 + amount;
            }
            dosed = course;
            RemoveOwnership();
        }

        [Simulate]
        void Recover()
        {
            if (HasComponent<Poisoned>()) return;
            if (value < 100) value += 1;
        }
    }
}
