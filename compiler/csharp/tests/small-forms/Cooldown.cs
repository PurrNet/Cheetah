using System;
using PurrNet.Cheetah;

// A struct written before the script that keeps one: its use of the match's clock is fine, as nothing calls it yet
[Serializable]
public struct Cooldown
{
    public float length;
    float left;

    public bool Ready => left <= 0;
    public void Start() => left = length;
    public void Tick() { if (left > 0) left -= Match.deltaTime; }
}
