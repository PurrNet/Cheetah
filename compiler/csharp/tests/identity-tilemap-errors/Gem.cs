using UnityEngine.Tilemaps;

public class Gem : Tile // expect: PCS0565
{
    public int worth;
}

public class BigGem : Gem
{
    public int size;
}
