using PurrNet.Cheetah;

// What Nulls.cs's references name.
public class Wanted : SimulatedIdentity
{
    public int hp;
    public Wanted next;
    public System.Collections.Generic.List<int> marks;

    public void Hurt(int by) => hp -= by;

    public int Peek(int more) => hp + more;

    public void Tell() => UnityEngine.Debug.Log(hp);
}
