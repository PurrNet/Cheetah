using PurrNet;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace PredictionBench
{
    // A tick of the arena over lists filled from the actors and written back to them. A player's machine has those it
    // sees and plays them as if there were no others.
    public partial class Arena
    {
        [Simulate, With(typeof(Owner))]
        static void Command(ArenaPawn player, in DriveInput input)
            => ArenaRules.Command(ref player.actor.lastSequence, ref player.actor.buttons, input.sequence, input.x, input.z);

        [Simulate]
        static void Step(Arena arena)
        {
            if (Actors == 0) return;
            var there = new bool[Actors];
            var actors = new ArenaActor[Actors];
            var shots = new ArenaShot[Actors * ArenaRules.Slots];
            foreach (var one in Match.FindAll<ArenaPawn>())
            {
                there[one.index] = true;
                actors[one.index] = one.actor;
                shots[one.index * ArenaRules.Slots] = one.shot0;
                shots[one.index * ArenaRules.Slots + 1] = one.shot1;
                shots[one.index * ArenaRules.Slots + 2] = one.shot2;
            }

            var first = new int[Side * Side]; // The actors on each tile, as lists
            var next = new int[Actors];
            Place(actors, first, next);
            Think(actors, first, next);
            for (var i = 0; i < Actors; i++)
            {
                var a = actors[i];
                if (a.health <= 0) continue;
                a.aim = ArenaRules.Aim(a.buttons, a.aim);
                ArenaRules.Move(ref a.x, ref a.z, ref a.vx, ref a.vz, a.buttons, Side);
                actors[i] = a;
            }
            Place(actors, first, next);
            Separate(actors, first, next);
            Place(actors, first, next);
            var hits = new int[Actors];
            var kills = new int[Actors];
            Fly(actors, shots, first, next, hits, kills);
            Finish(there, actors, shots, hits, kills);
            Tick++;

            foreach (var one in Match.FindAll<ArenaPawn>())
            {
                one.actor = actors[one.index];
                one.shot0 = shots[one.index * ArenaRules.Slots];
                one.shot1 = shots[one.index * ArenaRules.Slots + 1];
                one.shot2 = shots[one.index * ArenaRules.Slots + 2];
                Show(arena, one, actors);
            }
        }

        // An actor is sent to the players it is near, and to its own
        static void Show(Arena arena, ArenaPawn one, ArenaActor[] actors)
        {
            if (Sight == 0)
            {
                Visibility.Set(one.seen, Audience.All);
                return;
            }
            var who = Audience.None;
            for (var p = 0; p < Players; p++)
                if (ArenaRules.Away(actors[p].x - one.actor.x, actors[p].z - one.actor.z) <= Sight * ArenaRules.Tile)
                    who.Add(arena.ready[p]);
            Visibility.Set(one.seen, who);
        }

        static void Place(ArenaActor[] actors, int[] first, int[] next)
        {
            for (var tile = 0; tile < first.Length; tile++) first[tile] = -1;
            for (var i = 0; i < actors.Length; i++)
            {
                if (actors[i].health <= 0) continue;
                var tile = ArenaRules.TileOf(actors[i].x, actors[i].z, Side);
                next[i] = first[tile];
                first[tile] = i;
            }
        }

        static void Think(ArenaActor[] actors, int[] first, int[] next)
        {
            for (var i = Players; i < actors.Length; i++)
            {
                if (actors[i].health <= 0 || !ArenaRules.Thinks(i, Tick)) continue;
                int fromX = actors[i].x, fromZ = actors[i].z, tileX = fromX / ArenaRules.Tile, tileZ = fromZ / ArenaRules.Tile;
                int toTileX = ArenaRules.Min(Side - 1, tileX + ArenaRules.Sight), toTileZ = ArenaRules.Min(Side - 1, tileZ + ArenaRules.Sight);
                int best = int.MaxValue, target = -1, toX = 0, toZ = 0;
                for (var z = ArenaRules.Max(0, tileZ - ArenaRules.Sight); z <= toTileZ; z++)
                for (var x = ArenaRules.Max(0, tileX - ArenaRules.Sight); x <= toTileX; x++)
                for (var other = first[z * Side + x]; other >= 0; other = next[other])
                {
                    if (other == i) continue;
                    int dx = actors[other].x - fromX, dz = actors[other].z - fromZ;
                    if (!ArenaRules.Nearer(dx, dz, other, best, target)) continue;
                    best = ArenaRules.Away(dx, dz);
                    target = other;
                    toX = dx;
                    toZ = dz;
                }
                actors[i].buttons = ArenaRules.Thought(i, Tick, target >= 0, toX, toZ);
            }
        }

        static void Separate(ArenaActor[] actors, int[] first, int[] next)
        {
            var pushX = new int[actors.Length];
            var pushZ = new int[actors.Length];
            for (var i = 0; i < actors.Length; i++)
            {
                if (actors[i].health <= 0) continue;
                int byX = 0, byZ = 0;
                int x = actors[i].x, z = actors[i].z, tileX = x / ArenaRules.Tile, tileZ = z / ArenaRules.Tile;
                // Nobody stands on the outermost tiles, which are walls
                for (var atZ = tileZ - 1; atZ <= tileZ + 1; atZ++)
                for (var atX = tileX - 1; atX <= tileX + 1; atX++)
                for (var other = first[atZ * Side + atX]; other >= 0; other = next[other])
                    if (other != i) ArenaRules.Push(x - actors[other].x, z - actors[other].z, i < other, ref byX, ref byZ);
                pushX[i] = byX;
                pushZ[i] = byZ;
            }
            for (var i = 0; i < actors.Length; i++)
            {
                var a = actors[i];
                if (a.health <= 0) continue;
                ArenaRules.Pushed(ref a.x, ref a.z, pushX[i], pushZ[i], Side);
                actors[i] = a;
            }
        }

        static void Fly(ArenaActor[] actors, ArenaShot[] shots, int[] first, int[] next, int[] hits, int[] kills)
        {
            var victims = new int[shots.Length];
            for (var s = 0; s < shots.Length; s++)
            {
                victims[s] = -1;
                var shot = shots[s];
                if (shot.life <= 0) continue;
                if (!ArenaRules.Fly(ref shot.x, ref shot.z, shot.aim, ref shot.life, Side))
                {
                    shots[s] = default;
                    continue;
                }
                shots[s] = shot;
                var victim = int.MaxValue;
                int toX = (shot.x + ArenaRules.Radius) / ArenaRules.Tile, toZ = (shot.z + ArenaRules.Radius) / ArenaRules.Tile;
                for (var z = (shot.z - ArenaRules.Radius) / ArenaRules.Tile; z <= toZ; z++)
                for (var x = (shot.x - ArenaRules.Radius) / ArenaRules.Tile; x <= toX; x++)
                for (var other = first[z * Side + x]; other >= 0; other = next[other])
                    if (other < victim && ArenaRules.Hits(shot.x, shot.z, shot.owner, other, actors[other].x, actors[other].z)) victim = other;
                if (victim == int.MaxValue) continue;
                victims[s] = victim;
                hits[victim]++;
            }
            for (var s = 0; s < shots.Length; s++)
            {
                var victim = victims[s];
                if (victim < 0) continue;
                if (ArenaRules.Kills(actors[victim].health, hits[victim])) kills[shots[s].owner]++;
                shots[s] = default;
            }
        }

        static void Finish(bool[] there, ArenaActor[] actors, ArenaShot[] shots, int[] hits, int[] kills)
        {
            for (var i = 0; i < actors.Length; i++)
            {
                if (!there[i]) continue;
                var a = actors[i];
                a.kills += kills[i];
                switch (ArenaRules.Finish(ref a.health, ref a.wait, ref a.deaths, ref a.shots, a.buttons, hits[i]))
                {
                    case ArenaRules.Reborn:
                        a.vx = 0;
                        a.vz = 0;
                        ArenaRules.SpawnPoint(i, a.deaths, Side, out a.x, out a.z);
                        break;
                    case ArenaRules.Fired:
                        shots[i * ArenaRules.Slots + (a.shots - 1) % ArenaRules.Slots] =
                            new ArenaShot { x = a.x, z = a.z, aim = a.aim, life = ArenaRules.ShotLife, owner = i };
                        break;
                }
                actors[i] = a;
            }
        }
    }
}
