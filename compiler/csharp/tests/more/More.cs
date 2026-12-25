// More of the spelling reference: ordering phases, C functions, local entities, indexed loops, out and named
// arguments, Funcs, calls that take a block, an input with Sanitize, scene fields, names across namespaces, and
// a [Flags] enum worked on as its numbers.

using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Time = PurrNet.Cheetah.Builtins.Time;
using MinAttribute = PurrNet.Cheetah.Builtins.MinAttribute;

namespace Shared
{
    public enum Stages
    {
        Input,
        Physics,
        Late,
    }

    // A member worked out from others is written as its number: Both = 3
    [Flags]
    public enum Sides
    {
        None = 0,
        Left = 1,
        Right = 2,
        Both = Left | Right,
        Top = 1 << 2,
    }

    public struct Spark : IComponent
    {
        public Vector2 position;
        [Default(30)] public int framesLeft;
    }

    public static class Numbers
    {
        public static float Twice(float x) => x * 2;

        public static bool TryHalf(int value, out int half)
        {
            half = value / 2;
            return value % 2 == 0;
        }
    }
}

namespace Game
{
    using Shared;

    public struct Controls : IInput
    {
        [Clamp(-1, 1)] public Vector2 move;
        [Min(0), Max(3)] public int gear;
        public bool boost;

        void Sample(in Devices devices)
        {
            if (devices.keyboard.d.pressed) move.x += 1;
            if (devices.keyboard.space.pressed) boost = true;
        }

        void Sanitize()
        {
            if (gear == 0) boost = false;
        }
    }

    public struct Main : IScene
    {
        [Default(20)] public int size;
    }

    public struct Mover : IComponent
    {
        public Vector2 position;
        public Vector2 velocity;
        public List<int> trail;
    }

    public struct Wall : IComponent
    {
        public Vector2 position;
        public Sides open;
    }

    public struct WallRow : IRow
    {
        public Wall wall;
    }

    public static class Play
    {
        [DllImport("__Internal", EntryPoint = "stb_perlin_noise3")]
        static extern float Noise(float x, float y, float z, int xWrap, int yWrap, int zWrap);

        [On<Events.EarlySpawned>]
        static void SetupArena(Events.EarlySpawned spawned, in Main arena)
        {
            Spawn(new Mover { velocity = new Vector2(arena.size, 0) }, new Owner());
            Spawn(new Wall { open = Sides.Left });
        }

        [Simulate, Stage(Stages.Input)]
        static void Steer(in Controls input, ref Mover mover, Entity entity)
        {
            mover.velocity = input.move * Scale(by: 2, x: input.gear);
        }

        [Simulate, Stage(Stages.Physics, 10)]
        static void Move(ref Mover mover, in Time time, Query<WallRow> walls)
        {
            mover.position += mover.velocity * time.dt;
            foreach (var w in walls.Indexed())
            {
                if (Vector2.Distance(w.wall.position, mover.position) > 1) continue;
                mover.velocity = -mover.velocity;
            }
            if (Numbers.TryHalf(mover.trail.Count, out var half)) mover.trail.Add(half);
            mover.position.y = Noise(mover.position.x, 0, 0, 0, 0, 0);
        }

        [Simulate, After(nameof(Move))]
        static void Wrap(ref Mover mover)
        {
            mover.position = new Vector2(Mathf.Clamp(mover.position.x, -10, 10), Numbers.Twice(mover.position.y));
        }

        [View, Native]
        static void Trail(Mover mover)
        {
            Func<float, float> wobble = x => Mathf.Clamp(x, -10, 10);
            Local.Spawn(new Spark { position = new Vector2(wobble(mover.position.x), mover.position.y) });
            Twice(3, () =>
            {
                Local.Spawn(new Spark { position = mover.position, framesLeft = 10 });
            });
        }

        [View, Native]
        static void FadeSparks([Local] ref Spark spark, LocalEntity entity)
        {
            spark.position.y += 0.01f;
            spark.framesLeft -= 1;
            if (spark.framesLeft <= 0) entity.Destroy();
        }

        // A flag tested and set on the value's number, as code written before a [Flags] enum's own `&` and `|` were
        // taken does it (../identity-flags has those): the casts are the enum's number and the value a number is
        [Simulate]
        static void Open(ref Wall wall)
        {
            if (((int)wall.open & (int)Sides.Left) != 0) wall.open = (Sides)((int)wall.open | (int)Sides.Top);
            if (wall.open == Sides.Both) wall.open = (Sides)((int)wall.open & ~(int)Sides.Right);
        }

        static int Scale(int x, int by = 1) => x * by;

        static void Twice(int times, Action content)
        {
            for (var i = 0; i < Mathf.Min(times, 2); i++) content();
        }
    }
}
