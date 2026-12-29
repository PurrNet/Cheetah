#include "help.h"
#include "say.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

enum {
    RUN = 1u << 0, BUILD = 1u << 1, SCHEDULE = 1u << 2, ADD = 1u << 3,
    UPDATE = 1u << 4, EJECT = 1u << 5, FETCH = 1u << 6, VERSION = 1u << 7,
    HELP = 1u << 8, CC = 1u << 9, UNITY = 1u << 10, GRAPH = 1u << 11, PORT = 1u << 12, WEB = 1u << 13, RUNTIME = 1u << 14,
    REPLAY = 1u << 15, REGISTER = 1u << 16, SERVER_CHECK = 1u << 17, BAKE = 1u << 18,
    COMPILE = RUN | BUILD | SCHEDULE | UNITY | WEB,
    ALL = (1u << 16) - 1,
    FOLDERS = COMPILE | FETCH | REPLAY
};

typedef struct command_help {
    const char *name, *usage, *summary, *details;
    unsigned mask;
} command_help;

static const command_help commands[] = {
    {"run", "run [folder] [options]", "Build and run a game with no window",
     "Builds the game in folder (default: here) and runs it. A native run has no\n"
     "window and ignores this machine's input devices. Input comes from --script\n"
     "or stdin. It plays once, in fixed 1/60-second frames, and returns the\n"
     "game's exit code. Use --frames, a script's quit or --interactive to end it.\n"
     "--web serves the game's page instead and reloads it as files change,\n"
     "opening a browser unless PURR_HIDDEN is set. --server runs a dedicated\n"
     "server.\n\n"
     "Examples: purr run --frames 300\n"
     "          purr run --web", RUN},
    {"build", "build [folder] [options]", "Build a game for distribution",
     "Builds into <folder>/build by default; -o selects the output path. Includes\n"
     ".purr, .purrgraph and .tprefab files, C/C++, libraries, and the packages\n"
     "listed in purr.packages. Work files are cached in .purr.\n\n"
     "Example: purr build --distribution --web", BUILD},
    {"unity", "unity [folder] -o <path> [options]", "Build a game for another engine to run",
     "The build for Unity, Godot, Unreal and an engine of your own (purr/embed.h).\n"
     "Builds into the given path (Unity's is Library/Purr) the host the engine loads\n"
     "and the game's library, under a new name each time, which a running game\n"
     "swaps in. A build with nothing changed since the last writes nothing. The\n"
     "game is all of Assets, and C is only built from packages.\n\n"
     "In your own engine, build what you ship with --release and --project. That\n"
     "registers it with your PurrNet project and sends the file its matches are\n"
     "checked with, as the engines' own packages do.\n\n"
     "Examples: purr unity Assets -o Library/Purr --assets Assets\n"
     "          purr unity game -o build --release --project pk_pub_...", UNITY},
    {"web", "web [folder] -o <path> [options]", "Build a game for your own web page (Three.js)",
     "Builds the files @purrnet/cheetah loads into the path: game.wasm, its\n"
     "pack, purr.js, and game.js with game.d.ts, the typed module your page\n"
     "imports. Builds once; run it again after changing the game's files.\n\n"
     "Without @purrnet/vite, build what you publish with --release and --project,\n"
     "which registers it with your PurrNet project and sends the file its matches\n"
     "are checked with.\n\n"
     "Examples: purr web game -o src/game\n"
     "          purr web game -o src/game --release --project pk_pub_...", WEB},
    {"replay", "replay [folder] --simulation <id> -o <file>", "Make the file a Consensus match is watched with",
     "Builds the match alone, with no views, as one WebAssembly file, which\n"
     "purrnet.dev plays the game's Consensus matches again with. One file does for\n"
     "every engine and system. Unity, Godot, Unreal and Vite run this and upload\n"
     "the file when they build a game with a PurrNet project (purr register).\n\n"
     "Name the folder, --assets, --project-packages, --define and --dev as in the\n"
     "game's build. It writes nothing if they don't make the same simulation.\n\n"
     "With --source, also writes what the file is made of. Given that .prs file in\n"
     "place of a folder, it builds the replay file again with this purr, or with\n"
     "--unpack writes the game as a folder.\n\n"
     "Examples: purr replay game --simulation <id> -o replay.prw --source game.prs\n"
     "          purr replay game.prs -o newer.prw\n"
     "          purr replay game.prs --unpack game", REPLAY},
    {"register", "register <built folder | build ID> --project <key> [options]", "Register a build for Consensus rooms",
     "Tells purrnet.dev about a build, so Consensus rooms of its PurrNet project\n"
     "run it. Unity, Godot, Unreal and Vite run this when they build or play a\n"
     "game. The folder is the -o of purr unity --release or purr web, which says\n"
     "which build it is; a build ID needs --players. A folder needs --replay,\n"
     "which sends the file the build's matches are checked and watched with (purr\n"
     "replay), or --no-replay. purr unity and purr web do all of it with --project.\n\n"
     "Set PURR_CONSENSUS_PUBLISHER_TOKEN to the project's publisher token, or\n"
     "give a sign-in on the input with --token-stdin. Neither is ever printed.\n\n"
     "Prints nothing and exits with 0 once it's registered. Otherwise it exits\n"
     "with 1 and prints one line, `<word>: <what to do>`. The words are sign-in,\n"
     "publisher, access, project, players, limit, wait, offline, answer, address,\n"
     "build, and replay, where only the file for watching is missing. With\n"
     "--messages json the line is an error whose `code` is the word.\n\n"
     "Example: purr register build --project pk_pub_... --platform linux --replay .", REGISTER},
    {"port", "port [--write] [--json] <script or folder>... | --apply <file>", "Make a Unity project's scripts simulated",
     "Converts the named MonoBehaviours, or those in a named folder, to simulated\n"
     "classes: SimulatedIdentity instead of MonoBehaviour, [Simulate] and [On<T>]\n"
     "on Unity's messages, partial where lines only show things, and [Command] on\n"
     "button methods that change the match. Commands are listed separately\n"
     "because they change who runs the method.\n\n"
     "By default it writes nothing: it prints each file's diff, the reasons, and\n"
     "what is left for you. --write writes it, skipping files that changed since\n"
     "they were read. --json prints everything as JSON, and --apply writes a\n"
     "saved result.\n\n"
     "Scripts are compiled the way Unity last compiled the project (Library/Bee\n"
     "or Library/MSBuild), with the project's package and Unity's .NET.\n\n"
     "Exit codes: 0 nothing to do, 1 failed or a file not written, 2 usage,\n"
     "3 ported, 4 ported with work left for you.\n\n"
     "Examples: purr port Assets/Scripts/Player.cs\n"
     "          purr port --write Assets/Scripts", PORT},
    {"schedule", "schedule [folder] [options]", "Explain system order and dependencies",
     "Checks the game and shows which systems can run at the same time, and why\n"
     "the others wait. Doesn't build the game. Use --define and --release to\n"
     "inspect a conditional build.", SCHEDULE},
    {"add", "add <source>", "Add a built-in, local or git package",
     "Adds a package and its dependencies to purr.packages in the current game.\n"
     "Use a name for a built-in package (box2d), a path for a local one\n"
     "(../shared), and github.com/owner/repo or a URL for git. @branch follows a\n"
     "branch, @v1 follows the newest v1.x.y tag, and //folder selects a\n"
     "repository subfolder. Git packages are pinned to a commit.\n\n"
     "Examples: purr add box2d\n"
     "          purr add github.com/owner/repo@main", ADD},
    {"update", "update [package ...]", "Update packages from git",
     "Moves the named git packages to the newest commit of the branch or version\n"
     "they follow, and updates purr.packages in the current game. Without names,\n"
     "updates all git packages. Built-in and local packages don't change.", UPDATE},
    {"eject", "eject <package>", "Copy a package into the game to edit it",
     "Copies a listed package to packages/<name> in the current game and points\n"
     "its purr.packages line there. It stays a package, with the same namespace\n"
     "and dependencies. Fails if the destination exists.\n\n"
     "Example: purr eject box2d", EJECT},
    {"graph", "graph <file.purr>... [--replace] | --text <file.purrgraph>...", "Turn Purr files into graphs, and back",
     "Writes each .purr file as <file>.purrgraph beside it, for visual scripting\n"
     "(Unity's graph editor). Graphs are Purr source: a game builds them with its\n"
     ".purr files, and each can use what the other declares. --replace deletes\n"
     "the .purr file once its graph is written. Without it, remove one of the two\n"
     "yourself. -o <path> sets the output path for one file. --text prints a\n"
     "graph as Purr, and --schema prints the node kinds for graph editors.\n\n"
     "Examples: purr graph enemy.purr --replace\n"
     "          purr graph --text enemy.purrgraph", GRAPH},
    {"bake", "bake <file.purrbake>...", "Print the Purr that authored content stands for",
     "An engine's editor writes what a game's artists made (an animator's\n"
     "controllers and clips) as .purrbake files beside its .purr files, and every\n"
     "build reads them. This prints the declarations a file adds to the game, or\n"
     "what's wrong in it.\n\n"
     "Example: purr bake animators.purrbake", BAKE},
    {"fetch", "fetch [folder]", "Download missing git packages",
     "Downloads the game's missing git packages at their pinned commits. Builds\n"
     "nothing and doesn't move the pins; use purr update for that.", FETCH},
    {"runtime", "runtime <dotnet | godot | node> <version>", "Fetch a runtime's Linux build, for a server's check",
     "Downloads the official Linux x86_64 build of that version once, checks its\n"
     "hash and prints its folder. Engine builds use it to run a game's join check\n"
     "on a Linux server built from another system.\n\n"
     "To use your own copies, set PURR_RUNTIMES to a file:/// folder or a web\n"
     "address that has the archives and a SUMS file with their hashes.\n\n"
     "Example: purr runtime node 24.22.1", RUNTIME},
    {"server-check", "server-check <server> [--with <program>]", "Try a server's check of who joins",
     "Starts the program that <server>.authenticator names, as the server does,\n"
     "and waits until it says it can check a player. Exits with 0 then, and with 1\n"
     "after printing what's wrong. Engine builds run this once they've put the\n"
     "game's authenticator beside a server.\n\n"
     "--with starts this machine's own program in place of the one named, for a\n"
     "server of another system.\n\n"
     "Example: purr server-check build/mygame-server", SERVER_CHECK},
    {"version", "version", "Show version, installation and compilers",
     "Shows Purr's version, its installation folder, and the built-in or external\n"
     "compilers it found.\n\n"
     "purr --for <version> exits with 0 where this purr is that version, or a\n"
     "development build of it, and with 1 where it isn't.", VERSION},
    {"help", "help [command | argument] [argument]", "Show command or argument details",
     "Without a topic, lists the commands. Name a command for its usage and\n"
     "options, or an argument for its meaning and defaults. Put a command before\n"
     "an argument to limit help to that command.\n\n"
     "Examples: purr help run\n"
     "          purr help --frames\n"
     "          purr help build --report\n"
     "          purr run --help", HELP},
#ifdef PURR_EMBEDDED_CLANG
    {"cc", "cc <options>", "Use the built-in Clang C compiler",
     "Runs Clang for C you build yourself, such as prebuilt libraries.\n"
     "Use purr cc --help for Clang's own options.", CC},
#endif
};

typedef struct argument_help {
    const char *name, *usage, *summary, *details;
    unsigned mask;
} argument_help;

// Shared entries are also used in each command's option list.
static const argument_help arguments[] = {
    {"folder", "[folder]", "Game folder (default: current directory)",
     "Includes .purr and .tprefab files in this folder and its subfolders, plus\n"
     "C/C++ files, libraries and packages from purr.packages. Nested folders\n"
     "with their own purr.packages are separate games or packages.", FOLDERS},
    {"source", "<source>", "Built-in name, local path or git source",
     "Examples: box2d, ../shared, github.com/owner/repo@main.\n"
     "Git sources accept @branch, @v1 and //subfolder; see purr help add.", ADD},
    {"package", "<package>", "Name of a package listed by this game",
     "Use the package's source name as listed in purr.packages.\n"
     "update accepts several names, or none for every git package; eject takes one.", UPDATE | EJECT},
    {"--release", "--release", "Optimize game code for testing and profiling",
     "Optimizes the game's code, which debug builds don't. Keeps debug symbols,\n"
     "readable diagnostics and assertions, and leaves DEBUG undefined. Standalone\n"
     "builds drop unused code and data, and Purr-only games drop unreferenced\n"
     "assets. Use --distribution for builds you ship.", COMPILE},
    {"--dev", "--dev", "Include the game's dev declarations",
     "Includes what the game marks 'dev', such as tools, cheats, dev scenes and\n"
     "dev views. purr run does this by default unless you pass --distribution or\n"
     "--no-dev. purr build needs --dev. Code without 'dev' can't use dev\n"
     "declarations in any build. purr schedule shows a dev build, except for a\n"
     "Unity project (--assets), where it needs --dev too.", RUN | BUILD | SCHEDULE | REPLAY | REGISTER},
    {"--no-dev", "--no-dev", "Leave the game's dev declarations out of a run",
     "purr run includes them by default. This runs the game as purr build would\n"
     "build it.", RUN},
    {"--distribution", "--distribution", "Build an optimized game for distribution",
     "Implies --release. Standalone builds also strip debug symbols and readable\n"
     "diagnostic names, and keep a private game.names map in the build cache.\n"
     "Watched and embedded builds keep the metadata they need.", COMPILE},
    {"-O0", "-O0", "Disable optimization of game and engine sources",
     "Overrides the mode default; see purr help -O3.", COMPILE},
    {"-O1", "-O1", "Use optimization level 1",
     "Overrides the mode default; see purr help -O3.", COMPILE},
    {"-O2", "-O2", "Use optimization level 2",
     "Overrides the mode default; see purr help -O3.", COMPILE},
    {"-O3", "-O3", "Use optimization level 3",
     "Choose one of -O0, -O1, -O2 or -O3 for engine, game and package C/C++.\n"
     "Doesn't rebuild prebuilt libraries or change DEBUG, assertions, symbols or\n"
     "what a release strips. Deterministic math stays enabled; no fast-math or\n"
     "FMA. Defaults: debug game code -O0, the game's generated setup code -O2,\n"
     "engine and package C -O3; release and distribution all -O3. Each explicit\n"
     "level has its own cache.\n\n"
     "Example: purr run --release -O2 --frames 600", COMPILE},
    {"--web", "--web", "Build a web page",
     "Uses Clang's WebAssembly target.\n\n"
     "build makes a folder to put online, .build/web: index.html, index.wasm and\n"
     "index.pack. The page shows download progress and caches the game.\n"
     "--single-file makes one HTML file instead. A game's shell.html replaces the\n"
     "page around the game, and its icon.png shows while it loads.\n\n"
     "run serves the page and opens a browser unless --no-open or PURR_HIDDEN is\n"
     "set.\n\n"
     "unity --web builds purr-game.js once, for a Unity WebGL player's page.\n\n"
     "Choose one target: native (default), --web or --linux; unity also takes\n"
     "--android and --ios.", RUN | BUILD | UNITY},
    {"--linux", "--linux", "Build for Linux, from any system",
     "Builds the game, or its dedicated server with --server, for x86-64 Linux\n"
     "with glibc 2.31 or newer (Ubuntu 20.04, Debian 11). Nothing else to\n"
     "install. If you copy the program from Windows, run chmod +x on it.\n\n"
     "unity --linux builds a Linux player's game once.\n\n"
     "Example: purr build --server --release --linux -o server/game", BUILD | UNITY},
    {"--single-file", "--single-file", "Build one self-contained web page",
     "With build --web, puts the program and its assets in one page at\n"
     ".build/<name>.html, which opens straight from disk. The default separate\n"
     "files load faster, show download progress and are cached between visits,\n"
     "but need a web server.", BUILD},
    {"--android", "--android", "Build a Unity Android player's game",
     "With unity: builds the game's library once for each Android CPU type, into\n"
     "<-o>/android/<abi>. Uses Google's NDK, which purr finds on this machine or\n"
     "asks to download.", UNITY},
    {"--ios", "--ios", "Write the sources of a Unity iOS player's game",
     "With unity: writes the game's generated C, its packages' C and the engine's\n"
     "sources once to <-o>/ios/Purr, with each file's compiler flags in\n"
     "sources.txt. The game's pack goes to <-o>/ios/pack. purr compiles nothing.\n"
     "Unity's Purr package adds the files to the Xcode project it exports, which\n"
     "builds on a Mac without purr. Works on every system.", UNITY},
    {"--define", "--define <SYMBOL>[=<value>]", "Define a symbol for #if, with an optional value",
     "Repeat for more symbols, like --define FAST --define STEAM. With a value,\n"
     "code can read it: const int SIDE = define(SIDE, 500); gives 1000 with\n"
     "--define SIDE=1000, and 500 without it. #if SIDE is true for any value.\n\n"
     "The game's and packages' C and C++ also get these as macros, set to 1 or\n"
     "the value. DEBUG is automatic without --release, and PACKAGE_<NAME> is\n"
     "automatic for each package. PURR_ and PACKAGE_ prefixes are reserved.", COMPILE | REPLAY | REGISTER},
    {"--title", "--title <title>", "Override the game's title",
     "Defaults to the game's title setting, or its folder name.", RUN | BUILD},
    {"--scene", "--scene <qualified-name>", "Start directly in an authored prefab or scene",
     "Overrides the project default:\n"
     "settings { startScene = Levels.Start; }\n"
     "Without either, the game starts in Main. Runs the scene's usual\n"
     "EarlySpawned handlers, systems and views, with the usual session and\n"
     "devices. Set the scene's fields like this: --scene \"Battle { side = 50 }\"", RUN | BUILD},
    {"--profile", "--profile <file.json>", "Write a structured profiling report",
     "Native desktop only. Use it with --frames, --script or --interactive, and\n"
     "with --release when measuring performance. The path is relative to where\n"
     "purr was invoked. The report includes CPU work and source locations.", RUN},
    {"--profile-warmup", "--profile-warmup <n>", "Skip the first n frames of a profile capture",
     "Requires --profile. A whole number from 0 to 1000000000; default 0. Warmup\n"
     "frames still run normally and count toward --frames.", RUN},
    {"--ticks-alongside", "--ticks-alongside", "Run the match's ticks while views run",
     "Turns on the ticksAlongsideViews setting, whatever the game says. On the\n"
     "machine that runs the match, a tick runs on the job threads while the\n"
     "frame's views run, and the views read data one frame older.", RUN},
    {"--frame-rate", "--frame-rate <n>", "Set a run's frames per second (default: 60)",
     "A whole number from 1 to 1000, for runs with --frames, --script or\n"
     "--interactive. If it differs from the match's tick rate, some frames have a\n"
     "tick and some don't. Use --frame-rate 144 to profile frames on a 144 Hz\n"
     "display.", RUN},
    {"--paced", "--paced", "Run in real time instead of as fast as possible",
     "Runs with --frames, --script or --interactive normally go as fast as the\n"
     "machine can. With --paced, each frame waits out the rest of its time, as on\n"
     "a real display. At the end, the run says how many frames took too long. The\n"
     "match is the same either way.", RUN},
    {"--report", "--report <file>", "Write a report of the build's time and size",
     "Lists the time of each step and compiler phase, each C/C++ file's compile\n"
     "time, each asset's import time and pack size, assets left out and why, what\n"
     "the mode cut or kept, and the size of each output. A .json path gets JSON;\n"
     "any other path gets text tables. Written even when the build fails.\n\n"
     "Example: purr build --distribution --web --report build.txt", BUILD},
    {"-o", "-o <path>", "Select the built program's output path",
     "Overrides the default output in <folder>/build. unity, web and\n"
     "replay require it.", BUILD | UNITY | WEB | REPLAY},
    {"--simulation", "--simulation <id>", "The game a replay file is for",
     "The simulation of the built game, 64 hex digits: the first line of the\n"
     "player.simulation file purr unity --release writes, or `simulation` in purr\n"
     "web's game.js. replay checks that it built the same one.", REPLAY},
    {"--source", "--source <file.prs>", "Also write what a replay file is made of",
     "One file with the game's code as Purr, its scenes, its packages that don't\n"
     "come with purr, and the files its assets name. purr replay builds the replay\n"
     "file again from it, as a newer purr makes it. purr compiles it at once to see\n"
     "that nothing is missing; if something is, there is no source, purr says why\n"
     "and exits with 1, and the replay file is still there. Without -o, only this\n"
     "file is written.", REPLAY},
    {"--unpack", "--unpack <folder>", "Write the game a source file has as a folder",
     "The folder is made, or is empty. For reading the game of a match that went\n"
     "wrong.\n\n"
     "Example: purr replay game.prs --unpack game", REPLAY},
    {"--messages", "--messages json", "Say everything as one JSON object a line",
     "For an editor or another program that runs purr. Each line on stderr is one\n"
     "of three: a `progress` (step, done, of), a `message` (severity, code, file,\n"
     "line, column, text, notes, and where in the generated Purr), or, last, the\n"
     "`end` (result, the files made, the files read). `shown` has a message as a\n"
     "terminal shows it. A run without an `end` was stopped. Works with every\n"
     "command but run, whose output is the game's.\n\n"
     "Example: purr build --messages json", (ALL | REGISTER) & ~RUN},
    {"--staged", "--staged <folder>", "Also put what a player ships in one folder",
     "With unity, puts the files a desktop player or server ships into <folder>:\n"
     "the game's library as `game` with its extension, `pack`, the host library,\n"
     "the libraries its packages link, `made-by`, `schema.json` and, for Unity,\n"
     "`unity.json`. What an earlier build left there and this one doesn't ship is\n"
     "removed. An Android, iOS or web build's output already is that folder.\n\n"
     "Example: purr unity Assets -o Build --assets Assets --staged Build/staged", UNITY},
    {"--project", "--project <key>", "The PurrNet project a build is registered with",
     "The project's public key from purrnet.dev, which starts with pk_pub_.\n"
     "With unity and web, needs --release. Registers the build once it's made and\n"
     "sends the file its matches are checked and watched with. Needs a token in\n"
     "PURR_CONSENSUS_PUBLISHER_TOKEN or --token-stdin; without one nothing is built.\n"
     "If registering fails, the build is there and purr exits with 1.", REGISTER | UNITY | WEB},
    {"--platform", "--platform <system>", "The system a registered build is for",
     "windows, macos, linux, web, android or ios. Only a build ID registered with\n"
     "a sign-in can go without, as an editor's Play does.", REGISTER},
    {"--players", "--players <n>", "The most players of the build ID to register",
     "Goes with a build ID, which doesn't say. A built folder does.", REGISTER},
    {"--token-stdin", "--token-stdin", "Read the PurrNet sign-in from the input",
     "Takes the first line of the input: the key of a signed-in account, or a\n"
     "publisher token. A token is never an argument, since every program on the\n"
     "machine can read another's arguments. Without this, purr takes a publisher\n"
     "token from PURR_CONSENSUS_PUBLISHER_TOKEN. With unity and web, needs --project.", REGISTER | UNITY | WEB},
    {"--replay", "--replay <folder>", "Send the file the build's matches are checked and watched with",
     "The game's folder, as purr replay takes it. If purrnet.dev wants the file,\n"
     "purr builds and sends it. Name --assets, --project-packages, --define and\n"
     "--dev as in the game's build. A built folder needs this or --no-replay.", REGISTER},
    {"--no-replay", "--no-replay", "Register a built folder without its replay file",
     "Its rooms open, but purrnet.dev can't check or play its matches again until\n"
     "the same build is registered with --replay.", REGISTER},
    {"--batch", "--batch", "Fail instead of updating generated C# in Assets",
     "With unity, for Unity's batch mode. If PurrListeners.g.cs (the Inspector's\n"
     "listeners of a simulated script's UnityEvent) is out of date, the build\n"
     "fails instead of writing it. Commit that file with the project.", UNITY},
    {"--declarations", "--declarations", "Build only the game's types, for their C#",
     "With unity, builds the game's declarations once, without its systems,\n"
     "views, handlers and functions, and writes\n"
     "Packages/dev.purrnet.cheetah.generated from them. purr unity does this\n"
     "itself after a failed build, so a component's C# exists before the code\n"
     "that uses it compiles.", UNITY},
    {"--components", "--components", "Build only how Unity saves .purr components",
     "With unity, builds the game's declarations and writes components.json to\n"
     "-o: the components of its .purr files and their fields as prefabs and\n"
     "scenes save them. Changes nothing in the project. purr unity does this\n"
     "itself if Packages/dev.purrnet.cheetah.generated is missing or older than\n"
     "the .purr files, so the first build has every component.", UNITY},
    {"--kinds", "--kinds", "Say what the build does with Unity components",
     "With unity, reads component names on its input, one per line\n"
     "(PurrRigidbody, MeshRenderer), and prints JSON saying what the build does\n"
     "with each: simulated (and as what), left to Unity, or left out (why, and\n"
     "what to do). Unity's package uses it for the editor's hints. Reads no\n"
     "project and writes nothing.\n\n"
     "Example: echo PurrRigidbody | purr unity --kinds", UNITY},
    {"--assets", "--assets <folder>", "Include a Unity project's prefabs and scenes",
     "Reads a Unity project's Assets folder. Each prefab and scene with\n"
     "PurrEntity objects becomes a Purr prefab named after its file, and Build\n"
     "Settings' first scene loads as Main starts. Use it with build and run for a\n"
     "game made in Unity, such as its server, and with schedule to check one.", UNITY | BUILD | RUN | SCHEDULE | REPLAY | REGISTER},
    {"--measured", "--measured <report.json>", "Add a run's measured times to the schedule",
     "Takes a report from purr run --profile. Adds the total time of the systems,\n"
     "the longest chain of systems that wait for each other (the shortest\n"
     "possible tick on any number of threads), why each one in it waits, and the\n"
     "most expensive systems. Waits outside that chain cost a tick nothing. The\n"
     "path is relative to where purr was invoked.", SCHEDULE},
    {"--write", "--write <file>", "Write the schedule into a file",
     "Writes the schedule to the file instead of printing it. Leaves the file\n"
     "alone if nothing changed.", SCHEDULE},
    {"--json", "--json", "Print the schedule as an editor's window reads it",
     "Prints JSON: each line in pieces, a name with the file and line it is\n"
     "written at, then each system with how it uses the threads, and the hints of\n"
     "code that keeps one on one thread. purr unity writes the same to\n"
     "schedule.json beside its build.", SCHEDULE},
    {"--no-open", "--no-open", "Serve a web run without opening a browser",
     "Use with purr run --web. PURR_HIDDEN also prevents opening a browser.", RUN},
    {"--host", "--host [port]", "Open the startup match for others to join",
     "Requires a match startup from --scene, settings.startScene or Main. Opens\n"
     "a WebRTC room and, on desktop, a UDP port (7777 by default). Web hosts use\n"
     "the room only.", RUN},
    {"--join", "--join <code>", "Join a match by WebRTC room code",
     "Example: --join K7QF2M. For dedicated servers, room/0 requests a new\n"
     "match and room/<match-id> joins an existing match.", RUN},
    {"--connect", "--connect <address>", "Join a match by UDP address",
     "Examples: 192.168.1.5 or localhost:7777. Not available on web. For\n"
     "dedicated servers, host:port/0 requests a new match and\n"
     "host:port/<match-id> joins an existing match.", RUN},
    {"--server", "--server", "Build or run a native dedicated server",
     "Hosts many matches in one process, without watching files or hot reload.\n"
     "Can't be combined with --web, --size or --players. Use --frames to stop a\n"
     "server run after a number of frames.", RUN | BUILD},
    {"--embedded-clients", "--embedded-clients", "Let Unity and Godot builds join the server",
     "Also selects --server. Adds what a game built for another engine carries in\n"
     "its match (the players' numbers), so those games can join.", RUN | BUILD},
    {"--tick-rate", "--tick-rate <n>", "Ticks per second of a server's matches",
     "Only with --server. Goes over the game's tickRate setting, from 1 to 1000.\n"
     "The server's own --tick-rate goes over this. Players who join run at the\n"
     "server's rate.", RUN | BUILD},
    {"--timeout", "--timeout <n>", "Seconds of silence before a server drops a player",
     "Only with --server. Goes over the game's timeout setting, from 2 to 3600.\n"
     "The server's own --timeout goes over this.", RUN | BUILD},
    {"--strip-server-assets", "--strip-server-assets", "Leave client-only assets out of a server with C",
     "Also selects --server. Purr-only server builds do this automatically. Use\n"
     "it when your custom C doesn't read those assets.", RUN | BUILD},
    {"--strip-assets", "--strip-assets", "Leave unnamed assets out of a release with C",
     "Release and distribution builds of games without C or libraries leave out\n"
     "assets no Purr code names. Games with custom C keep them all, because C can\n"
     "read any asset by name. Use this when your C doesn't.", BUILD},
    {"--asset-sizes", "--asset-sizes", "List what each asset adds to the pack",
     "Prints one line per asset after the build, biggest first: its bytes, share,\n"
     "name, type and image size. Bytes shared between assets count once.", BUILD},
    {"--anonymous", "--anonymous", "Let clients join a server without signing in",
     "Requires run --server. Clients can create and join matches without\n"
     "authentication.", RUN},
    {"--port", "--port <n>", "Server listening port (default: 7777)",
     "Requires run --server.", RUN},
    {"--max-matches", "--max-matches <n>", "Most matches a server runs at once (default: 64)",
     "Requires run --server.", RUN},
    {"--max-connections", "--max-connections <n>", "Most connections to a server (default: 256)",
     "Requires run --server. Counts admitted and pending connections.", RUN},
    {"--udp-only", "--udp-only", "Disable the server's WebRTC room",
     "Requires run --server. Clients connect by direct UDP address.", RUN},
    {"--shards", "--shards <n>", "Split a sharded game's world into n regions",
     "For a game with 'settings { shards = true; }'. Its match starts as n\n"
     "regions along x, each run by its own shard. On a server, each shard is one\n"
     "of its matches and players join the world at match 0.", RUN},
    {"--shard-width", "--shard-width <units>", "Each region's width, in world units",
     "Default: 16 times the game's reach. Use with --shards.", RUN},
    {"--shard-most", "--shard-most <n>", "Split a region when it has more than n entities",
     "Requires run --server. A region splits in two based on where its entities\n"
     "are, until it is twice the game's reach across. Two neighbouring regions\n"
     "with a quarter of n together merge back into one.", RUN},
    {"--shard-journal", "--shard-journal <folder>", "Keep a sharded server's world in a folder",
     "Requires run --server. Saves regular checkpoints, every shard's ticks since\n"
     "the last one, and the match's store. Ticks are on disk before a shard sends\n"
     "their results. Start a server with the same folder to continue the world.\n"
     "Only the build that saved a world can continue it.", RUN},
    {"--shard-verify", "--shard-verify", "Check that this build can continue a saved world",
     "Requires run --server and --shard-journal. Reads the folder, replays its\n"
     "journal, prints where each shard is and exits. Writes nothing and doesn't\n"
     "listen for clients.", RUN},
    {"--shard-seal", "--shard-seal", "Seal a saved world for another build and exit",
     "Requires run --server and --shard-journal. Continues from the folder, then\n"
     "seals the world as a server does when it stops. Another build of the game\n"
     "can then take it over with --shard-upgrade.", RUN},
    {"--shard-upgrade", "--shard-upgrade", "Continue a world that another build sealed",
     "Requires run --server and --shard-journal. This build's match state must\n"
     "have the same layout as the sealing build's. The sealed world stays in the\n"
     "folder as checkpoint.<its build>.", RUN},
    {"--interactive", "--interactive <replay.txt>", "Control a run with commands on stdin",
     "Runs frame 1, then waits for commands. Script lines queue input for now or\n"
     "a future frame, step <n> advances, get Player.health prints the match's\n"
     "values as JSON, status reports, clear drops what's queued, and quit or EOF\n"
     "ends. Prints purr: interactive ready <frame> after each step. Saves the\n"
     "actions it ran as a replay script. Supports --players. Desktop only; can't\n"
     "be combined with --script.", RUN},
    {"--data-dir", "--data-dir <folder>", "Use a separate native save directory",
     "Overrides Application.persistentDataPath and relative file paths. Creates\n"
     "the directory and its parents. Paths are relative to where purr was\n"
     "invoked. With several --players, each uses a player-<number> subdirectory.\n"
     "Native desktop only. The directory stays until you delete it.", RUN},
    {"--record-match", "--record-match <file>", "Record the match to a file, to replay exactly",
     "Saves the match's starting world and every tick's input, written as each\n"
     "tick ends, so a crash keeps every tick before it. The machine that runs the\n"
     "match records it. So does a player's machine if the game hides nothing from\n"
     "its players. Each of several --players writes its own file\n"
     "(match-2.recording), and a match that restarts or moves to this machine\n"
     "writes the next one (match.2.recording).\n\n"
     "The recording has nothing local in it: no camera, menus or name. Those go\n"
     "beside it in match.side, for --replay-side: the mouse, keys and touches the\n"
     "game's own code read each frame, the frame's length and the tick it showed.\n\n"
     "Native desktop only; off by default. Paths are relative to where purr was\n"
     "invoked.", RUN},
    {"--replay-match", "--replay-match <file>", "Replay a recorded match and check every tick",
     "Runs each tick again with this build and compares the world's hash to the\n"
     "recording's. Prints SAME, or DIFFERENT and the first tick that differs, and\n"
     "how fast it ran. Exits 0 if every tick was the same, 1 if one differs or\n"
     "can't run, and 2 if this build can't replay the file. Also works with run\n"
     "--server.\n\n"
     "The game's C can read every tick's world with purr/recording.h:\n"
     "bool purr_replayed(const purr_replayed_tick *tick).\n\n"
     "With --replay-player, --replay-side, --frames or --script, the recording\n"
     "plays through the game's views instead, one tick a frame, to its end.", RUN},
    {"--replay-player", "--replay-player <n>", "Show a recording as player n would see it",
     "With --replay-match: runs the game's views as on player n's machine, and\n"
     "its local code hears what each tick sent. The player's mouse, menus and\n"
     "other local state aren't in the match; use --replay-side for those.", RUN},
    {"--replay-side", "--replay-side <file>", "Show a recording exactly as a machine saw it",
     "With --replay-match: uses the .side file --record-match wrote on that\n"
     "player's machine. Each frame has its original length, tick, mouse, keys and\n"
     "touches. The recording can come from any machine in the same match. Without\n"
     "this flag, the side file beside the recording is used if there is one. Run\n"
     "at the size it was recorded at (--size).", RUN},
    {"--record-matches", "--record-matches <folder>", "Record each of a server's matches to a file",
     "Requires run --server. Files are written as matches run and named by the\n"
     "server's run and the match's id. Replay one with --replay-match. Creates\n"
     "the folder if needed. Not for sharded games; use --shard-journal. Off by\n"
     "default.", RUN},
    {"--frames", "--frames <n>", "End a native run after n frames",
     "Frames are 1/60-second unless you set --frame-rate. Also limits dedicated\n"
     "server runs. Not available with run --web.", RUN},
    {"--script", "--script <file>", "Read frame-numbered input",
     "Native only. Lines look like this: 120 key d down, 200 mouse 640 360, 201\n"
     "button left, 400 checkpoint save boss, 500 quit. 300 get Player.health\n"
     "prints that field of every Player as JSON, and 300 get Player all its\n"
     "fields. Use --frames or quit to end the run. The path is relative to where\n"
     "purr was invoked.", RUN},
    {"--size", "--size <width> <height>", "Screen size of a run (default: 960 by 540)",
     "The game's devices and views use this size, and a script's mouse and touch\n"
     "positions are on it. Not available with run --web.", RUN},
    {"--seed", "--seed <n>", "Choose the seed of matches the game starts",
     "A whole number from 0 to 2147483647; 0 by default. The same seed and\n"
     "inputs repeat the same simulation.", RUN},
    {"--players", "--players <n>", "Run several players on a simulated network",
     "Native only. Needs --frames, --script or --interactive. At most 32 players,\n"
     "limited by the game's maxPlayers.\n"
     "With a match startup, player 1 hosts and the others join.\n"
     "A local startup leaves joining to game code.\n"
     "Script input can name a player: 120 player 2 key d down. Each player's\n"
     "files gain its number, like match-2.recording. Can't be combined with\n"
     "--host, --join or --connect.", RUN},
    {"--latency", "--latency <ms>", "Add delay to this player's packets each way",
     "Simulates distance from the server when this machine joins a match, to tune\n"
     "how online play feels. With --players it applies to each player who joins;\n"
     "with --join or --connect, to this machine. The machine that runs the\n"
     "match's server adds none. <player>:<ms>, like 2:120, sets one player of\n"
     "--players. In a web page's address, use latency=80.", RUN},
    {"--jitter", "--jitter <ms>", "Add up to this much random delay to each packet",
     "Applies both ways, so packets also arrive out of order. Takes <player>:<ms>\n"
     "like --latency. In a web page's address, use jitter=10.", RUN},
    {"--loss", "--loss <percent>", "Drop this share of packets each way",
     "From 0 to 100. Takes <player>:<percent> like --latency. In a web page's\n"
     "address, use loss=5. Runs with --players drop the same packets every time.", RUN},
    {"--help", "--help, -h", "Show help for a command",
     "Use purr <command> --help or purr <command> -h. For argument details,\n"
     "use purr help <argument> or purr help <command> <argument>.", FOLDERS | ADD | UPDATE | EJECT | VERSION | HELP | PORT},
};

static const command_help *find_command(const char *name)
{
    for (size_t i = 0; i < sizeof commands / sizeof commands[0]; i++)
        if (strcmp(commands[i].name, name) == 0) return &commands[i];
    return NULL;
}

static void overview(const char *version)
{
    printf("purr %s: builds and runs Purr games.\n\n"
           "usage: purr <command> [arguments] [options]\n\n", version);
    for (size_t i = 0; i < sizeof commands / sizeof commands[0]; i++)
        printf("  %-10s %s\n", commands[i].name, commands[i].summary);
    puts("\nUse `purr help <command>` or `purr help <argument>` for details.\n"
         "Examples: purr help run, purr help --frames, purr help build --report");
}

static void command_details(const command_help *command)
{
    printf("usage: purr %s\n\n%s\n\n%s\n", command->usage, command->summary, command->details);
    bool any = false;
    for (size_t i = 0; i < sizeof arguments / sizeof arguments[0]; i++) {
        const argument_help *arg = &arguments[i];
        if (!(arg->mask & command->mask)) continue;
        if (!any) puts("\nArguments and options:");
        any = true;
        printf("  %-27s %s\n", arg->usage, arg->summary);
    }
    if (any) printf("\nUse `purr help %s <argument>` for defaults, limits and examples.\n", command->name);
}

int purr_help(const int count, const char *const *topics, const char *version)
{
    if (!count) { overview(version); return 0; }
    if (count > 2) {
        say_error("help takes a command or argument, or a command followed by an argument\n"
                  "  = note: try `purr help run` or `purr help run --frames`");
        return 2;
    }
    const command_help *command = find_command(topics[0]);
    if (count == 1 && command) { command_details(command); return 0; }
    if (count == 2 && !command) {
        say_error("unknown help command '%s'; see `purr help`", topics[0]);
        return 2;
    }
    const char *name = topics[count - 1];
    if (strcmp(name, "-h") == 0) name = "--help";
    bool found = false;
    for (size_t i = 0; i < sizeof arguments / sizeof arguments[0]; i++) {
        const argument_help *arg = &arguments[i];
        if (strcmp(arg->name, name) || (command && !(command->mask & arg->mask))) continue;
        if (found) putchar('\n');
        printf("%s\n%s\n\n%s\n\nCommands:", arg->usage, arg->summary, arg->details);
        for (size_t j = 0; j < sizeof commands / sizeof commands[0]; j++)
            if (arg->mask & commands[j].mask) printf(" %s", commands[j].name);
        putchar('\n');
        found = true;
    }
    if (found) return 0;
    if (command)
        say_error("unknown argument '%s' for %s; see `purr help %s`", name, command->name, command->name);
    else
        say_error("unknown help topic '%s'; use `purr help` for commands or name an argument like --frames", name);
    return 2;
}
