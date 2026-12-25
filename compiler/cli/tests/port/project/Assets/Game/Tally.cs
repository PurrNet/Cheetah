// A plain class a MonoBehaviour might use: no script of Unity's, so the porter leaves it as it is.
public class Tally
{
    public int count;

    public void Add(int n)
    {
        count += n;
    }
}
