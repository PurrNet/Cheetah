// What a View reads of the simulation is handed to it in the event that carries it: numbers, bools, text, enums, vectors,
// rotations, colors and entities. What an event can't carry is refused, with how to hand the View what it needs.
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

public struct Named : IEvent { public int points; }

public partial class Handed : SimulatedIdentity
{
    public int score;
    public string title = "nobody";
    public List<int> scores = new List<int>();
    public Bolt bolt;
    public Animator animator;
    public Text label;
    public Hud hud;
    public AudioSource source;

    int Doubled => score * 2;

    [On<Named>]
    void OnNamed(Named named)
    {
        score += named.points;
        title = "somebody";
        scores.Add(score);
        View(() => animator.SetInteger("Doubled", Doubled)); // expect: PCS0544
        View(() => hud.Take(scores)); // expect: PCS0544
        View(() => hud.Make(bolt)); // expect: PCS0544
        // A local made of Unity's on the simulation's line, read by no line of the simulation's, says where it goes as
        // any line that reaches Unity does: in the View that reads it
        var clip = source.clip; // expect: PCS0548
        score += 1;
        source.PlayOneShot(clip); // expect: PCS0548
    }
}

public class Hud : MonoBehaviour
{
    public void Take(List<int> values) { }
    public void Make(Bolt prefab) { }
    public void Say(string text) { }
}
