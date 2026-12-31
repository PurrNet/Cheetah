// C# as Godot has it: the cases and the programs of hosts/csharp.mjs, lowered with purr-cs's --host godot.
//
//   node tests/same_answers/run.mjs --host godot-csharp --purr <installed purr> --work <folder> [--purr-cs <purr-cs.dll>] [--dotnet <dotnet>]
import { csharp } from "./csharp/adapter.mjs";
import table, { NODES, loads, prefabs } from "./godot-csharp/made.mjs";

export default options => csharp(options, { engine: "godot", print: "Godot.GD.Print", nodes: { NODES, loads, prefabs, table } });
