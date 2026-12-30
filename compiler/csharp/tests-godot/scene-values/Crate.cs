using PurrNet.Cheetah;

namespace Game;

public interface IHurt { void Hurt(int by); }

public partial class Crate : SimulatedIdentity, IHurt
{
    public int Hp = 3;

    public void Hurt(int by) => Hp -= by;
}
