// Which kind each refusal is of, by rules, so that every run sorts them alike. The first rule that fits decides:
//
//   bug       a crash, a hang, purrc's error about Purr the front end wrote, or C# that doesn't compile where the project's did
//   message   what is said is known to be wrong or of no use there (WRONG, each found by reading a refusal beside its code)
//   outside   the line, or what the message names, is what docs/pages/porting.md and views.md leave to this machine: UI, sound,
//             cameras, particles, animation, files, the engine's own networking, the page or the window. Or its script is, by its name
//   refused   everything else: ordinary code of a match
//
// `why` says which rule it was. Read by hand beside their code, 70 refusals picked at random (14 a front end), none of them
// seen while the rules were made: 6 were sorted wrong (Unity 3, web 3), 5 of them called refused where they only show or are
// the window's. So what is said to be refused is a little too much. Those six are in the rules since.

export const GROUPS = {
    outside: { short: "that aren't the match's (UI, sound, files, network)" },
    refused: { short: "refused though they should work" },
    message: { short: "with a message that is wrong or of no use" },
    bug: { short: "of a front end's own" },
};

// Each engine's names for what isn't the match's. Whole words, but for those with a * of their own
const OUTSIDE = {
    UI: /\b(UI|UI[A-Z]\w*|GUI\w*|HUD\w*|\w*(Label|Button|Canvas|CanvasLayer|CanvasGroup|Panel|Slider|Toggle|TextMesh|TextMeshPro\w*|TMP_\w+|RectTransform|ProgressBar|TextureRect|TextureProgress\w*|RichText\w*|Dropdown|InputField|UserWidget|Widget\w*|Tooltip|EventSystem|Cursor|Crosshair|Scoreboard)|\w*(label|button|canvas|panel|hud|tooltip|widget|crosshair)|Text|Image|RawImage|Control|AHUD|GEngine|AddOnScreenDebugMessage|SetInputMode\w*|\w*KeyMapping\w*|FInputMode\w*|EMouseCursor\w*|bShowMouseCursor|mouse_mode|MouseMode\w*|[Tt]r(?=\())\b/,
    sound: /\b(\w*(Audio|Sound|Music|Sfx|SFX)\w*|\w*(audio|sound|music|sfx)\w*|PlayOneShot|FMOD\w*|AkAudio\w*)\b/,
    camera: /\b(\w*Camera\w*|camera\w*|\w*_camera|cam|SpringArm\w*|CineMachine\w*|Cinemachine\w*)\b/,
    particles: /\b(\w*(Particle|Particles|ParticleSystem|Niagara|Emitter|Trail|TrailRenderer|LineRenderer|Decal|Vfx|VFX|FX)\w*|\w*(particle|particles|emitter|emitting|trail|_fx|vfx)\w*)\b/,
    looks: /\b(\w*(Material|Renderer|Shader|Texture|Tween|Sprite|MeshInstance|SpotLight|PointLight|OmniLight|DirectionalLight|SkyLight)\w*|DrawDebug\w*|modulate|self_modulate|tint|setTint|clearTint|setFrame|setDepth|setOrigin|setAlpha|setFlip[XY]?|flip[XY]|lineStyle|beginPath|lineTo|(stroke|fill)[A-Z]\w*|flip_[hv]|Flip[HV])\b/,
    animation: /\b(\w*([aA]nimationController|Animator|AnimationPlayer|AnimationTree|AnimInstance|AnimMontage|Montage|AnimatedSprite)\w*|\w*(Anim|Animation|animator|anim|animation|animations|animated_sprite\w*)|anims|SetTrigger|SetBool|SetFloat|CrossFade)\b/,
    files: /\b(File|Directory|StreamReader|StreamWriter|PlayerPrefs|FileAccess|DirAccess|ConfigFile|ResourceSaver|USaveGame\w*|\w*SaveGame\w*|FFileHelper|localStorage|sessionStorage|JsonUtility|BinaryFormatter|user:\/\/)\b/,
    network: /\b(UnityWebRequest|HTTPRequest|HttpClient|multiplayer|rpc\w*|Rpc\w*|NetMulticast|Replicated|ReplicatedUsing|DOREPLIFETIME\w*|GetLifetimeReplicatedProps|HasAuthority|GetLocalRole|SetReplicates\w*|bReplicates|ForceNetUpdate|MultiplayerPeer|WebSocket|socket|Photon\w*|NetworkBehaviour|OnRep_\w+|FHttp\w*|\w*Analytics\w*|OnlineSession\w*|OnlineSubsystem\w*)\b/,
    "the page or the window": /\b(document|window|DisplayServer|Screen|Resolution|get_viewport|GetViewport|ViewportClient|GameViewport|Application|URL|OpenURL|navigator|UGameUserSettings|GameUserSettings)\b/,
};

// A script that is one of these by its own name, a word of it: `CameraFollow`, `ui_popup`, `SaveData`
const SCRIPTS = { UI: /^(ui|hud|gui|menu|popup|button|label|crosshairs?)$/, camera: /^camera$/, sound: /^(audio|sound|sounds|music)$/, files: /^save$/, particles: /^(vfx|fx|particles?)$/ };

// A message that is wrong or of no use where it is said: its code, what it says, and the line it is said of. Each was seen
const WRONG = [
    // GDScript's: whatever the type written there, and whatever the parameter is given, the advice is a number
    { code: /^PGD000[35]$/, says: /(Try|for example) `var \w+: int = 0`/, why: "says to make a node a number" },
    { code: /^PGD0056$/, says: /Try `(?!_?(?:delta|dt|time|speed|amount|angle|weight|value)\b)\w+: float`/, why: "guesses float for any parameter" },
    // ...and what it doesn't know is one of the engine's own, or a field the port tool itself gave its `_`: the project compiled
    { code: /^PGD0018$/, says: /^Unknown simulation value/, why: "says to declare what is declared" },
    { code: /^PGD0025$/, says: /vibrate/, why: "says to read a key where the pad is shaken" },
    // TypeScript's takes a value whose type it has no words for as a number
    { code: /^PTS0002$/, says: /\ba number (?:has no|isn't a)|is a number, which has no/, why: "calls what isn't a number a number" },
    // Unreal's: a class named U... is no Actor, and Unreal's own header tool refuses one that derives from it
    { code: /^PUE0004$/, says: /make U\w+ derive from ASimulatedActor/, why: "says to make an object or a component an Actor" },
];

// What a front end says of code it can't read or that its port tool wrote, which the project's own compiler took
const OWN = [
    { code: /^(PUE0001|PGD0037)$/, says: /^expected /i, why: "can't read valid code" },
    { code: /^PGD0134$/, says: /./, why: "Godot refuses what the port tool made" },
    { code: /^PGD0099$/, says: /^`Simulated\.view` can't capture/, why: "refuses what the port tool wrote" },
    { only: "unity", code: /^PCS0544$/, says: /./, why: "refuses what the port tool wrote" },
    // The port tool marks `Start` and names it `OnSpawned` only once nothing else is refused, so each is refused till then
    { only: "unity", code: /^PCS0540$|^PCS0584$/, says: /./, why: "asks for what the port tool left undone" },
    { code: /^PGD0102$/, says: /./, line: /^(?!.*class_name)/, why: "refuses a name it made itself" },
];

const STAGES = { purr: "purrc refuses what it wrote", "front end": "its own compile fails", csharp: "C# of the project no longer compiles" };

/** The rule a refusal falls under: { group, why } */
export function groupOf(problem, frontend) {
    if (["crash", "hang", "front end", "purr", "csharp"].includes(problem.stage)) return { group: "bug", why: STAGES[problem.stage] ?? problem.stage };
    const fits = ({ code, says, line, only }) => (!only || only === frontend) && code.test(problem.code) && says.test(problem.message) && (!line || line.test(problem.text));
    for (const [group, rules] of [["bug", OWN], ["message", WRONG]]) for (const rule of rules) if (fits(rule)) return { group, why: rule.why };
    if (frontend === "godot-csharp" && /\bUnity('s)?\b/.test(problem.message)) return { group: "message", why: "speaks of Unity in Godot" };
    if (problem.code === "PUE0020") return { group: "outside", why: "network" };
    // What it is about, and no more: not the state a method changes too, and of TypeScript's own words the one name it lacks
    const said = problem.message.split("\n")[0].replace(/\bchanges simulation state \(.*?, \S+ line \d+\)/, ""), lacks = /^TypeScript says: Property '(\w+)' does not exist/.exec(said)?.[1];
    const named = [...said.matchAll(/`([^`]+)`|\buses (\w+)/g)].map((one) => one[1] ?? one[2]).join(" "), words = lacks ?? `${bare(problem.text)}  ${bare(named)}`;
    for (const [why, names] of Object.entries(OUTSIDE)) if (names.test(words)) return { group: "outside", why };
    // Godot's sprite only shows. Phaser's is where its body is too
    if (frontend?.startsWith("godot") && /\b\w*sprite\w*\b/.test(words)) return { group: "outside", why: "looks" };
    const script = (problem.file ?? "").split("/").at(-1).split(".")[0].split(/[^A-Za-z]+|(?<=[a-z])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])/).map((word) => word.toLowerCase());
    for (const [why, words] of Object.entries(SCRIPTS)) if (script.some((word) => words.test(word))) return { group: "outside", why };
    return { group: "refused", why: "" };
}

// A line without its texts and comments, whose words are of no API
const bare = (line) => line.replace(/("|')(?:\\.|(?!\1).)*\1/g, '""').replace(/(\/\/|\s#\s).*$/, "");

// Words of the messages' own that a line may have too
const PLAIN = new Set("the this and for with here into from out its value values type types field fields match simulated class function method number list machine page set use new call code read state view name null event command local put plain input spawn time static struct change changes write a an is as in it of to on constructor".split(" "));

/** What is refused, whatever the names in it: the code, and the message with every name taken out. */
export function shapeOf(problem) {
    const own = new Set(problem.text.match(/[A-Za-z_]\w+/g) ?? []);
    const said = problem.message.split("\n")[0].replace(/`[^`]*`|(?<!\w)'[^']*'(?!\w)|"[^"]*"/g, "_").replace(/\([^()]*\.\w+:\d+\)/g, "")
        .replace(/[A-Za-z_][\w:.<>]*\w/g, (word) => (/::|_|[a-z][A-Z]|\w\.\w/.test(word) || own.has(word) && !PLAIN.has(word.toLowerCase()) ? "_" : word)).replace(/^[A-Z]\w+ has no /, "_ has no ").replace(/\b(field|method) \w\b/, "$1 _").replace(/\d+/g, "n");
    return `${problem.code || problem.stage} ${said.length > 110 ? `${said.slice(0, 109)}…` : said}`;
}

/** The engine's or the language's own name a refusal is about, where its message names one the line has too. */
export function nameOf(problem) {
    const names = [...problem.message.split("\n")[0].matchAll(/`([A-Za-z_@$][\w.:<>]*)(?:\(.*?\))?`|'([A-Za-z_]\w*)'|\b([A-Z]\w*::\w+|[A-Z]\w*[a-z]+[A-Z]\w*)\b/g)].map((one) => one[1] ?? one[2] ?? one[3]);
    const name = names.find((one) => problem.text.includes(one.split(/[.:<]/).at(-1)));
    return name ? `${problem.code} ${name}` : null;
}
