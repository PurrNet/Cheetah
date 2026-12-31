// Finds the first error or warning in what Godot said that isn't one of Godot's own, which its .NET editor says at times
// whatever the project does (run.cmake leaves out the same two)
const godots = [
    "Unable to start the timer because it's not inside the scene tree", // GodotTools.HotReloadAssemblyWatcher, 4.7.2
    'Condition "!EditorSettings::get_singleton() || ', // _EDITOR_GET, as 4.5.2 ends an import: only Godot's C++ calls it
];

/** That line, or undefined. `lets(line)`: whether the test lets this one be. */
export const saidWrong = (out, lets = () => false) => out.split(/\r?\n/).find((line) => /(ERROR|WARNING): /.test(line)
    && !godots.some((own) => line.includes(own)) && !lets(line));
