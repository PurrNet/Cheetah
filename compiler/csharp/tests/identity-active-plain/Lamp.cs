using PurrNet.Cheetah;
using UnityEngine;

public class Lamp : SimulatedIdentity
{
    public int lit;
    public Lamp other;
    public GameObject glass;  // only shown: no simulated line names it
    public Transform hook;    // the match's, as simulated code reads its place
    public bool wanted;

    [Simulate]
    void OnTick()
    {
        if (hook != null) lit += (int)hook.position.x;
        if (lit == 30) gameObject.SetActive(false);
        if (lit == 60) other?.Relight(); // expect: PCS0902
    }

    // Simulated code's, as what calls it is
    void Relight() => gameObject.SetActive(true);

    // ---- Said: this machine's code, on the match's object ----

    void Update()
    {
        gameObject.SetActive(lit > 0); // expect: PCS0944
        this.gameObject.SetActive(true); // expect: PCS0944
        transform.gameObject.SetActive(true); // expect: PCS0944
        other.gameObject.SetActive(false); // expect: PCS0944
        other?.gameObject.SetActive(false); // expect: PCS0944
        hook.gameObject.SetActive(false); // expect: PCS0944
        var mine = other.gameObject;
        mine.SetActive(false); // expect: PCS0944
        glass.SetActive(lit > 0);
        if (Input.GetKeyDown(KeyCode.Space)) Hide();
    }

    // An unmarked method that an unmarked one calls: at the line, and not at the call too
    void Hide()
    {
        gameObject.SetActive(false); // expect: PCS0944
    }

    // What a button may call, and a lambda it is given
    public void Toggle() => gameObject.SetActive(!gameObject.activeSelf); // expect: PCS0944
    public System.Action Later() => () => gameObject.SetActive(false); // expect: PCS0944

    // ---- Not said ----

    // The editor's
    void OnValidate() { gameObject.SetActive(wanted); Apply(); }
    void Apply() => gameObject.SetActive(wanted);
    [ContextMenu("Hide")] void HideInEditor() => gameObject.SetActive(false);
#if UNITY_EDITOR
    void Preview() => gameObject.SetActive(true);
#endif
    void LateUpdate() { if (!Application.isPlaying) gameObject.SetActive(wanted); }

    // Only shown
    void OnMouseDown() => glass.SetActive(false);
    [View] void Show() { glass.SetActive(lit > 0); Turns.Turn(glass, true); }
}
