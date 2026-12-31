using UnityEngine;
using UnityEngine.AI;

public class LinkNotes : MonoBehaviour
{
    public int jumps;

    public void Took(OffMeshLinkData data)
    {
        if (data.valid && data.linkType == OffMeshLinkType.LinkTypeJumpAcross) jumps++;
    }

    void Update()
    {
        if (jumps > 10) jumps = 0;
    }
}
