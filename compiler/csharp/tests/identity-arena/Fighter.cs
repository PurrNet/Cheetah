using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using static PurrNet.Cheetah.Results;
using Debug = UnityEngine.Debug;

namespace Arena
{
    public class Fighter : SimulatedIdentity
    {
        public Entity target;
        public List<int> picks;

        // system Arena.Fighter_Aim(mut Fighter fighter, Body body, query (...) others): `entity` is this entity
        [Simulate]
        void Aim(Body body, Query<FighterRow> others)
        {
            var best = 1e9f;
            foreach (var o in others)
            {
                if (o.entity == entity) continue;
                var d = Vector2.Distance(o.body.position, body.position);
                if (d < best && !o.health.IsDead())
                {
                    best = d;
                    target = o.entity;
                }
            }
            picks.Add((int)best);
            picks.Sort((a, b) => b.CompareTo(a));
        }

        // system Arena.Fighter_Strike(Fighter fighter, mut World world)
        [Simulate]
        void Strike(ref World world)
        {
            if (!world.Has<Health>(target)) return;
            world.Edit(target, (ref Health health) =>
            {
                health.hits += 1;
            });
            target.Send(new Hit { attacker = entity, damage = 10 });
        }
    }

    public static partial class Game
    {
        [On<Hit>]
        static void TakeHit(Hit hit, ref Health health, Entity entity)
        {
            health.Hurt(hit.damage);
            if (health.IsDead())
            {
                entity.Send(new Died());
                entity.Destroy();
            }
        }
    }
}
