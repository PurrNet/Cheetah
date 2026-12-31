using System;
using Godot;
using PurrNet.Cheetah;

public partial class BadShelfUser : SimulatedIdentity
{
    [Export] public BadShelf Shelf;

    [Simulate]
    void Stock()
    {
        Action put = () => Shelf.Put(); // expect: PCS0510
        put(); // expect: PCS0542
        Action beside = () => Shelf.Beside(); // expect: PCS0510
        beside(); // expect: PCS0542
    }
}
