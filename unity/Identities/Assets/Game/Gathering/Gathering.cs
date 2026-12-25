// What a frame costs by what a class has, beside the plain Members of a Crowd: SceneRecord.cs (Assets/Record) makes
// thousands of each of these in a player and prints it. The Crowd scene has the Gathering, and Assets/Editor/CrowdSetup.cs
// makes its prefabs.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // A list of lists reaches plain C# in a component that is a struct: a class's own field of one isn't shown (PCS0601)
    public struct Menu : IComponent
    {
        public List<List<string>> courses;
    }

    // Makes them as it is told to, in rows of a hundred, and lets them go
    public class Gathering : SimulatedIdentity
    {
        public Onlooker onlookerPrefab; // Prefabs, set in the Inspector
        public Caller callerPrefab;
        public Guest guestPrefab;

        // Text within containers, one at a time written over (Write): nothing else of the Gathering ever changes, so
        // plain C# has the new one only if the text itself is looked at (CrowdTests)
        [System.NonSerialized] public Dictionary<string, int> seats = new Dictionary<string, int>();
        [System.NonSerialized] public Dictionary<int, List<string>> tables = new Dictionary<int, List<string>>();
        [System.NonSerialized] public HashSet<string> dishes = new HashSet<string>();
        [System.NonSerialized] public List<string> toasts = new List<string>();

        [Command]
        public void Watch(int count, [Sender] PlayerID sender = default)
        {
            for (var i = 0; i < count; i++)
            {
                var one = Instantiate(onlookerPrefab, new Vector3(i % 100 * 2, 0, 20 + i / 100 * 2), Quaternion.identity);
                one.number = i;
            }
        }

        [Command]
        public void Assemble(int count, [Sender] PlayerID sender = default)
        {
            for (var i = 0; i < count; i++)
            {
                var one = Instantiate(callerPrefab, new Vector3(i % 100 * 2, 0, 20 + i / 100 * 2), Quaternion.identity);
                one.number = i;
            }
        }

        [Command]
        public void Invite(int count, [Sender] PlayerID sender = default)
        {
            for (var i = 0; i < count; i++)
            {
                var one = Instantiate(guestPrefab, new Vector3(i % 100 * 2, 0, 20 + i / 100 * 2), Quaternion.identity);
                one.number = i;
                one.host = sender;
            }
        }

        [Command]
        public void CallOut(bool on, [Sender] PlayerID sender = default)
        {
            foreach (var one in FindAll<Caller>()) one.calling = on;
        }

        [Command]
        public void Stroll(bool on, [Sender] PlayerID sender = default)
        {
            foreach (var one in FindAll<Guest>()) one.walking = on;
        }

        // A map's key, a text in a map's list, a set's, a list's, and one in a list of lists
        [Command]
        public void Write(int where, string text, [Sender] PlayerID sender = default)
        {
            if (where == 0)
            {
                seats.Clear();
                seats[text] = 1;
            }
            if (where == 1) tables[1] = new List<string> { "first", text };
            if (where == 2)
            {
                dishes.Clear();
                dishes.Add(text);
            }
            if (where == 3)
            {
                toasts.Clear();
                toasts.Add(text);
            }
            if (where == 4) AddComponent(new Menu { courses = new List<List<string>> { new List<string> { "soup" }, new List<string> { "bread", text } } });
        }

        [Command]
        public void Disperse([Sender] PlayerID sender = default)
        {
            foreach (var one in FindAll<Onlooker>()) Destroy(one.gameObject);
            foreach (var one in FindAll<Caller>()) Destroy(one.gameObject);
            foreach (var one in FindAll<Guest>()) Destroy(one.gameObject);
            foreach (var one in FindAll<Member>()) Destroy(one.gameObject);
        }
    }
}
