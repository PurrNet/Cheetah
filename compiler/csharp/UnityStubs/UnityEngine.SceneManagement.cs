// Unity's scene manager, as far as the lowering's tests name it, written by hand from Unity's documented names: what
// the simulation's code makes of it (Lowering/Lowerer.Identity.Scenes.cs). Nothing here loads a scene.

namespace UnityEngine
{
    public class AsyncOperation
    {
        public bool isDone => true;
        public float progress => 1f;
        public bool allowSceneActivation { get; set; }
        public int priority { get; set; }
        public event System.Action<AsyncOperation> completed;
        void Raise() => completed?.Invoke(this);
    }
}

namespace UnityEngine.SceneManagement
{
    public enum LoadSceneMode { Single = 0, Additive = 1 }

    public struct Scene
    {
        public int buildIndex => 0;
        public string name => "";
        public string path => "";
        public bool isLoaded => false;
        public int handle => 0;
        public int rootCount => 0;
        public bool IsValid() => false;
        public GameObject[] GetRootGameObjects() => null;
        public static bool operator ==(Scene a, Scene b) => a.handle == b.handle;
        public static bool operator !=(Scene a, Scene b) => a.handle != b.handle;
        public override bool Equals(object other) => other is Scene scene && scene.handle == handle;
        public override int GetHashCode() => handle;
    }

    public static class SceneManager
    {
        public static int sceneCount => 1;
        public static int loadedSceneCount => 1;
        public static int sceneCountInBuildSettings => 1;
        public static event Events.UnityAction<Scene, LoadSceneMode> sceneLoaded;
        public static event Events.UnityAction<Scene> sceneUnloaded;

        public static Scene GetActiveScene() => default;
        public static bool SetActiveScene(Scene scene) => true;
        public static Scene GetSceneAt(int index) => default;
        public static Scene GetSceneByName(string name) => default;
        public static Scene GetSceneByPath(string scenePath) => default;
        public static Scene GetSceneByBuildIndex(int buildIndex) => default;
        public static void MoveGameObjectToScene(GameObject go, Scene scene) { }
        public static Scene CreateScene(string name) => default;

        public static void LoadScene(string sceneName) { }
        public static void LoadScene(int sceneBuildIndex) { }
        public static void LoadScene(string sceneName, LoadSceneMode mode) { }
        public static void LoadScene(int sceneBuildIndex, LoadSceneMode mode) { }
        public static AsyncOperation LoadSceneAsync(string sceneName) => new AsyncOperation();
        public static AsyncOperation LoadSceneAsync(int sceneBuildIndex) => new AsyncOperation();
        public static AsyncOperation LoadSceneAsync(string sceneName, LoadSceneMode mode) => new AsyncOperation();
        public static AsyncOperation LoadSceneAsync(int sceneBuildIndex, LoadSceneMode mode) => new AsyncOperation();
        public static AsyncOperation UnloadSceneAsync(string sceneName) => new AsyncOperation();
        public static AsyncOperation UnloadSceneAsync(int sceneBuildIndex) => new AsyncOperation();
        public static AsyncOperation UnloadSceneAsync(Scene scene) => new AsyncOperation();

        // Unity's compiler says nothing of an event no code of its own raises
        static void Raise()
        {
            sceneLoaded?.Invoke(default, LoadSceneMode.Single);
            sceneUnloaded?.Invoke(default);
        }
    }
}
