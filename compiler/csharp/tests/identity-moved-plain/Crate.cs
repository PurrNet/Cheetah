using PurrNet.Cheetah;
using UnityEngine;

public class Crate : SimulatedIdentity
{
    public Crate other;
    public Transform model;   // only shown: no simulated line names it
    public Transform lid;     // the match's, as simulated code moves it
    public Vector3 start;
    public int turns;

    [Simulate]
    void OnTick()
    {
        transform.position += new Vector3(0, 0.1f, 0); // expect: PCS0900
        lid.localPosition = new Vector3(0, 1, 0); // expect: PCS0903
        turns++;
        Raise();
    }

    // Simulated code's, as what calls it is
    void Raise() => transform.Translate(0, 0.1f, 0); // expect: PCS0908

    // ---- Said: this machine's code, on the match's object ----

    void Update()
    {
        transform.position = start; // expect: PCS0948
        transform.position += Vector3.up; // expect: PCS0948
        this.transform.rotation = Quaternion.identity; // expect: PCS0948
        transform.localScale = Vector3.one; // expect: PCS0948
        gameObject.transform.forward = Vector3.right; // expect: PCS0948
        transform.Translate(0, 1, 0); // expect: PCS0948
        transform.Rotate(0, 1, 0); // expect: PCS0948
        transform.SetPositionAndRotation(start, Quaternion.identity); // expect: PCS0948
        transform.SetParent(other.transform); // expect: PCS0948
        other.transform.position = start; // expect: PCS0948
        lid.localPosition = start; // expect: PCS0506
        var its = other.transform;
        its.position = start; // expect: PCS0948
        its = transform;

        // Only shown, or only read
        model.localPosition = start;
        model.Rotate(0, 1, 0);
        Debug.Log(transform.position);
        if (transform.position.y > 2) Lift();
    }

    // An unmarked method that an unmarked one calls
    void Lift()
    {
        transform.position = start; // expect: PCS0948
    }

    // What a button may call, and a lambda it is given
    public System.Action Later() => () => transform.Rotate(0, 90, 0); // expect: PCS0948

    // ---- Not said ----

    // Kept across scene loads, which the match does itself
    void Awake() { transform.SetParent(null); DontDestroyOnLoad(gameObject); }

    // Nothing calls it yet
    void Jump() => transform.position += Vector3.up;

    // The editor's
    void OnValidate() { transform.position = start; Apply(); }
    void Apply() => transform.position = start;
    [ContextMenu("Back")] void BackInEditor() => transform.position = start;
#if UNITY_EDITOR
    void Preview() => transform.position = start;
#endif
    void LateUpdate() { if (!Application.isPlaying) transform.position = start; }
    [View] void Show() { model.localPosition = transform.position; }
}
