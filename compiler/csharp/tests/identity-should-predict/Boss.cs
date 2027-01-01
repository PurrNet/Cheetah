using PurrNet;

// An override takes its base's place, though only the base is marked
public class Boss : Enemy
{
    protected override bool ChasesMe(PlayerID player)
    {
        if (shield != null && shield.Alive) return false;
        foreach (var one in seen)
            if (one == player) return true;
        return base.ChasesMe(player);
    }
}
