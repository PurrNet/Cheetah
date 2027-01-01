using UnityEngine;

// The waits it keeps, in files of their own
public partial class Reader
{
    readonly WaitForSeconds beat = new WaitForSeconds(0.1f);
}

public static class Beats
{
    public static readonly WaitForSeconds Long = new WaitForSeconds(0.2f);
}
