using System.Collections;
using Transform = UnityEngine.Transform;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public static class Score
{
    // system (mut Totals totals, query (with UnityEngine.Tags.Enemy) everyTaggedEnemy, query (with Turret) everyTurret, query (with Enemy) everyEnemy, World world): once
    [Simulate]
    static void Count(ref Totals totals)
    {
        totals.enemies = GameObject.FindGameObjectsWithTag("Enemy").Length;   // counted: no list is made
        totals.turrets = Object.FindObjectsOfType<Turret>().Length;
        Enemy any = Object.FindObjectOfType<Enemy>();
        totals.anyHealth = any != null ? any.health : 0;
    }
}
