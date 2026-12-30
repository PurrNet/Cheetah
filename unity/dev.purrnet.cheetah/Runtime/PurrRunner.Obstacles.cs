#if PURR_UNITY_AI
using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.AI;

namespace PurrNet.Cheetah.Unity
{
    // An obstacle's settings, as Unity's NavMeshObstacle has them
    struct PurrObstacleIs : IEquatable<PurrObstacleIs>
    {
        internal NavMeshObstacleShape shape;
        internal Vector3 center, size;
        internal float moveThreshold, timeToStationary;
        internal bool enabled, carving, onlyStationary;

        public bool Equals(PurrObstacleIs to) => shape == to.shape && center.Equals(to.center) && size.Equals(to.size) && moveThreshold.Equals(to.moveThreshold)
            && timeToStationary.Equals(to.timeToStationary) && enabled == to.enabled && carving == to.carving && onlyStationary == to.onlyStationary;

        internal static PurrObstacleIs Of(NavMeshObstacle one) => new PurrObstacleIs
        {
            shape = one.shape, center = one.center, size = one.size, moveThreshold = one.carvingMoveThreshold, timeToStationary = one.carvingTimeToStationary,
            enabled = one.enabled, carving = one.carving, onlyStationary = one.carveOnlyStationary,
        };

        // (Unity fits an obstacle to its mesh again as its shape is set, so its place and its size come after)
        internal void Put(NavMeshObstacle one)
        {
            if (one.shape != shape) one.shape = shape;
            if (!one.center.Equals(center)) one.center = center;
            if (!one.size.Equals(size)) one.size = size;
            if (one.carvingMoveThreshold != moveThreshold) one.carvingMoveThreshold = moveThreshold;
            if (one.carvingTimeToStationary != timeToStationary) one.carvingTimeToStationary = timeToStationary;
            if (one.carveOnlyStationary != onlyStationary) one.carveOnlyStationary = onlyStationary;
            if (one.carving != carving) one.carving = carving;
            if (one.enabled != enabled) one.enabled = enabled;
        }
    }

    // A shown GameObject's NavMeshObstacle, where its entity has an obstacle
    internal sealed class PurrObstacleShown
    {
        internal static readonly PurrObstacleShown None = new PurrObstacleShown(); // Its GameObject has none: code gave the entity one

        internal NavMeshObstacle Of;
        internal PurrEntity View; // Null once let go
        internal PurrObstacleIs Home, Given, Is; // As its file has it, as the match last had it, and as Unity took that
        internal Vector3 Velocity;
        internal uint Seen; // The pass that last found its entity's
        internal float ChangedAt = -1; // When plain code's change of it was first seen
    }

    // The match's obstacles on Unity's own NavMeshObstacles: a View, a HUD and plain C# read from one what the match has of it,
    // and Unity's own agents, which only this machine sees, go around it where the match's do. One that code took from
    // its entity is off. Each is as its file has it again once its GameObject is let go. A game that has no obstacle has no
    // Navigation.Obstacle in its schema, and none of this runs.
    public sealed unsafe partial class PurrRunner
    {
        const float ObstacleSettles = 0.25f; // Seconds: one changed in the Inspector is the match's by then
        const int ObstacleLooks = 8; // How many are looked at each frame for a change by plain code

        int obstacleType = -1;
        int obstacleEnabled, obstacleShape, obstacleCenter, obstacleSize, obstacleRadius, obstacleHeight, obstacleCarves, obstacleOnlyStationary,
            obstacleMoveThreshold, obstacleTimeToStationary, obstacleVelocity;
        int obstacleRound; // The number of the package's ObstacleShape.Round
        uint obstacleStamp, obstaclePass;
        int obstacleNext;
        readonly List<PurrObstacleShown> obstacles = new List<PurrObstacleShown>();
        HashSet<string> obstaclesSaid;

        void ObstacleBound()
        {
            obstacleType = -1;
            obstacleStamp = 0;
            var type = schema?.TypeIndex("Navigation.Obstacle") ?? -1;
            var t = schema?.Type(type);
            var shape = t?.Field("shape");
            if (shape == null || shape.kind != "enum" || shape.size != 4 || (uint)shape.@ref >= (uint)schema.enums.Length) return;
            var shapes = schema.enums[shape.@ref];
            var round = Array.IndexOf(shapes.members, "Round");
            if (round < 0) return;
            bool At(string name, string kind, uint size, out int offset)
            {
                var f = t.Field(name);
                offset = f != null ? (int)f.offset : 0;
                return f != null && f.type == kind && f.size == size && f.offset + size <= t.size;
            }
            if (!At("enabled", "bool", 1, out obstacleEnabled) || !At("center", "float3", 12, out obstacleCenter) || !At("size", "float3", 12, out obstacleSize)
                || !At("radius", "float", 4, out obstacleRadius) || !At("height", "float", 4, out obstacleHeight) || !At("carves", "bool", 1, out obstacleCarves)
                || !At("onlyStationary", "bool", 1, out obstacleOnlyStationary) || !At("moveThreshold", "float", 4, out obstacleMoveThreshold)
                || !At("timeToStationary", "float", 4, out obstacleTimeToStationary) || !At("velocity", "float3", 12, out obstacleVelocity))
                return;
            obstacleShape = (int)shape.offset;
            obstacleRound = shapes.values[round];
            obstacleType = type;
            asked[ownerOf[type]] = true;
        }

        // Once the frame's objects are placed. A frame with the last one's rows and objects (`quiet`) only looks for what plain
        // code changed
        void ObstaclesPlaced(int count, bool quiet)
        {
            if (obstacleType < 0) return;
            var stamp = packet.Stamp((uint)obstacleType);
            if (!quiet || stamp == 0 || stamp != obstacleStamp)
            {
                var n = packet.Rows((uint)obstacleType, out var stride, out var entities, out var values);
                if (n > 0 && values == null) return; // (Asked for this frame: the next one's packet has them)
                obstacleStamp = stamp;
                obstaclePass++;
                for (var k = 0; k < n; k++)
                {
                    var view = entities[k] < (uint)count ? byRow[entities[k]] : null;
                    if (ReferenceEquals(view, null) || view == null) continue;
                    var shown = view.Obstacle ?? ObstacleFound(view);
                    if (shown == PurrObstacleShown.None || shown.Of == null) continue;
                    shown.Seen = obstaclePass;
                    ObstacleGiven(shown, values + (long)k * stride);
                }
                for (var i = obstacles.Count - 1; i >= 0; i--)
                {
                    var shown = obstacles[i];
                    if (shown.View == null || shown.Of == null) obstacles.RemoveAt(i); // Let go
                    else if (shown.Seen != obstaclePass && shown.Given.enabled) ObstaclePut(shown, new PurrObstacleIs
                    {
                        shape = shown.Given.shape, center = shown.Given.center, size = shown.Given.size, moveThreshold = shown.Given.moveThreshold,
                        timeToStationary = shown.Given.timeToStationary, carving = shown.Given.carving, onlyStationary = shown.Given.onlyStationary,
                    });
                }
            }
            for (var i = Math.Min(ObstacleLooks, obstacles.Count); i > 0; i--)
            {
                if (++obstacleNext >= obstacles.Count) obstacleNext = 0;
                ObstacleLooked(obstacles[obstacleNext]);
            }
        }

        PurrObstacleShown ObstacleFound(PurrEntity view)
        {
            if (!view.TryGetComponent<NavMeshObstacle>(out var of)) return view.Obstacle = PurrObstacleShown.None;
            var shown = new PurrObstacleShown { Of = of, View = view, Home = PurrObstacleIs.Of(of), Velocity = of.velocity };
            shown.Given = shown.Is = shown.Home;
            obstacles.Add(shown);
            return view.Obstacle = shown;
        }

        void ObstacleGiven(PurrObstacleShown shown, byte* row)
        {
            var round = *(int*)(row + obstacleShape) == obstacleRound;
            var radius = *(float*)(row + obstacleRadius);
            var to = new PurrObstacleIs
            {
                enabled = row[obstacleEnabled] != 0, carving = row[obstacleCarves] != 0, onlyStationary = row[obstacleOnlyStationary] != 0,
                shape = round ? NavMeshObstacleShape.Capsule : NavMeshObstacleShape.Box, center = *(Vector3*)(row + obstacleCenter),
                size = round ? new Vector3(radius * 2, *(float*)(row + obstacleHeight), radius * 2) : *(Vector3*)(row + obstacleSize),
                moveThreshold = *(float*)(row + obstacleMoveThreshold), timeToStationary = *(float*)(row + obstacleTimeToStationary),
            };
            if (!to.Equals(shown.Given)) ObstaclePut(shown, to);
            var velocity = *(Vector3*)(row + obstacleVelocity);
            if (velocity.Equals(shown.Velocity)) return;
            shown.Velocity = velocity;
            shown.Of.velocity = velocity;
        }

        static void ObstaclePut(PurrObstacleShown shown, in PurrObstacleIs to)
        {
            to.Put(shown.Of);
            shown.Given = to;
            shown.Is = PurrObstacleIs.Of(shown.Of); // (Unity keeps no size below none)
            shown.ChangedAt = -1;
        }

        // One that plain code changed is put back as the match has it, and that's said, once a name
        void ObstacleLooked(PurrObstacleShown shown)
        {
            if (shown.View == null || shown.Of == null) return;
            if (PurrObstacleIs.Of(shown.Of).Equals(shown.Is))
            {
                shown.ChangedAt = -1;
                return;
            }
            var now = Time.realtimeSinceStartup;
            if (shown.ChangedAt < 0) shown.ChangedAt = now;
            if (now - shown.ChangedAt < ObstacleSettles) return;
            ObstaclePut(shown, shown.Given);
            obstaclesSaid ??= new HashSet<string>();
            if (!obstaclesSaid.Add(shown.Of.name)) return;
            Debug.LogWarning($"Purr: {shown.Of.name}'s NavMeshObstacle was changed outside simulated code, so the match changed it back. " +
                "Change it in a [Simulate], [On<T>] or [Command] method, like `GetComponent<NavMeshObstacle>().enabled = false;`.", shown.Of);
        }

        // A GameObject let go has its obstacle as its file does
        static void ObstacleHome(PurrEntity view)
        {
            var shown = view.Obstacle;
            view.Obstacle = null;
            if (shown == null || shown == PurrObstacleShown.None) return;
            shown.View = null;
            if (shown.Of != null) shown.Home.Put(shown.Of);
        }
    }
}
#else
namespace PurrNet.Cheetah.Unity
{
    // A project without Unity's AI module has no NavMeshObstacle to show one on
    public sealed unsafe partial class PurrRunner
    {
        void ObstacleBound() { }
        void ObstaclesPlaced(int count, bool quiet) { }
        static void ObstacleHome(PurrEntity view) { }
    }
}
#endif
