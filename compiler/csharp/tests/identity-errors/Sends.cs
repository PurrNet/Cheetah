using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// `SendMessage` by a name where the simulation can't call the methods directly, each told what to write. One it can
// call is read as the calls it makes (identity-messages-sent, and identity-messages-broadcast for the object and what is
// under it or above it).
public class Sends : SimulatedIdentity
{
    public int hp;
    public string which;
    public Sends other;

    void Doubled(int by) { }
    void Doubled(float by) { }
    IEnumerator Lingers() { yield return null; }
    void Paired(int a, int b) { }
    void Labeled(string text) { }
    static void Pinned() { }
    void Soak(int by) { }

    [Simulate]
    void Tick()
    {
        SendMessage(which, 2); // expect: PCS0504
        SendMessage("Gleam"); // expect: PCS0504
        SendMessage("Doubled", 1); // expect: PCS0504
        SendMessage("Lingers"); // expect: PCS0504
        SendMessage("Paired", 1); // expect: PCS0504
        SendMessage("Labeled", 3); // expect: PCS0504
        SendMessage("Soak"); // expect: PCS0504
        SendMessage("Soak", 2.5f); // expect: PCS0504
        SendMessage("Nobody"); // expect: PCS0504
        SendMessage("Pinned"); // expect: PCS0504
        SendMessage("Shimmer"); // expect: PCS0504
        SendMessage("Ward"); // expect: PCS0504
        SendMessage("Update"); // expect: PCS0504
        SendMessage("Soak", 1, hp > 0 ? SendMessageOptions.RequireReceiver : SendMessageOptions.DontRequireReceiver); // expect: PCS0504
        other?.SendMessage("Soak", 1); // expect: PCS0504
        SendMessageUpwards(which, 1); // expect: PCS0504
        BroadcastMessage("Doubled", 1); // expect: PCS0504
        void Local() { int One() => 1; SendMessage("Soak", One()); } // expect: PCS0112
        Local();
    }
}
