// C# as Unity has it: hosts/csharp/adapter.mjs tells how its cases are written and what it needs.
//
//   node tests/same_answers/run.mjs --host csharp --purr <installed purr> --work <folder> [--purr-cs <purr-cs.dll>] [--dotnet <dotnet>]
import { csharp } from "./csharp/adapter.mjs";

export default options => csharp(options, { engine: "unity", print: "UnityEngine.Debug.Log" });
