using UnityEngine;

public class Shelf : MonoBehaviour
{
    [SerializeReference] public IEffect first;
    public Freeze freeze;
    public Page page;
    public Album album;

    void Update()
    {
        first?.Play();
        foreach (var effect in album.effects)
            effect.Play();
    }
}
