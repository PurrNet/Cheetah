using PurrNet.Cheetah;
using UnityEngine;

public enum Stance { Open, Low }

public class Brawler : SimulatedIdentity
{
    public int power;
    public bool blocking;
    public Stance stance;
    public Vector3 aim;
}
