# Expedition · The Drowned Archive

Recover three seals in a flooded library and get one diver to the lift before the team runs out of air. Play solo or in two Unity editors on the same machine. The map is a clickable tactical board. The simulation waits for a decision, so either player can plan a route without using air.

## Make the projects and run the playthrough

From the repository root in PowerShell, with Unity 6, Node, CMake, Ninja, .NET and the framework build prerequisites installed, run

```powershell
$env:PURR_HIDDEN = '1'
$env:PURR_EXTERNAL_DIRS = ''
node unity/Expedition/run.mjs 'C:/Program Files/Unity/Hub/Editor/6000.0.85f2/Editor/Unity.exe' 'D:/src/PurrNet/Assets/PurrNet' --pair
```

Use the directory containing PurrNet's `dev.purrnet.purrnet` package.json (1.26 or newer). The script builds and installs this checkout's Windows purr using the arena demo's build helper. To reuse an installation made from this checkout, add the path to its `bin/purr.exe` after the package directory. Omit `--pair` for one project and just the solo tests.

Each run creates a new temporary directory. The script prints the **Expedition** project path. It copies the demo's assembly definitions for game, menu and tests, project settings, C# options and loopback network adapter, then builds a new scene and simulation from this folder. With `--pair`, **Guest** sits alongside **Expedition**. Both keep their own Library. Logs and NUnit XML sit beside the projects. The runner uses timed, headless batch editors and leaves the projects for inspection. Delete that run's temporary directory when finished. Changes inside a generated project do not update these sources.

## Play

After the runner finishes, open Expedition in that Unity version, open `Assets/Expedition.unity` and press Play. For co-op open Guest in a second editor, load the same scene and press Play. Press **Host** in Expedition, then **Join** in Guest. Interactive play uses loopback port 5000. The automated test selects a free loopback port.

- Amber and Jade are the two colored bars. Your name says "you". Click any mint-outlined neighboring room. A red border means the hunter is there, and a linked room with the hunter can still be entered.
- Horizontal corridors are open. Follow the vertical lines to change floors. Collect Bronze, Silver and Gold by entering their rooms, then reach room 25 with either diver. The lift stays locked until all three seals are in the shared pack.
- Each valid action spends one air. The hunter moves every second action toward whoever acted last. Contact with either active diver costs another six air and sends the hunter to an end of the map. A flare protects both divers immediately and through the next four actions. A tank adds eight air before the action cost. Spend it when air reaches 36 or lower.
- Visit room 5 for two flares and room 21 for a tank. Meet in the same room below the first row to prime the pump for one extra flare and tank. Each reward works once per dive.
- **Leave** returns the guest to a solo game. **Join** returns to the host's current dive. A vacant seat keeps its room and the team keeps its inventory. The next guest can take that seat. There is no account binding or persistence after the host closes the session.
- **Dive again** starts the next layout after a win or loss. The first dive uses seed 7. The sequence wraps from 97 to 1.

## How it works

`Game/Depths.cs` owns the match state on one simulated identity. PlayerJoined and PlayerLeft assign and release seats. The Act and Dive commands use the framework's sender identity. Invalid moves, inactive senders and unavailable abilities spend nothing. Each accepted command advances exactly one action, even when both players send commands in the same tick. Air running out takes priority over extraction.

`Archive` computes two stairs on opposite sides of every floor boundary and one seal on each interior floor. The chart and simulation call the same integer helpers. The hunter follows an available stair toward the target floor, approaching a stair horizontally when needed. This avoids pathfinding allocations and guarantees a connected route. `Menu/Chart.cs` reads the displayed state and sends commands. No Unity drawing or session control runs in simulated code.

The board size, seat handoff, air budget and seed sequence are provisional sample rules. They keep the whole route visible, make disconnects recoverable and give tests repeatable decisions. They introduce no framework API.

## Coverage

- `ArchiveTests` checks every ordered pair of rooms for all 97 seeds. It follows the chase until arrival and checks each edge in both directions. The PlayMode route sends illegal actions, loots a locker twice, uses both abilities, extracts, resets and loses the second dive to air depletion.
- `CooperationTests` runs in two editors. Jade takes Bronze, disconnects, rejoins after Amber moves and continues from the saved room. The divers meet to earn supplies and Jade extracts. The editors use files only to coordinate when to proceed. Movement, inventory and extraction come from the networked simulation.
- The tests call the same commands as the buttons. They do not verify pixels, pointer hit testing, remote internet play or a standalone player build.
