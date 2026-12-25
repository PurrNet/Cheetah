// A crowd to measure a frame by: as many objects of one prefab as the test asks for, standing or walking. What the
// runner's frame costs by how many objects are shown, at rest and moved, is CrowdTests' (Assets/Tests/Play), which
// prints it; the prefab and the scene are made by Assets/Editor/CrowdSetup.cs.

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // The data-only crowd from the bullet example. No prefab or view rule.
    public struct CrowdBullet : IComponent
    {
        public Vector3 position;
        public Vector3 velocity;
    }

    // Makes members of its prefab when told to, in rows of a hundred, and tells them all, or one in so many, to walk
    // or to stand
    public class Crowd : SimulatedIdentity
    {
        public Member memberPrefab;   // A prefab, set in the Inspector
        public int made;

        [Command]
        public void HandoffBullet(int give, int take, [Sender] PlayerID sender = default)
        {
            foreach (var member in FindAll<Member>())
            {
                if (member.number == take) member.RemoveComponent<CrowdBullet>();
                if (member.number == give)
                    member.AddComponent(new CrowdBullet { position = new Vector3(987, give, 1), velocity = new Vector3(0, 0, 20) });
            }
        }

        [Command]
        public void Fire(int count, [Sender] PlayerID sender = default)
        {
            for (var i = 0; i < count; i++)
                Spawn(new CrowdBullet { position = new Vector3(i % 100, i / 100, 1), velocity = new Vector3(0, 0, 20) });
        }

        [Simulate]
        static void Fly(ref CrowdBullet bullet) => bullet.position += bullet.velocity * Match.deltaTime;

        [Command]
        public void Fill(int count, [Sender] PlayerID sender = default)
        {
            for (var i = 0; i < count; i++)
            {
                var member = Instantiate(memberPrefab, new Vector3(made % 100 * 2, 0, 20 + made / 100 * 2), Quaternion.identity);
                member.number = made;
                made += 1;
            }
        }

        [Command]
        public void Hang(int count, [Sender] PlayerID sender = default)
        {
            for (var i = 0; i < count; i++) Spawn(new Lamp { number = i }, new Hung { number = i });
        }

        // Every `nth` lamp lit, or put out, as `fired` more bullets come and `dropped` of the lamps go
        [Command]
        public void Light(int nth, bool on, int fired, int dropped, [Sender] PlayerID sender = default)
        {
            foreach (var lamp in FindAll<Lamp>())
            {
                if (lamp.number == dropped) Destroy(lamp.gameObject);
                else if (lamp.number % nth == 0) lamp.burns = on;
            }
            for (var i = 0; i < fired; i++) Spawn(new CrowdBullet { position = new Vector3(i, 0, 1), velocity = Vector3.zero });
        }

        [Command]
        public void Walk(bool on, [Sender] PlayerID sender = default)
        {
            foreach (var member in FindAll<Member>()) member.walking = on;
        }

        // Gives every member there is now a Burden
        [Command]
        public void Load([Sender] PlayerID sender = default)
        {
            foreach (var member in FindAll<Member>()) member.AddComponent(new Burden { of = member.number, weight = 1.5f });
        }

        // Gives the Burden of every `nth` member another weight
        [Command]
        public void Weigh(int nth, float weight, [Sender] PlayerID sender = default)
        {
            foreach (var member in FindAll<Member>())
            {
                if (member.number % nth == 0) member.AddComponent(new Burden { of = member.number, weight = weight });
            }
        }

        // The members whose number is a multiple of `nth`: a few that move among many that stand
        [Command]
        public void WalkEvery(int nth, bool on, [Sender] PlayerID sender = default)
        {
            foreach (var member in FindAll<Member>())
            {
                if (member.number % nth == 0) member.walking = on;
            }
        }

        // The member of a number goes: one that leaves from among the others
        [Command]
        public void Drop(int number, [Sender] PlayerID sender = default)
        {
            foreach (var member in FindAll<Member>())
            {
                if (member.number == number) Destroy(member.gameObject);
            }
        }
    }
}
