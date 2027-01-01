// Stand-ins for what a Unity game shows itself with, beside UnityEngine.Objects.cs: an Animator, an AudioSource,
// renderers, a Light, a Camera, uGUI's Image, Text and Slider, a UnityEvent, PlayerPrefs. A simulated identity's line
// that reaches one of these is a shown line, which the lowering takes out
// of the simulation and writes as plain C#.
//
// Unlike the other stand-ins, these are run: the shown lines' harness (`purr-cs --tests`, a folder with a
// `<name>.harness.expected`) compiles a test's plain half, loads it, and stands where Unity's runner will. Each
// member here says what it was asked through `StandIn.Said`, which is what the harness compares.

using System;
using System.Globalization;

namespace UnityEngine
{
    // What the stand-ins were asked, in order, for whoever listens: the harness. No part of Unity.
    public static class StandIn
    {
        public static Action<string> Said;

        public static void Say(string what) => Said?.Invoke(what);

        public static string Text(float value) => value.ToString("R", CultureInfo.InvariantCulture);
        public static string Text(bool value) => value ? "true" : "false";
        public static string Text(Vector2 value) => "(" + Text(value.x) + ", " + Text(value.y) + ")";
        public static string Text(Vector3 value) => "(" + Text(value.x) + ", " + Text(value.y) + ", " + Text(value.z) + ")";
        public static string Text(Quaternion value) => "(" + Text(value.x) + ", " + Text(value.y) + ", " + Text(value.z) + ", " + Text(value.w) + ")";
        public static string Text(Color value) => "(" + Text(value.r) + ", " + Text(value.g) + ", " + Text(value.b) + ", " + Text(value.a) + ")";
        public static string Text(object value) => ReferenceEquals(value, null) ? "null" : value.GetType().Name;
    }

    public class Animator : Behaviour
    {
        float rate = 1;

        // Unity's: the CRC-32 of the name's UTF-8 bytes (PurrAnimator's names and its controllers' are hashed so)
        public static int StringToHash(string name)
        {
            uint crc = 0xFFFFFFFFu;
            foreach (var b in System.Text.Encoding.UTF8.GetBytes(name ?? ""))
            {
                crc ^= b;
                for (var k = 0; k < 8; k++) crc = (crc & 1) != 0 ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
            }
            return unchecked((int)~crc);
        }

        public float speed { get => rate; set { rate = value; StandIn.Say("Animator.speed = " + StandIn.Text(value)); } }

        public void SetTrigger(string name) => StandIn.Say("Animator.SetTrigger(" + name + ")");
        public void ResetTrigger(string name) => StandIn.Say("Animator.ResetTrigger(" + name + ")");
        public void SetBool(string name, bool value) => StandIn.Say("Animator.SetBool(" + name + ", " + StandIn.Text(value) + ")");
        public void SetFloat(string name, float value) => StandIn.Say("Animator.SetFloat(" + name + ", " + StandIn.Text(value) + ")");
        public void SetInteger(string name, int value) => StandIn.Say("Animator.SetInteger(" + name + ", " + value.ToString(CultureInfo.InvariantCulture) + ")");
        public void Play(string state) => StandIn.Say("Animator.Play(" + state + ")");
        public void CrossFade(string state, float duration) => StandIn.Say("Animator.CrossFade(" + state + ", " + StandIn.Text(duration) + ")");
        public bool GetBool(string name) => false;
        public float GetFloat(string name) => 0;
        public int GetInteger(string name) => 0;
    }

    public class AudioSource : Behaviour
    {
        float loudness = 1, tone = 1;

        public AudioClip clip { get; set; }
        public bool isPlaying => false;
        public bool loop { get; set; }
        public float volume { get => loudness; set { loudness = value; StandIn.Say("AudioSource.volume = " + StandIn.Text(value)); } }
        public float pitch { get => tone; set { tone = value; StandIn.Say("AudioSource.pitch = " + StandIn.Text(value)); } }

        public void Play() => StandIn.Say("AudioSource.Play()");
        public void Stop() => StandIn.Say("AudioSource.Stop()");
        public void Pause() => StandIn.Say("AudioSource.Pause()");
        public void PlayOneShot(AudioClip clip) => StandIn.Say("AudioSource.PlayOneShot(" + StandIn.Text(clip) + ")");
        public void PlayOneShot(AudioClip clip, float volumeScale) => StandIn.Say("AudioSource.PlayOneShot(" + StandIn.Text(clip) + ", " + StandIn.Text(volumeScale) + ")");

        public static void PlayClipAtPoint(AudioClip clip, Vector3 position) => StandIn.Say("AudioSource.PlayClipAtPoint(" + StandIn.Text(clip) + ", " + StandIn.Text(position) + ")");
        public static void PlayClipAtPoint(AudioClip clip, Vector3 position, float volume) =>
            StandIn.Say("AudioSource.PlayClipAtPoint(" + StandIn.Text(clip) + ", " + StandIn.Text(position) + ", " + StandIn.Text(volume) + ")");
    }

    public class Sprite : Object { }

    public struct Bounds
    {
        public Bounds(Vector3 center, Vector3 size) { this.center = center; extents = size * 0.5f; }

        public Vector3 center { get; set; }
        public Vector3 extents { get; set; }
        public Vector3 size { get => extents * 2f; set => extents = value * 0.5f; }
        public Vector3 min => center - extents;
        public Vector3 max => center + extents;
    }

    public class Renderer : Component
    {
        bool shown = true;

        public bool enabled { get => shown; set { shown = value; StandIn.Say(GetType().Name + ".enabled = " + StandIn.Text(value)); } }
        public Material material { get; set; }
        public Material sharedMaterial { get; set; }
        public Bounds localBounds { get; set; }
    }

    public class MeshRenderer : Renderer { }

    public class SpriteRenderer : Renderer
    {
        Color tint = Color.white;
        bool mirrored;

        public Sprite sprite { get; set; }
        public Color color { get => tint; set { tint = value; StandIn.Say("SpriteRenderer.color = " + StandIn.Text(value)); } }
        public bool flipX { get => mirrored; set { mirrored = value; StandIn.Say("SpriteRenderer.flipX = " + StandIn.Text(value)); } }
    }

    public class TrailRenderer : Renderer
    {
        public bool emitting { get; set; }
        public void Clear() => StandIn.Say("TrailRenderer.Clear()");
    }

    public class Light : Behaviour
    {
        float bright = 1;
        Color tint = Color.white;

        public float intensity { get => bright; set { bright = value; StandIn.Say("Light.intensity = " + StandIn.Text(value)); } }
        public Color color { get => tint; set { tint = value; StandIn.Say("Light.color = " + StandIn.Text(value)); } }
        public float range { get; set; }
    }

    public class Camera : Behaviour
    {
        float angle = 60;

        public static Camera main => null;
        public float fieldOfView { get => angle; set { angle = value; StandIn.Say("Camera.fieldOfView = " + StandIn.Text(value)); } }
        public float orthographicSize { get; set; }
        public bool orthographic { get; set; }
        public float nearClipPlane { get; set; }
        public float farClipPlane { get; set; }
        public int pixelWidth => 1920;
        public int pixelHeight => 1080;
        public float aspect => 16f / 9f;
        // A place on the player's screen asked of the camera: what the simulation's code reads from the player's input
        // (Lowering/Lowerer.Identity.Screen.cs)
        public Vector3 ScreenToWorldPoint(Vector3 position) => position;
        public Vector3 ScreenToViewportPoint(Vector3 position) => position;
        public Vector3 ViewportToWorldPoint(Vector3 position) => position;
        public Vector3 ViewportToScreenPoint(Vector3 position) => position;
        public Vector3 WorldToScreenPoint(Vector3 position) => position;
        public Vector3 WorldToViewportPoint(Vector3 position) => position;
        public Ray ScreenPointToRay(Vector3 position) => new Ray(position, Vector3.forward);
        public Ray ViewportPointToRay(Vector3 position) => new Ray(position, Vector3.forward);
    }

    public static class PlayerPrefs
    {
        public static void SetInt(string key, int value) => StandIn.Say("PlayerPrefs.SetInt(" + key + ", " + value.ToString(CultureInfo.InvariantCulture) + ")");
        public static void SetFloat(string key, float value) => StandIn.Say("PlayerPrefs.SetFloat(" + key + ", " + StandIn.Text(value) + ")");
        public static void SetString(string key, string value) => StandIn.Say("PlayerPrefs.SetString(" + key + ", " + value + ")");
        public static int GetInt(string key) => 0;
        public static int GetInt(string key, int defaultValue) => defaultValue;
        public static float GetFloat(string key) => 0;
        public static string GetString(string key) => "";
        public static string GetString(string key, string defaultValue) => defaultValue;
        public static bool HasKey(string key) => false;
        public static void Save() => StandIn.Say("PlayerPrefs.Save()");
    }

    public enum CursorLockMode { None, Locked, Confined }

    public static class Cursor
    {
        public static bool visible { get; set; }
        public static CursorLockMode lockState { get; set; }
    }
}

namespace UnityEngine.Events
{
    public delegate void UnityAction();
    public delegate void UnityAction<T0>(T0 arg0);
    public delegate void UnityAction<T0, T1>(T0 arg0, T1 arg1);

    public enum UnityEventCallState { Off = 0, EditorAndRuntime = 1, RuntimeOnly = 2 }

    // The calls the Inspector wires (Unity's persistent calls): a stand-in's event has none
    public abstract class UnityEventBase
    {
        public int GetPersistentEventCount() => 0;
        public UnityEngine.Object GetPersistentTarget(int index) => null;
        public string GetPersistentMethodName(int index) => null;
        public UnityEventCallState GetPersistentListenerState(int index) => UnityEventCallState.Off;
        public void SetPersistentListenerState(int index, UnityEventCallState state) { }
    }

    public class UnityEvent : UnityEventBase
    {
        UnityAction calls;

        public void AddListener(UnityAction call) => calls += call;
        public void RemoveListener(UnityAction call) => calls -= call;
        public void RemoveAllListeners() => calls = null;

        public void Invoke()
        {
            StandIn.Say("UnityEvent.Invoke()");
            calls?.Invoke();
        }
    }

    public class UnityEvent<T0> : UnityEventBase
    {
        UnityAction<T0> calls;

        public void AddListener(UnityAction<T0> call) => calls += call;
        public void RemoveListener(UnityAction<T0> call) => calls -= call;
        public void RemoveAllListeners() => calls = null;

        public void Invoke(T0 arg0)
        {
            StandIn.Say("UnityEvent.Invoke(" + Convert.ToString(arg0, CultureInfo.InvariantCulture) + ")");
            calls?.Invoke(arg0);
        }
    }

    public class UnityEvent<T0, T1> : UnityEventBase
    {
        UnityAction<T0, T1> calls;

        public void AddListener(UnityAction<T0, T1> call) => calls += call;
        public void RemoveListener(UnityAction<T0, T1> call) => calls -= call;
        public void RemoveAllListeners() => calls = null;

        public void Invoke(T0 arg0, T1 arg1)
        {
            StandIn.Say("UnityEvent.Invoke(" + Convert.ToString(arg0, CultureInfo.InvariantCulture) + ", " + Convert.ToString(arg1, CultureInfo.InvariantCulture) + ")");
            calls?.Invoke(arg0, arg1);
        }
    }
}

namespace UnityEngine.UI
{
    public class Graphic : MonoBehaviour
    {
        Color tint = Color.white;

        public Color color { get => tint; set { tint = value; StandIn.Say(GetType().Name + ".color = " + StandIn.Text(value)); } }
    }

    public class Image : Graphic
    {
        float fill = 1;

        public Sprite sprite { get; set; }
        public float fillAmount { get => fill; set { fill = value; StandIn.Say("Image.fillAmount = " + StandIn.Text(value)); } }
    }

    public class Text : Graphic
    {
        string said = "";

        public string text { get => said; set { said = value; StandIn.Say("Text.text = " + value); } }
    }

    public class InputField : MonoBehaviour
    {
        public string text { get; set; } = "";
        public bool interactable { get; set; }
        public bool isFocused => false;
    }

    public class Slider : MonoBehaviour
    {
        float at;

        public float minValue { get; set; }
        public float maxValue { get; set; } = 1;
        public float value { get => at; set { at = value; StandIn.Say("Slider.value = " + StandIn.Text(value)); } }
    }

    public class Button : MonoBehaviour
    {
        public bool interactable { get; set; }
        public UnityEngine.Events.UnityEvent onClick { get; } = new UnityEngine.Events.UnityEvent();
    }
}
