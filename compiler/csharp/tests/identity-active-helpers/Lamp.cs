using PurrNet.Cheetah;
using UnityEngine;

// Counts the ticks it is on
public class Lamp : SimulatedIdentity
{
    public int lit;

    [Simulate]
    void Glow() => lit += 1;

    public void Turn(bool on) => gameObject.SetActive(on);

    // Turns what it is handed, called through a reference
    public void TurnOther(GameObject other, bool on) => other.SetActive(on); // expect: PCS0938
}
