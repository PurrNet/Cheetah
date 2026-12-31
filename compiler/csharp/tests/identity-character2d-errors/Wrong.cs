// What a 2D character's code can't say in simulated code, each with what to write.

using PurrNet.Cheetah;
using UnityEngine;

public class Wrong : SimulatedIdentity
{
    public PurrCharacterController2D character;

    [Simulate]
    void Made()
    {
        var made = new PurrCharacterController2D(); // expect: PCS0533
    }

    [Simulate]
    void Before() => character.Previous().SimpleMove(1); // expect: PCS0528

    // What a machine shows reads the match's character and changes nothing of it
    [View]
    void Shows(PurrCharacterController2D mine)
    {
        mine.stickSpeed = 1; // expect: PCS0553
    }

    [View]
    void Moves(PurrCharacterController2D mine)
    {
        mine.SimpleMove(1); // expect: PCS0553
    }
}
