using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Teller : SimulatedIdentity
{
    public Split split;
    public Best best;
    public Price price;
    public Score score;
    public Round round;
    public Aim aim;
    public List<Order> orders = new List<Order>();

    string Aimed => $"{aim}";

    [Simulate]
    void Run()
    {
        round.seconds++;
        if (Match.tick == 2)
            Debug.Log($"{split} {best} {price} {score} {round} {Aimed}");
        if (Match.tick == 3)
            Debug.Log(string.Join(", ", orders));
    }
}
