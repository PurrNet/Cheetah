using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public enum Mood { Idle, Hunt, Flee }

// An enemy of an enum and a switch, which hunts the nearest of a list and flees at last
public class Brain : SimulatedIdentity
{
    public List<Transform> prey;
    public Mood mood;
    public int feeling, ate, ticks, kinds;
    public string words = "";
    Dictionary<Mood, int> spent = new Dictionary<Mood, int>();
    Transform nearest;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        spent[mood] = spent.TryGetValue(mood, out int so) ? so + 1 : 1;
        kinds = spent.Count * 1000 + spent[mood];
        switch (mood)
        {
            case Mood.Idle:
                if (ticks > 10) Go(Mood.Hunt);
                break;
            case Mood.Hunt:
                nearest = default;
                float least = float.MaxValue;
                foreach (Transform one in prey)
                {
                    float far = Vector3.Distance(one.position, transform.position);
                    if (!one.gameObject.activeSelf || far >= least) continue;
                    least = far;
                    nearest = one;
                }
                if (nearest == null) { Go(Mood.Flee); break; }
                transform.position = Vector3.MoveTowards(transform.position, nearest.position, 6 * Match.deltaTime);
                if ((nearest.position - transform.position).magnitude < 0.05f) { nearest.gameObject.SetActive(false); ate++; }
                break;
            default:
                transform.position += Vector3.back * Match.deltaTime;
                break;
        }
        feeling = (int)mood;
    }

    void Go(Mood to)
    {
        words += $"{mood}>{to} ";
        mood = to;
    }
}
