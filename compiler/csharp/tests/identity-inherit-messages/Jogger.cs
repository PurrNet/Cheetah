using PurrNet.Cheetah;
using UnityEngine;

// Mover's Start and Update, each run for a Jogger with this Pace
public class Jogger : Mover
{
    protected override int Pace() => 3;
}
