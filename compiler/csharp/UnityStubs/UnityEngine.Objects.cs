// Stand-ins for Unity's objects, beside UnityEngine.cs: what a MonoBehaviour is and has, so a simulated identity
// (Purr's SimulatedIdentity, a MonoBehaviour) compiles outside Unity. Transform has every public member Unity's has
// (6000.x), as the lowering's coverage test goes through them: each is mapped or refused with its reason. Nothing
// runs these but the shown lines' harness, which hears what a GameObject's SetActive and a ParticleSystem are asked
// (UnityEngine.Presentation.cs).

using System.Collections;

namespace UnityEngine
{
    public class Object
    {
        public string name { get; set; }
        public HideFlags hideFlags { get; set; }

        public int GetInstanceID() => 0;
        public override string ToString() => name;
        public override bool Equals(object other) => ReferenceEquals(this, other);
        public override int GetHashCode() => 0;

        public static implicit operator bool(Object exists) => !ReferenceEquals(exists, null);
        public static bool operator ==(Object x, Object y) => ReferenceEquals(x, y);
        public static bool operator !=(Object x, Object y) => !ReferenceEquals(x, y);

        public static void Destroy(Object obj) { }
        public static void Destroy(Object obj, float t) { }
        public static void DestroyImmediate(Object obj) { }
        public static void DontDestroyOnLoad(Object target) { }

        // Every form Unity has: the generic ones are what a typed prefab binds to, the others what an `Object` does
        public static T Instantiate<T>(T original) where T : Object => original;
        public static T Instantiate<T>(T original, Vector3 position, Quaternion rotation) where T : Object => original;
        public static T Instantiate<T>(T original, Vector3 position, Quaternion rotation, Transform parent) where T : Object => original;
        public static T Instantiate<T>(T original, Transform parent) where T : Object => original;
        public static T Instantiate<T>(T original, Transform parent, bool worldPositionStays) where T : Object => original;
        public static Object Instantiate(Object original) => original;
        public static Object Instantiate(Object original, Vector3 position, Quaternion rotation) => original;
        public static Object Instantiate(Object original, Vector3 position, Quaternion rotation, Transform parent) => original;
        public static Object Instantiate(Object original, Transform parent) => original;
        public static Object Instantiate(Object original, Transform parent, bool instantiateInWorldSpace) => original;

        public static T FindObjectOfType<T>() where T : Object => null;
        public static T FindObjectOfType<T>(bool includeInactive) where T : Object => null;
        public static Object FindObjectOfType(System.Type type) => null;
        public static T[] FindObjectsOfType<T>() where T : Object => null;
        public static T[] FindObjectsOfType<T>(bool includeInactive) where T : Object => null;
        public static T FindFirstObjectByType<T>() where T : Object => null;
        public static T FindAnyObjectByType<T>() where T : Object => null;
        // Every one of a type, in the forms Unity has had (the two with a sort mode until 6000.6, which wants the
        // two without): of a simulated class each is a loop over its entities (Lowerer.Identity.Tags.cs)
        public static T[] FindObjectsByType<T>() where T : Object => null;
        public static T[] FindObjectsByType<T>(FindObjectsInactive findObjectsInactive) where T : Object => null;
        public static T[] FindObjectsByType<T>(FindObjectsSortMode sortMode) where T : Object => null;
        public static T[] FindObjectsByType<T>(FindObjectsInactive findObjectsInactive, FindObjectsSortMode sortMode) where T : Object => null;
    }

    public enum FindObjectsSortMode { None, InstanceID }

    public enum FindObjectsInactive { Exclude, Include }

    public enum HideFlags { None }

    public enum Space { World, Self }

    public class Component : Object
    {
        public Transform transform => null;
        public GameObject gameObject => null;
        public string tag { get; set; }

        public T GetComponent<T>() => default;
        public Component GetComponent(System.Type type) => null;
        public Component GetComponent(string type) => null;
        public bool TryGetComponent<T>(out T component) { component = default; return false; }
        public bool TryGetComponent(System.Type type, out Component component) { component = null; return false; }
        public T[] GetComponents<T>() => null;
        public T GetComponentInChildren<T>() => default;
        public T[] GetComponentsInChildren<T>() => null;
        public T GetComponentInParent<T>() => default;
        public T[] GetComponentsInParent<T>() => null;
        public T GetComponentInChildren<T>(bool includeInactive) => default;
        public T[] GetComponentsInChildren<T>(bool includeInactive) => null;
        public void GetComponentsInChildren<T>(System.Collections.Generic.List<T> results) { }
        public void GetComponentsInChildren<T>(bool includeInactive, System.Collections.Generic.List<T> result) { }
        public T GetComponentInParent<T>(bool includeInactive) => default;
        public T[] GetComponentsInParent<T>(bool includeInactive) => null;
        public void GetComponentsInParent<T>(bool includeInactive, System.Collections.Generic.List<T> results) { }

        public bool CompareTag(string tag) => false;

        // Unity's messages by a name, each with what it hands on and whether something has to hear it
        public void SendMessage(string methodName) { }
        public void SendMessage(string methodName, object value) { }
        public void SendMessage(string methodName, SendMessageOptions options) { }
        public void SendMessage(string methodName, object value, SendMessageOptions options) { }
        public void SendMessageUpwards(string methodName) { }
        public void SendMessageUpwards(string methodName, object value) { }
        public void SendMessageUpwards(string methodName, SendMessageOptions options) { }
        public void SendMessageUpwards(string methodName, object value, SendMessageOptions options) { }
        public void BroadcastMessage(string methodName) { }
        public void BroadcastMessage(string methodName, object parameter) { }
        public void BroadcastMessage(string methodName, SendMessageOptions options) { }
        public void BroadcastMessage(string methodName, object parameter, SendMessageOptions options) { }
    }

    public enum SendMessageOptions { RequireReceiver = 0, DontRequireReceiver = 1 }

    public class Behaviour : Component
    {
        public bool enabled { get; set; }
        public bool isActiveAndEnabled => false;
    }

    public class MonoBehaviour : Behaviour
    {
        public void Invoke(string methodName, float time) { }
        public void InvokeRepeating(string methodName, float time, float repeatRate) { }
        public void CancelInvoke() { }
        public void CancelInvoke(string methodName) { }
        public bool IsInvoking(string methodName) => false;
        public bool IsInvoking() => false;

        public Coroutine StartCoroutine(IEnumerator routine) => null;
        public Coroutine StartCoroutine(string methodName) => null;
        public Coroutine StartCoroutine(string methodName, object value) => null;
        public void StopCoroutine(IEnumerator routine) { }
        public void StopCoroutine(string methodName) { }
        public void StopCoroutine(Coroutine routine) { }
        public void StopAllCoroutines() { }

        public static void print(object message) { }
    }

    // What a coroutine yields, as Unity declares them: the lowering reads which one a `yield return` makes
    public class YieldInstruction { }

    public abstract class CustomYieldInstruction : IEnumerator
    {
        public abstract bool keepWaiting { get; }
        public object Current => null;
        public bool MoveNext() => keepWaiting;
        public virtual void Reset() { }
    }

    public sealed class Coroutine : YieldInstruction { }

    public sealed class WaitForSeconds : YieldInstruction
    {
        public WaitForSeconds(float seconds) { }
    }

    public sealed class WaitForFixedUpdate : YieldInstruction { }

    public sealed class WaitForEndOfFrame : YieldInstruction { }

    public sealed class WaitUntil : CustomYieldInstruction
    {
        public WaitUntil(System.Func<bool> predicate) { }
        public override bool keepWaiting => false;
    }

    public sealed class WaitWhile : CustomYieldInstruction
    {
        public WaitWhile(System.Func<bool> predicate) { }
        public override bool keepWaiting => false;
    }

    public class WaitForSecondsRealtime : CustomYieldInstruction
    {
        public WaitForSecondsRealtime(float time) { }
        public override bool keepWaiting => false;
    }

    public sealed class GameObject : Object
    {
        public GameObject() { }
        public GameObject(string name) { }

        public Transform transform => null;
        public SceneManagement.Scene scene => default;
        public string tag { get; set; }
        public int layer { get; set; }
        public bool activeSelf => false;
        public bool activeInHierarchy => false;

        public void SetActive(bool value) => StandIn.Say("GameObject.SetActive(" + StandIn.Text(value) + ")");
        public bool CompareTag(string tag) => false;

        public T GetComponent<T>() => default;
        public bool TryGetComponent<T>(out T component) { component = default; return false; }
        public T[] GetComponents<T>() => null;
        public T GetComponentInChildren<T>() => default;
        public T GetComponentInParent<T>() => default;
        public T GetComponentInChildren<T>(bool includeInactive) => default;
        public T GetComponentInParent<T>(bool includeInactive) => default;
        public T[] GetComponentsInChildren<T>() => null;
        public T[] GetComponentsInChildren<T>(bool includeInactive) => null;
        public T[] GetComponentsInParent<T>() => null;
        public T[] GetComponentsInParent<T>(bool includeInactive) => null;
        public T AddComponent<T>() where T : Component => null;

        // Unity's messages by a name, each with what it hands on and whether something has to hear it
        public void SendMessage(string methodName) { }
        public void SendMessage(string methodName, object value) { }
        public void SendMessage(string methodName, SendMessageOptions options) { }
        public void SendMessage(string methodName, object value, SendMessageOptions options) { }
        public void SendMessageUpwards(string methodName) { }
        public void SendMessageUpwards(string methodName, object value) { }
        public void SendMessageUpwards(string methodName, SendMessageOptions options) { }
        public void SendMessageUpwards(string methodName, object value, SendMessageOptions options) { }
        public void BroadcastMessage(string methodName) { }
        public void BroadcastMessage(string methodName, object parameter) { }
        public void BroadcastMessage(string methodName, SendMessageOptions options) { }
        public void BroadcastMessage(string methodName, object parameter, SendMessageOptions options) { }

        public static GameObject Find(string name) => null;
        public static GameObject FindWithTag(string tag) => null;
        public static GameObject FindGameObjectWithTag(string tag) => null;
        public static GameObject[] FindGameObjectsWithTag(string tag) => null;
    }

    // Every public member of Unity's Transform (its own; Component's and Object's are above).
    public class Transform : Component, IEnumerable
    {
        public Vector3 position { get; set; }
        public Vector3 localPosition { get; set; }
        public Vector3 eulerAngles { get; set; }
        public Vector3 localEulerAngles { get; set; }
        public Vector3 right { get; set; }
        public Vector3 up { get; set; }
        public Vector3 forward { get; set; }
        public Quaternion rotation { get; set; }
        public Quaternion localRotation { get; set; }
        public Vector3 localScale { get; set; }
        public Transform parent { get; set; }
        public Matrix4x4 worldToLocalMatrix => default;
        public Matrix4x4 localToWorldMatrix => default;
        public Transform root => null;
        public int childCount => 0;
        public Vector3 lossyScale => default;
        public bool hasChanged { get; set; }
        public int hierarchyCapacity { get; set; }
        public int hierarchyCount => 0;

        public void SetParent(Transform p) { }
        public void SetParent(Transform parent, bool worldPositionStays) { }
        public void SetPositionAndRotation(Vector3 position, Quaternion rotation) { }
        public void SetLocalPositionAndRotation(Vector3 localPosition, Quaternion localRotation) { }
        public void GetPositionAndRotation(out Vector3 position, out Quaternion rotation) { position = default; rotation = default; }
        public void GetLocalPositionAndRotation(out Vector3 localPosition, out Quaternion localRotation) { localPosition = default; localRotation = default; }

        public void Translate(Vector3 translation, Space relativeTo) { }
        public void Translate(Vector3 translation) { }
        public void Translate(float x, float y, float z, Space relativeTo) { }
        public void Translate(float x, float y, float z) { }
        public void Translate(Vector3 translation, Transform relativeTo) { }
        public void Translate(float x, float y, float z, Transform relativeTo) { }

        public void Rotate(Vector3 eulers, Space relativeTo) { }
        public void Rotate(Vector3 eulers) { }
        public void Rotate(float xAngle, float yAngle, float zAngle, Space relativeTo) { }
        public void Rotate(float xAngle, float yAngle, float zAngle) { }
        public void Rotate(Vector3 axis, float angle, Space relativeTo) { }
        public void Rotate(Vector3 axis, float angle) { }
        public void RotateAround(Vector3 point, Vector3 axis, float angle) { }

        public void LookAt(Transform target, Vector3 worldUp) { }
        public void LookAt(Transform target) { }
        public void LookAt(Vector3 worldPosition, Vector3 worldUp) { }
        public void LookAt(Vector3 worldPosition) { }

        public Vector3 TransformDirection(Vector3 direction) => default;
        public Vector3 TransformDirection(float x, float y, float z) => default;
        public Vector3 InverseTransformDirection(Vector3 direction) => default;
        public Vector3 InverseTransformDirection(float x, float y, float z) => default;
        public Vector3 TransformVector(Vector3 vector) => default;
        public Vector3 TransformVector(float x, float y, float z) => default;
        public Vector3 InverseTransformVector(Vector3 vector) => default;
        public Vector3 InverseTransformVector(float x, float y, float z) => default;
        public Vector3 TransformPoint(Vector3 position) => default;
        public Vector3 TransformPoint(float x, float y, float z) => default;
        public Vector3 InverseTransformPoint(Vector3 position) => default;
        public Vector3 InverseTransformPoint(float x, float y, float z) => default;
        public void TransformDirections(System.Span<Vector3> directions) { }
        public void InverseTransformDirections(System.Span<Vector3> directions) { }
        public void TransformVectors(System.Span<Vector3> vectors) { }
        public void InverseTransformVectors(System.Span<Vector3> vectors) { }
        public void TransformPoints(System.Span<Vector3> positions) { }
        public void InverseTransformPoints(System.Span<Vector3> positions) { }

        public void DetachChildren() { }
        public void SetAsFirstSibling() { }
        public void SetAsLastSibling() { }
        public void SetSiblingIndex(int index) { }
        public int GetSiblingIndex() => 0;
        public Transform Find(string n) => null;
        public bool IsChildOf(Transform parent) => false;
        public Transform GetChild(int index) => null;
        public IEnumerator GetEnumerator() => null;
    }

    // A few of Unity's own objects and services, which the simulation's code is refused: what a game made in Unity
    // holds and calls beside its simulated state. Rigidbody, Collider, RaycastHit and Physics are
    // UnityEngine.Physics.cs's, written from Unity's own.
    public sealed class ParticleSystem : Component
    {
        public void Play() => StandIn.Say("ParticleSystem.Play()");
        public void Stop() => StandIn.Say("ParticleSystem.Stop()");
    }

    // An asset of the game's own data, and a sound: each Unity's object. What Unity's physics hands its messages
    // (Collision, ContactPoint, Collider) is UnityEngine.Physics.cs's, written from Unity's own.
    public class ScriptableObject : Object
    {
        public static T CreateInstance<T>() where T : ScriptableObject => null;
        public static ScriptableObject CreateInstance(System.Type type) => null;
        public static ScriptableObject CreateInstance(string className) => null;
    }

    // What finds an asset by its path while the game runs
    public static class Resources
    {
        public static T Load<T>(string path) where T : Object => null;
        public static Object Load(string path) => null;
        public static Object Load(string path, System.Type type) => null;
        public static T[] LoadAll<T>(string path) where T : Object => null;
        public static Object[] LoadAll(string path) => null;
    }

    // What the package's own components say of themselves to Unity's editor (PurrRigidbody, its joints)
    [System.AttributeUsage(System.AttributeTargets.Class, Inherited = false)]
    public sealed class DisallowMultipleComponent : System.Attribute { }

    [System.AttributeUsage(System.AttributeTargets.Class, AllowMultiple = true)]
    public sealed class RequireComponent : System.Attribute
    {
        public RequireComponent(System.Type requiredComponent) { }
        public RequireComponent(System.Type requiredComponent, System.Type requiredComponent2) { }
        public RequireComponent(System.Type requiredComponent, System.Type requiredComponent2, System.Type requiredComponent3) { }
    }

    [System.AttributeUsage(System.AttributeTargets.Class, Inherited = false)]
    public sealed class AddComponentMenu : System.Attribute
    {
        public AddComponentMenu(string menuName) { }
    }

    // Marks a private field Unity saves, which a simulated identity's state is whether it's marked or not
    [System.AttributeUsage(System.AttributeTargets.Field)]
    public sealed class SerializeField : System.Attribute { }

    // Marks a field Unity saves by the class of the object it holds: an interface's or an abstract class's
    [System.AttributeUsage(System.AttributeTargets.Field)]
    public sealed class SerializeReference : System.Attribute { }
}

// AudioSource, UnityEvent and UnityAction are in UnityEngine.Presentation.cs, with what the shown lines' tests run

namespace UnityEngine.Serialization
{
    // The name a field was saved under before it was renamed
    [System.AttributeUsage(System.AttributeTargets.Field, AllowMultiple = true)]
    public sealed class FormerlySerializedAsAttribute : System.Attribute
    {
        public FormerlySerializedAsAttribute(string oldName) { }
    }
}
