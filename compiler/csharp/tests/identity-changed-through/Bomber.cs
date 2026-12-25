// A field of another entity's that names a third, changed through: `bomb.ownerPlayer.activeBombs -= 1` changes the
// Bomber the field names (an Edit of it), as `var o = bomb.ownerPlayer; o.activeBombs -= 1;` does; the field itself is
// only read. Where the field names nothing, the Edit changes nothing, as `?.` would.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Bombs", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public class Bomber : SimulatedIdentity
{
    public int activeBombs;
    public int score;

    public void Lose(int by) => score -= by;
}
