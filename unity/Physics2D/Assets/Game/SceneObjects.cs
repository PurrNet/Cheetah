using UnityEngine;

// Unity's search of the loaded objects, in no order, by the call the editor has: Unity 6000.5 has one with no sort
// mode and says the one with it is obsolete, and the editors before it have that one alone. For plain scripts: a
// simulated class's own search is the simulation's, whichever way it is written.
public static class SceneObjects
{
    public static T[] All<T>(bool inactive = false) where T : Object
    {
        var which = inactive ? FindObjectsInactive.Include : FindObjectsInactive.Exclude;
#if UNITY_6000_5_OR_NEWER
        return Object.FindObjectsByType<T>(which);
#else
        return Object.FindObjectsByType<T>(which, FindObjectsSortMode.None);
#endif
    }
}
