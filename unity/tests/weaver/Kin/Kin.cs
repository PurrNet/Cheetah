// Classes under classes and an interface of simulated classes (what the
// post-processor writes of them): a Harvester under a Unit,
// an Aura under an abstract Weapon, a Crate and the Unit implementing IDamageable, and a plain script that reads them
// through each.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Serialization;

namespace Kin
{
    public interface IDamageable
    {
        int Health { get; }
        void Hurt(int amount);
    }

    public class Unit : SimulatedIdentity, IDamageable
    {
        public int health;
        [Local] public int marked;
        public Unit leader;
        public IDamageable foe;
        [FormerlySerializedAs("enemies")] public List<IDamageable> foes;
        [Local] public IDamageable aimedAt;

        public int Health { get; private set; }

        public void Hurt(int amount)
        {
            health -= amount;
        }

        [Simulate]
        protected virtual void Tick()
        {
            Health = health;
        }
    }

    // Under Unit: its entity has both components, its object one script
    public class Harvester : Unit
    {
        public int carried;
        [Local] public int aimed;

        protected override void Tick()
        {
            base.Tick();
            carried += 1;
        }

        // Plain code of its own: what it reads of the class above is stored in it as in any Unit
        void Update()
        {
            aimed = health + carried;
        }
    }

    // Abstract: no object holds one, and its fields are on every Aura's entity
    public abstract class Weapon : SimulatedIdentity
    {
        public int level;
    }

    public class Aura : Weapon
    {
        public float radius;
    }

    public class Crate : SimulatedIdentity, IDamageable
    {
        public int hp;

        public int Health => hp;

        public void Hurt(int amount)
        {
            hp -= amount;
        }
    }

    // A script that is no simulated class: it reads each through the class above, through the interface, and asks
    public class Scout : MonoBehaviour
    {
        public Harvester harvester;
        public Aura aura;
        public IDamageable seen;
        public int health, carried, level, seenHealth, foesSeen;
        public Unit asked, leaderSeen;
        public IDamageable askedThrough, triedThrough, foeSeen;
        public bool has, hasThrough, tried;

        void Update()
        {
            health = harvester.health;
            carried = harvester.carried;
            leaderSeen = harvester.leader;
            foeSeen = harvester.foe;
            foesSeen = harvester.foes.Count;
            level = aura.level;
            seenHealth = seen.Health;
            harvester.marked = 3;
            harvester.aimed = 4;
        }

        public void Ask()
        {
            asked = GetComponent<Unit>();
            askedThrough = GetComponent<IDamageable>();
            tried = TryGetComponent<IDamageable>(out triedThrough);
            has = harvester.HasComponent<Unit>();
            hasThrough = harvester.HasComponent<IDamageable>();
        }
    }
}
