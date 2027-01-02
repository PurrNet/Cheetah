// What a [ShouldPredict] method can't be (Shapes.cs, Rules.cs), can't do (Doer.cs) and can't read (Reader.cs)

using System;
using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public struct Hit : IEvent { public int amount; }
public struct HeroInput : IInput { public float aim; }
public struct Glow : IComponent { [Local] public float light; public int power; }
public struct Stats { public int hp; public void Heal() { hp++; } }
public class Plan { public int steps; }

public struct Tag { [ShouldPredict] bool InStruct(PlayerID player) => true; } // expect: PCS0039
public interface IAsk { [ShouldPredict] bool InInterface(PlayerID player); } // expect: PCS0039
public class Plain { [ShouldPredict] bool InPlain(PlayerID player) => true; } // expect: PCS0011
