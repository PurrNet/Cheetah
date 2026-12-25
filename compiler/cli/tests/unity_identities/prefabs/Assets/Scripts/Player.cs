using System;
using PurrNet.Cheetah;

public enum Weapon { Fist, Sword }

[Serializable]
public struct Shield { public int size; }

[Serializable]
public struct Source { public int x; }

public enum Tag { Red, Blue }

// In no namespace, on a prefab of its name (Assets/Player.prefab), the only one that holds it: as most first projects
// have it. In that prefab's text `Player` is the prefab, so the bake writes its root's component as the alias
// PurrGame.Player.Type, which is Player. So are its fields' types: Weapon.prefab and Shield.prefab are beside it, and
// Source and Tag are the bake's own
public class Player : SimulatedIdentity
{
    public int hp = 5;
    public Weapon weapon;
    public Shield shield;
    public Source source;
    public Tag team;
}
