// Where each type of the public API goes in the docs' reference, for tools/reference.mjs: its pages, the same in every
// engine so the site's engine buttons lead from one engine's to another's, and what of each engine is plumbing. A type
// no line here names goes to "More", so what's new is in the docs before anyone sorts it.

// Each page: its slug, its title, what it's about (`about` for an engine that says it in other words), the guides it leads
// to where the docs have them, and the types it holds, in the order the page has them. A type is looked for by its whole
// name with no type parameters, in Unreal without `U`, `F`, `A`, `E` or `T` in front.
export const PAGES = [
    { slug: 'attributes', title: 'Attributes', about: 'What marks a method or a field for the match.', guides: ['simulated-code/simulated-scripts.md', 'simulated-code/commands.md', 'simulated-code/views.md'],
        kinds: ['attribute', 'macro', 'decorator'], except: /^Settings$/, types: [/^(defineEntity|noPlayer|Sender|ViewCall)$/] },
    { slug: 'match', title: 'Match, entities and settings', about: 'The match, what lives in it, and how it runs.', guides: ['simulated-code/simulated-scripts/members.md', 'simulated-code/spawning.md', 'multiplayer/settings.md'],
        types: [/^Match(MemoryView)?$/, /^(SimulatedActor|SimulatedIdentity|SimulatedIdentity2D|SimulatedComponent|SimulatedSystem|Simulated|ISimulatedNode)$/, /^Simulated\._Command$/, /^SimulatedPlayerIdentity/, /^Entity$/, /^(PurrEntity)$/, /^PlayerID$/, /^Owner$/,
            /^(Settings|PurrSettings)$/, /^(Prediction|PurrPrediction)$/, /^(World|Found|Query|IRow|EntityOperations|EditBlock|RefAction|Parallel|ParallelLoops|Asset|Default)$/, /^Simulated[A-Z]\w+(2D|3D)$/, /^(Local|LocalEntity|SnapOperations|TrackedTransform|ViewTime|Frame|Commands|Transform|Scene|Application|Time)$/,
            /^I(Component|Singleton|Scene)$/, /^(Purr|Match)?(Task|MatchTask)$/, /^(Worker|Workers|WorkerPriority|WorkerStartOptions|WorkerTask|SimulatedTask|Wait)$/, /^(MatchResult|View|ViewOptions)$/, /^PurrData$/,
            /^(DefinedEntity|Entity[A-Z]\w+|SharedComponent|SimulatedClass|SpawnValues|SlotOverride|FieldsOf|Rotation|Component|Singleton|ComponentRows|ComponentOf|FieldOf|Game|GameEvent|GameFile|Command|PhysicsComponent)$/] },
    { slug: 'events', title: 'Events', about: 'What a match can tell your code, and how to hear it.', guides: ['simulated-code/events.md'],
        types: [/^Events$/, /^Events\./, /^PurrEvents$/, /^(IEvent|MatchEvent|EventValues)$/, /^(SimulatedEvents)$/, /^(Touched|Parted|Hit|ConstraintBroken)$/, /^(Stage|Stages|OrderTarget)$/, /^OnChanged$/] },
    { slug: 'session', title: 'Session, joining and network', about: 'Host, join and leave a match, choose who may join, and send packets.', guides: ['multiplayer/where-a-match-is-played.md', 'multiplayer/who-may-join.md', 'multiplayer/packets.md'],
        types: [/^(Purr)?Session(State|Result)?$/, /^PurrMatch$/, /^Simulation$/, /^(LoadOptions|Status|ListenOptions)$/, /^(Session\.(Reason|_Result)|(Purr)?DisconnectReason|Disconnected)$/, /^Purr(Disconnected|Connected|RoomChanged|PlayerChanged|HostChanged)$/, /^(Purr)?HostingMode$/, /^(Purr)?LateJoiners$/,
            /^MatchAuthenticator/, /^(AuthenticationResult|JoiningPlayer|PurrAuthentication)$/, /^(IPacket|MatchPacket|PacketClass|SimulatedPacket)$/, /^IPurrNetwork/, /^Purr(ManagerNetwork|MatchTransport|MatchAuthentication)$/, /^PurrError(Code)?$/, /^PurrStart(Flags|Context)$/] },
    { slug: 'visibility', title: 'Visibility and endless worlds', about: 'What each player is sent: hidden state, and chunks that load around players.', guides: ['multiplayer/hiding-state.md', 'world/endless-worlds.md'],
        types: [/^Visibility/, /^Audience$/, /^(Match)?Chunks?(\.|$)/, /^Chunk(Loading|Unloading)$/, /^PurrChunkViewer$/, /^Int3$/, /^Shards$/] },
    { slug: 'input', title: 'Input and camera', about: "A player's keys, buttons, pointer and camera, as the match has them.", guides: ['world/input/README.md'],
        types: [/^(Devices|Input|IInput|MatchInput|SimulatedInput)$/, /^(Keyboard|KeyboardDevice|Mouse|MouseDevice|Pointer|Gamepad|Dpad|Button|ButtonState|Touch|Touchscreen|InputEdges|ConsoleKey)$/, /^(PlayerCamera|Camera|Screen|Ray)$/] },
    { slug: 'physics', title: '3D physics', about: "The match's 3D physics: bodies, colliders, joints, cars and queries.", guides: ['world/physics/README.md', 'unreal/physics.md'],
        types: [/^PurrRigidbody$/, /^Physics3D$/, /^PurrBody(Component|Type)$/, /^PurrPlane$/, /^PurrCharacterController$/, /^CapsuleMove$/, /^PurrPhysics(Scene)?$/, /^(MatchRewind|ActorsToIgnore)$/, /^PurrCar$/, /^CarDrive$/, /^PurrWheel(Collider|Component|Friction)$/, /^PurrJoint(3D)?$/, /^Purr\w+Joint$/, /^PurrMeshCollider$/, /^(UnityOnlyPhysics|PhysicsMirror)$/, /^Physics3D\./] },
    { slug: 'physics-2d', title: '2D physics', about: "The match's 2D physics: bodies, colliders, joints and queries.", guides: ['world/physics-2d/README.md'],
        types: [/^PurrRigidbody2D$/, /^Physics2D$/, /^PurrPhysics(Scene)?2D$/, /^PurrJoint2D$/, /^PurrAnchoredJoint2D$/, /^Purr\w+Joint2D$/, /^BodyType$/, /^Physics2D\./] },
    { slug: 'animation', title: 'Animation', about: 'Animations that are part of the match.', guides: ['world/animation.md'],
        types: [/^PurrAnimator(Component)?$/, /^PurrAnimator\./, /^PurrAnimatorOptions$/, /^Animator/, /^Animation/, /^(Bone|Bones|BoneTransform|Skeleton|SkinnedMesh|BlendShapes?|HumanoidRig|HumanoidBone|HumanoidBoneStatus|Retarget\w+|Playback|Baked\w+)$/] },
    { slug: 'navigation', title: 'Navigation and AI', about: 'Paths, agents and behavior trees that are part of the match.', guides: ['world/navigation.md', 'world/behavior-trees.md', 'world/state-machines.md'],
        types: [/^(Match)?Navigation$/, /^Purr(NavMeshAgent|NavigationAgent3D)/, /^Navigation\./, /^(MatchNav\w+|PathStatus)$/, /^PurrNavMesh/, /^(NavMesh\w+|OffMeshLinkData)$/, /^PurrWay$/, /^Behavior/, /^StateMachine/] },
    { slug: 'math', title: 'Math, random and geometry', about: 'Math that gives the same result on every machine.', guides: ['simulated-code/random.md', 'world/geometry.md'],
        types: [/^(Math|Random)$/, /^(Vec2|Vec3|Quat|f32|i32|Vector[234])$/, /^Geometry(\.|$)/, /^MatchMesh$/, /^(Mesh|Vertex3?|Grid[23]|Pose)$/, /Extensions$/, /^Colors$/] },
    { slug: 'data', title: 'Files, web and data', about: 'Save data, call a web server, and handle what can fail.', guides: ['simulated-code/saved-data.md'],
        types: [/^(Storage|StorageKeys|File|Directory|Path|Json|Web|WebRequest|WebResponse|Clipboard|IOError)$/, /^(Result|Results|Failure)$/] },
    { slug: 'components', title: 'Runner and components', about: 'What runs a match in your project, and the ready-made parts.', guides: [],
        types: [/^PurrRunner$/, /^PurrRunner\./, /^(Purr)?PlayerSpawner/, /^(IPurrSpawner|PurrViewRule)$/, /^CheetahStatistics/, /^CheetahPlacement$/] },
    { slug: 'testing', title: 'Testing and debugging', about: 'Pause a match, go back in time, and log.', guides: ['testing/README.md', 'testing/time-travel.md'],
        types: [/^(TravelInfo|TimeTravelOptions|PurrTimeTravel|PurrTravel|Debug|HotReloadDetail|PurrTelemetry)$/] },
    { slug: 'blueprints', title: 'Blueprint nodes', about: 'The nodes Blueprints have for the match.', guides: ['unreal/blueprints.md'],
        types: [/^Purr\w*Nodes$/, /^Purr(JoinMatch|OpenMatch)$/] },
    // The web's packages beside @purrnet/cheetah, by package
    { slug: 'drawing', title: 'Drawing packages', about: 'What shows a match with your engine: a model for each entity, moved to where the match has it.', guides: ['three-js/installation.md'],
        packages: ['@purrnet/three', '@purrnet/r3f', '@purrnet/babylon', '@purrnet/phaser', '@purrnet/pixi', '@purrnet/pixi3d'] },
    { slug: 'consensus', title: 'Consensus from your server', about: 'Make ranked matches from your own server, and read who won.', guides: ['multiplayer/ranked-matches.md', 'multiplayer/check-every-match.md'],
        packages: ['@purrnet/consensus', '@purrnet/consensus/play'] },
    { slug: 'build', title: 'Vite plugin and server', about: "Build the game with Vite, and run its dedicated server.", guides: ['multiplayer/where-a-match-is-played/dedicated-servers.md'],
        packages: ['@purrnet/vite', '@purrnet/vite/server'] },
    { slug: 'more', title: 'More', about: 'The rest of the public API.', guides: [], types: [/./] },
];

// Each engine: its folder of the docs, the language of its code, its types that a game doesn't use itself, and what says
// so of a member in its summary
export const ENGINES = {
    unity: { name: 'Unity', folder: 'cheetah/unity', fence: 'csharp', plumbing: [/^PurrMatch(Datagram|Denial|Identities|News|Observe)$/, /^PurrPrefabLink$/, /\.Enumerator$/, /^Resident$/, /ReadAction$/] },
    godot: { name: 'Godot', folder: 'cheetah/godot', fence: 'gdscript', plumbing: [/^Purr(Packet|Schema|WebSimulation|LineMap|FromEditor|AuthenticatorServer|LanFinder|UdpNetwork|Consensus|Inspected|Profile|Starts|Travel|Data)(\.|$)/, /^PurrRunner\.(Log|Request)$/, /^PurrAuthentication$/], own: /\bPurrGodotBridge\b|\(used by C#|^A request of local code's Session\b|^The same, and `told\.call/ },
    'godot-csharp': { name: 'Godot C#', folder: 'cheetah/godot-csharp', fence: 'csharp', plumbing: [/\.Enumerator$/, /ReadAction$/, /EventHandler$/] },
    'three-js': { name: 'the web', folder: 'cheetah/three-js', fence: 'ts', plumbing: [/^ResolvedSlot$/] },
    unreal: { name: 'Unreal', folder: 'cheetah/unreal', fence: 'cpp', plumbing: [/^I?Purr(Edits|LocalServer|Words|PacketHandlers?|SessionNode|SessionNodeDone|Profile|ProfileRow|Status|Leg|Route|Over|Column)$/, /^Purr(::|$)/], own: /\bthe editor's to set\b|\bthe editor sets it\b|\bthe editor's \w+ window sets it\b|^For the editor's|\bpurr edits\b|\bthe editor's build was made of\b/i },
};
