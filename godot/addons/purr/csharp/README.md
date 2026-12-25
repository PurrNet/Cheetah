# PurrNet Cheetah for Godot 4 .NET (C#)

Write deterministic, server-authoritative, predicted, and rollback-capable multiplayer games in Godot 4 .NET (C#) using the shared `addons/purr` GDExtension and `PurrRunner` autoload.

## Documentation

Using GDScript? See [GDScript setup](../docs/getting-started.md) and [GDScript tests](../docs/testing.md).

[The guides](docs/index.md): every page, each in Godot C#. Start with [Your first game](docs/getting-started.md)
(install, the `.csproj` line, two scripts, press Play, and play with someone); then [Simulated scripts](docs/scripts.md),
[Spawning, owners and finding objects](docs/spawning.md), [Input](docs/input.md), [Commands and ownership](docs/commands.md), [Events](docs/events.md),
[What only this machine shows](docs/views.md), [Random numbers](docs/random.md), [Who may join](docs/who-joins.md) and
[Testing](docs/testing.md).

Your simulated C# is lowered by `purr-cs`, which comes with `purr` (the addon fetches both, and runs `purr-cs.dll` with
your .NET SDK's `dotnet`). A game's simulation is in one language: simulated C# beside simulated GDScript is refused,
naming both; plain scripts of either language mix freely with it.

## `.csproj` setup

Import `PurrNet.Cheetah.Godot.props` in your Godot `.csproj`:

```xml
<Project Sdk="Godot.NET.Sdk/4.7.2">
  <PropertyGroup>
    <TargetFramework>net8.0</TargetFramework>
    <EnableDynamicLoading>true</EnableDynamicLoading>
    <GodotSharpVersion>4.7.2</GodotSharpVersion>
  </PropertyGroup>
  <Import Project="addons/purr/csharp/PurrNet.Cheetah.Godot.props" />
</Project>
```

Use .NET SDK 8.0.400 or newer. A `[Command]` you call from ordinary code must be `public` or `internal`, as must its class, or the build fails with `PGC0008`.

The `.props` file enables generic attributes (`LangVersion=preview`), excludes `addons/purr/csharp/Api/**/*.cs` from double-compilation, references `PurrNet.Cheetah.Godot.Api.csproj`, and attaches the Roslyn analyzer (`PurrNet.Cheetah.CSharp.Analyzer.dll`).
