// The fixture's commands, an identity's and static ones, and plain code asking for other simulated classes.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Fixture
{
    public struct Board : ISingleton
    {
        public int round;
    }

    public class Launcher : SimulatedIdentity
    {
        public int fired;
        [Local] public int found;
        [Local] public Body body;

        [Command]
        public void Fire(Vector3 toward, [Sender] PlayerID sender = default)
        {
            fired += 1;
        }

        // Every kind of value a call passes. An identity's command already has a target, so even the first
        // Entity goes into the payload.
        [Command]
        public void Paint(Entity self, Team team, Mood mood, string name, bool loud, Entity other, double amount, [Sender] PlayerID sender = default)
        {
            fired += (int)team;
        }

        // What the match hands the method's code is no part of a call, a value of PurrNet.Cheetah.Builtins' too
        [Command]
        public void Push(float force, in World world, Armor armor, ref Board board, PurrNet.Cheetah.Builtins.Random random, [Sender] PlayerID sender = default)
        {
            board.round += 1;
        }

        // A command's list can't contain text.
        [Command]
        public void QueueUnsupported(List<string> orders, [Sender] PlayerID sender = default)
        {
            fired += orders.Count;
        }

        // Plain C#: its questions about simulated classes are answered for the entity
        void Update()
        {
            found = 0;
            body = GetComponent<Body>();
            if (body != null) found += 1;
            if (TryGetComponent<Tag>(out var tag)) found += 10;
        }

        // ...and asked of the object, or for what is Unity's own (which stays as written)
        void LateUpdate()
        {
            if (gameObject.GetComponent<Body>() != null) found += 100;
            if (gameObject.TryGetComponent<Tag>(out var again)) found += 1000;
            if (GetComponent<UnityEngine.Transform>() != null) found += 10000;
            if (GetComponent(typeof(Body)) != null) found += 100000;
        }

        // The simulation's: its GetComponent is the lowering's to read, and stays as written; its object's
        // PurrRigidbody is the Box3D.Body its facts need, which the package's class is required for
        [Simulate]
        void Recoil()
        {
            var of = GetComponent<Body>();
            of.transform.Translate(0, 0, -1);
            Instantiate(shotPrefab);
            GetComponent<PurrRigidbody>().AddForce(0, 0, -1, ForceMode.Impulse);
        }

        // A prefab the simulation's code makes entities from (its facts' kind "prefab"): to plain C# it is Unity's
        // own field, the prefab the Inspector set, read as it was written
        public Body shotPrefab;

        void FixedUpdate()
        {
            if (shotPrefab != null) found += 1000000;
        }

        // Another entity's simulated class, as scenes.md's Hand.Take(Crate) has it: what the caller sends is the
        // entity its object shows
        [Command, WithOwnership]
        public void Take(Body crate, int count)
        {
            fired += count;
        }

        [Command]
        public void Queue(List<int> orders, [Sender] PlayerID sender = default)
        {
            fired += orders.Count;
        }

        [Command, WithOwnership]
        public void OrderBatch(Order first, List<Order> more, Quote quote)
        {
            fired += first.quantity + more.Count + quote.prices.Length;
        }
    }

    public struct Order
    {
        public Team team;
        public int quantity;
    }

    public struct Quote
    {
        public int[] prices;
        public string note;
    }

    public static class Rules
    {
        // To the match
        [Command]
        public static void Restart(int round, [Sender] PlayerID sender, ref Board board)
        {
            board.round = round;
        }

        // To an entity
        [Command]
        public static void Kick(Entity who, float force, Team by, [Sender] PlayerID sender)
        {
        }

        public static class Duels
        {
            [Command]
            public static void Restart(int round, [Sender] PlayerID sender)
            {
            }
        }
    }
}
