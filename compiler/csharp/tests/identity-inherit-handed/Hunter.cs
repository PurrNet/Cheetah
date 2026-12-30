// One of a class under the one a method asks for, handed to it: held by a field, found by FindAll, or the code's own. The
// method has the entity's component of the class it names
using System.Collections.Generic;
using PurrNet.Cheetah;

public class Hunter : SimulatedIdentity
{
    public Boss Enemy;
    public List<Boss> Bosses = new List<Boss>();
    public int Weak;

    [Simulate]
    void Hunt()
    {
        if (Enemy == null) return;
        Damage.Hurt(Enemy, 1);
        Damage.Twice(Enemy, 2);
        Enemy.Rage++;
        if (Damage.Weak(Enemy)) Weak++; // expect: PCS0902
        foreach (var boss in Bosses)
            if (boss != null) Damage.Hurt(boss, 3);
    }

    [Simulate]
    void Sweep()
    {
        foreach (var boss in FindAll<Boss>())
        {
            if (boss.Rage > 3) Damage.Hurt(boss, boss.Rage);
            if (Damage.Weak(boss)) Weak++; // expect: PCS0907
        }
    }
}
