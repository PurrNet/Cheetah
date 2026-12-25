using UnityEngine;
using PurrNet.Cheetah;

public static class Crier                                           // expect: PCS0540
{
    [ViewCall] public static void Cry(int loud) { }
}
