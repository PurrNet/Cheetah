using UnityEngine;

// A ScriptableObject, an asset of the build's, that implements IShown beside the simulated Board, and IPinned alone
public class Poster : ScriptableObject, IShown, IPinned
{
    public int size = 2;

    public void Show() { }

    public void Pin() { }
}
