using PurrNet.Cheetah;

// The most common base class in Unity code: a component for every type it is closed with. Its static, C#'s one for
// each type, is no static of the match's, and was taken for one with the name the class's statics are kept under
public class Singleton<T> : SimulatedIdentity where T : Singleton<T> // expect: PCS0500
{
    public static T Instance { get; private set; }
    public int made;
}
