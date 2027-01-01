using Godot;
using PurrNet.Cheetah;

public partial class Boss : Enemy
{
    public int Rage;

    protected override bool ChasesMe(PlayerID player)
    {
        if (Rage > 10) return true;
        return base.ChasesMe(player);
    }
}
