using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Doer : SimulatedIdentity
{
    public PlayerID target;
    public int hp;
    public Vector3 home;
    public Stats stats;
    public Plan plan = new Plan();
    public Rocket rocket;
    public Rocket prefab;
    public AudioSource sound;
    public int[] slots = new int[3];
    public List<int> items = new List<int>();
    public static int count;
    public event Action<int> onHit;
    public int Armor { get; set; }

    // Changes
    [ShouldPredict] bool Sets(PlayerID player) { hp = 3; return true; } // expect: PCS0621
    [ShouldPredict] bool Counts(PlayerID player) => hp++ > 3; // expect: PCS0621
    [ShouldPredict] bool SetsPart(PlayerID player) { home.x += 1; return true; } // expect: PCS0621
    [ShouldPredict] bool Adds(PlayerID player) { items.Add(3); return true; } // expect: PCS0621
    [ShouldPredict] bool SetsItem(PlayerID player) { items[0] = 3; return true; } // expect: PCS0621
    [ShouldPredict] bool ClearsSame(PlayerID player) { var mine = items; mine.Clear(); return true; } // expect: PCS0621
    [ShouldPredict] bool SetsOther(PlayerID player) { rocket.fuel -= 1; return true; } // expect: PCS0621
    [ShouldPredict] bool AddsToOther(PlayerID player) { rocket.parts.Add(1); return true; } // expect: PCS0621
    [ShouldPredict] bool Moves(PlayerID player) { transform.position = Vector3.zero; return true; } // expect: PCS0621
    [ShouldPredict] bool SetsStatic(PlayerID player) { count++; return true; } // expect: PCS0621
    [ShouldPredict] bool SetsProperty(PlayerID player) { Armor = 2; return true; } // expect: PCS0621
    [ShouldPredict] bool SetsEach(PlayerID player) { foreach (var r in Match.FindAll<Rocket>()) r.fuel = 1; return true; } // expect: PCS0621
    [ShouldPredict] bool SetsTarget(PlayerID player) { target = player; return target == player; } // expect: PCS0621
    [ShouldPredict] bool SetsByWorld(PlayerID player, World world) { world.Set(default(Entity), new Glow { power = 2 }); return true; } // expect: PCS0621
    [ShouldPredict] bool Heals(PlayerID player) { stats.Heal(); return true; } // expect: PCS0621
    [ShouldPredict] bool SetsPlan(PlayerID player) { plan.steps = 3; return true; } // expect: PCS0621
    [ShouldPredict] bool Fills(PlayerID player) { Fill(items); return true; } // expect: PCS0621
    [ShouldPredict] bool Raises(PlayerID player) { Raise(ref hp); return true; } // expect: PCS0621
    [ShouldPredict] bool Sorts(PlayerID player) { Array.Sort(slots); items.Sort(); return true; } // expect: PCS0621
    [ShouldPredict] bool Turns(PlayerID player) { home.Normalize(); return true; } // expect: PCS0621
    [ShouldPredict] bool Bumps(PlayerID player) { Bump(); return true; }

    // Does
    [ShouldPredict] bool Spawns(PlayerID player) { Instantiate(prefab); return true; } // expect: PCS0621
    [ShouldPredict] bool Destroys(PlayerID player) { Destroy(gameObject); return true; } // expect: PCS0621
    [ShouldPredict] bool Sends(PlayerID player) { Send(new Hit { amount = 1 }); return true; } // expect: PCS0621
    [ShouldPredict] bool Commands(PlayerID player) { rocket.Refuel(); return true; } // expect: PCS0621
    [ShouldPredict] bool Rolls(PlayerID player) => UnityEngine.Random.value > 0.5f; // expect: PCS0621
    [ShouldPredict] bool RollsRange(PlayerID player) => UnityEngine.Random.Range(0, 3) == 1; // expect: PCS0621
    [ShouldPredict] bool Logs(PlayerID player) { Debug.Log("asked"); return true; } // expect: PCS0621
    [ShouldPredict] bool Starts(PlayerID player) { StartCoroutine(Later()); return true; } // expect: PCS0621
    [ShouldPredict] bool Shows(PlayerID player) { View(() => Debug.Log("x")); return true; } // expect: PCS0621
    [ShouldPredict] bool Plays(PlayerID player) { sound.Play(); return true; } // expect: PCS0621
    [ShouldPredict] bool TurnsOff(PlayerID player) { gameObject.SetActive(false); return true; } // expect: PCS0621
    [ShouldPredict] bool Disables(PlayerID player) { enabled = false; return true; } // expect: PCS0621
    [ShouldPredict] bool Flashes(PlayerID player) { rocket.Flash(); return true; } // expect: PCS0621
    [ShouldPredict] bool Finishes(PlayerID player) { Match.Finish(); return true; } // expect: PCS0621
    [ShouldPredict] bool AddsPart(PlayerID player) { AddComponent(new Glow()); return true; } // expect: PCS0621
    [ShouldPredict] bool Invokes(PlayerID player) { Invoke(nameof(Bump), 1); return true; } // expect: PCS0621
    [ShouldPredict] bool Gives(PlayerID player) { GiveOwnership(player); return true; } // expect: PCS0621
    [ShouldPredict] bool RaisesEvent(PlayerID player) { onHit?.Invoke(3); return true; } // expect: PCS0621
    [ShouldPredict] bool Hears(PlayerID player) { onHit += Heard; return true; } // expect: PCS0621
    [ShouldPredict] bool Spreads(PlayerID player) { foreach (var i in items.Parallel()) { } return true; } // expect: PCS0621

    void Bump() { hp++; } // expect: PCS0621
    void Heard(int i) { }
    IEnumerator Later() { yield return null; }
    static void Fill(List<int> into) { into.Add(1); }
    static void Raise(ref int of) { of++; }
}
