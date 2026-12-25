public class Glinter : Flasher
{
    public int shield = 3;

    public override void Hurt(int by)
    {
        shield -= 1;
        base.Hurt(by - 1);
    }
}
