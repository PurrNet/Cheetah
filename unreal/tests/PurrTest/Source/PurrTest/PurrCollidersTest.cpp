// Set Collision Enabled of one component of an Actor's (compiler/unreal/tests/collision-enabled), and its overlap events
// (overlap-events): the level's own Actors, baked
// with a box for each component the code names, what this machine shows of each, and a Blueprint's own by its graph

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "PurrBody.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "collision-enabled/Gate.h"
#include "collision-sizes/Stretcher.h"
#include "overlap-events/Turnstile.h"

namespace
{
	// A trapdoor whose graph opens it 30 ticks in, keeps what it was, and shuts it again when it is open. It generates overlap
	// events while it's shut
	UClass* Opens()
	{
		FFlowDrawing Drawn(TEXT("BP_Opens"), ASimulatedActor::StaticClass());
		USimpleConstructionScript* Parts = Drawn.Blueprint->SimpleConstructionScript;
		auto Box = [&](const TCHAR* Name, const FVector& At)
		{
			USCS_Node* Node = Parts->CreateNode(UBoxComponent::StaticClass(), Name);
			UBoxComponent* Is = CastChecked<UBoxComponent>(Node->ComponentTemplate);
			Is->SetBoxExtent(FVector(100, 100, 10));
			Is->SetRelativeLocation(At);
			Is->SetCollisionProfileName(TEXT("BlockAllDynamic"));
			return Node;
		};
		USCS_Node* Rim = Box(TEXT("Rim"), FVector::ZeroVector);
		Parts->AddNode(Rim);
		Rim->AddChildNode(Box(TEXT("The Lid"), FVector(300, 0, 0)));
		USCS_Node* Body = Parts->CreateNode(UPurrBodyComponent::StaticClass(), TEXT("Body"));
		CastChecked<UPurrBodyComponent>(Body->ComponentTemplate)->Type = EPurrBodyType::Kinematic;
		Parts->AddNode(Body);
		Drawn.Variable(TEXT("Ticks"), FDrawing::Type(S::PC_Int));
		Drawn.Variable(TEXT("Was"), FDrawing::Type(S::PC_Byte, StaticEnum<ECollisionEnabled::Type>()));
		Drawn.Variable(TEXT("Shut"), FDrawing::Type(S::PC_Boolean));
		Drawn.Variable(TEXT("Hears"), FDrawing::Type(S::PC_Boolean));
		Drawn.Compile();
		auto Its = [&Drawn](const TCHAR* Function)
		{
			UEdGraphNode* Node = Drawn.Call(UPrimitiveComponent::StaticClass(), Function);
			Drawn.Wire(Drawn.Get(TEXT("The Lid")), TEXT("The Lid"), Node, TEXT("self"));
			return Node;
		};
		auto Lids = [&Drawn](UEdGraphNode* Node)
		{
			Drawn.Wire(Drawn.Get(TEXT("The Lid")), TEXT("The Lid"), Node, TEXT("self"));
			return Node;
		};
		auto Hears = [&]() { return Lids(Drawn.Do(Drawn.Set(TEXT("bGenerateOverlapEvents"), UPrimitiveComponent::StaticClass()))); };
		Drawn.From(Drawn.Event(TEXT("SimulatedTick")));
		Drawn.Grow(TEXT("Ticks"));
		Drawn.Keep(TEXT("Shut"), Its(TEXT("K2_IsCollisionEnabled")));
		Drawn.Wire(Lids(Drawn.Add<UK2Node_VariableGet>([](UK2Node_VariableGet* Node) { Node->VariableReference.SetExternalMember(TEXT("bGenerateOverlapEvents"), UPrimitiveComponent::StaticClass()); })),
			TEXT("bGenerateOverlapEvents"), Drawn.Do(Drawn.Set(TEXT("Hears"))), TEXT("Hears"));
		UEdGraphNode* First = Drawn.When(TEXT("Ticks"), 30);
		Drawn.Keep(TEXT("Was"), Its(TEXT("GetCollisionEnabled")));
		Drawn.Say(Drawn.Do(Its(TEXT("SetCollisionEnabled"))), TEXT("NewType"), TEXT("NoCollision"));
		Drawn.Say(Hears(), TEXT("bGenerateOverlapEvents"), TEXT("false"));
		Drawn.From(First, TEXT("else"));
		Drawn.When(TEXT("Ticks"), 90);
		Drawn.Wire(Drawn.Get(TEXT("Was")), TEXT("Was"), Drawn.Do(Its(TEXT("SetCollisionEnabled"))), TEXT("NewType"));
		Drawn.Say(Hears(), TEXT("bGenerateOverlapEvents"), TEXT("true"));
		return Drawn.Compile();
	}
}

void CheckColliders(UPurrMatch* Match, UWorld* World)
{
	TArray<AActor*> Made;
	auto Falls = [&](double X, double Y)
	{
		AFaller* One = World->SpawnActor<AFaller>(FVector(X, Y, 561), FRotator::ZeroRotator);
		One->Named = FString::Printf(TEXT("faller %d"), Made.Num());
		Made.Add(One);
		return One;
	};
	ABridge* Bridge = World->SpawnActor<ABridge>(FVector(0, 0, 500), FRotator::ZeroRotator);
	ASwitchman* Turns = World->SpawnActor<ASwitchman>();
	Turns->Bridge = Bridge;
	ATrapdoor* Hatch = World->SpawnActor<ATrapdoor>(FVector(2000, 0, 500), FRotator::ZeroRotator);
	AActor* Drawn = World->SpawnActor<AActor>(Opens(), FVector(0, 2000, 500), FRotator::ZeroRotator);
	const AFaller* Left = Falls(0, 0), * Right = Falls(300, 0), * Under = Falls(2200, 0), * Rim = Falls(0, 2000), * Lid = Falls(300, 2000);
	ATurnstile* Stiles[] = { World->SpawnActor<ATurnstile>(FVector(0, -3000, 500), FRotator::ZeroRotator), World->SpawnActor<ATurnstile>(FVector(500, -3000, 500), FRotator::ZeroRotator),
		World->SpawnActor<ADeafTurnstile>(FVector(1000, -3000, 500), FRotator::ZeroRotator) };
	Stiles[1]->bMuted = true;
	ABystander* Visits[3];
	for (int32 i = 0; i < 3; i++)
	{
		Stiles[i]->Number = i + 1;
		Visits[i] = World->SpawnActor<ABystander>(FVector(500 * i, -3000, 551), FRotator::ZeroRotator);
		Made.Append({ Stiles[i], Visits[i] });
	}
	Visits[0]->bHides = true;
	Visits[2]->Wakes = Stiles[2];
	auto See = [&Stiles](int32 One, int32 Two, int32 Three)
	{
		const int32 Want[] = { One, Two, Three };
		bool bAll = true;
		for (int32 i = 0; i < 3; i++)
		{
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST      turnstile %d at %d sees %d, and shows overlap events %d"), i + 1, Stiles[i]->Ticks, Stiles[i]->In, Stiles[i]->Eye->GetGenerateOverlapEvents());
			bAll &= Stiles[i]->In == Want[i];
		}
		return bAll;
	};
	Made.Append({ Bridge, Turns, Hatch, Drawn });
	UPrimitiveComponent* Its = nullptr;
	TInlineComponentArray<UBoxComponent*> Boxes(Drawn);
	for (UBoxComponent* One : Boxes) if (One->GetName().Contains(TEXT("Lid"))) Its = One;
	Check(Its && FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose code turns its components' collision off and on builds"));
	auto Until = [&](int32 Tick)
	{
		for (int32 Frame = 0; Frame < 400 && Bridge->Ticks < Tick; Frame++) Match->Advance(1 / 60.0f);
	};
	Until(27);
	Check(See(1, 0, 0) && Stiles[0]->Eye->GetGenerateOverlapEvents() && !Stiles[1]->Eye->GetGenerateOverlapEvents() && !Stiles[2]->Eye->GetGenerateOverlapEvents(),
		TEXT("a box hears what is in it where it generates overlap events, and not where that's off as it's made or goes as it spawns"));
	const bool bStood = Left->GetActorLocation().Z > 550 && Right->GetActorLocation().Z > 550 && Rim->GetActorLocation().Z > 550 && Lid->GetActorLocation().Z > 550;
	Check(bStood && Under->GetActorLocation().Z < 480, TEXT("each stands on its own box, and falls past one that went as it spawned"));
	Check(Hatch->Lid->GetCollisionEnabled() == ECollisionEnabled::NoCollision, TEXT("which this machine's component shows too"));
	Until(45);
	Check(See(0, 1, 1) && !Stiles[0]->Eye->GetGenerateOverlapEvents() && Stiles[1]->Eye->GetGenerateOverlapEvents() && Stiles[2]->Eye->GetGenerateOverlapEvents(),
		TEXT("Set Generate Overlap Events turns that around where something stands in it, as this machine's components show"));
	Until(50);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      at 50: left %.0f, right %.0f, rim %.0f, lid %.0f"), Left->GetActorLocation().Z, Right->GetActorLocation().Z, Rim->GetActorLocation().Z, Lid->GetActorLocation().Z);
	Check(Left->GetActorLocation().Z > 550 && Right->GetActorLocation().Z < 530, TEXT("one half of a bridge turned off lets through what stood on it, and the other holds"));
	Check(Bridge->Rights[0]->GetCollisionEnabled() == ECollisionEnabled::NoCollision && Bridge->Left->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics
		&& Bridge->Eye->GetCollisionEnabled() == ECollisionEnabled::QueryOnly, TEXT("as this machine's components say, each its own"));
	Check(Rim->GetActorLocation().Z > 550 && Lid->GetActorLocation().Z < 530 && !Read<bool>(Drawn, TEXT("Shut")) && Its->GetCollisionEnabled() == ECollisionEnabled::NoCollision,
		TEXT("a Blueprint's Set Collision Enabled does as much, and its Is Collision Enabled says so"));
	Check(!Its->GetGenerateOverlapEvents() && !Read<bool>(Drawn, TEXT("Hears")), TEXT("and so does a Blueprint's Set Generate Overlap Events, which its Get reads"));
	Until(67);
	Check(See(0, 0, 0) && !Visits[0]->Box->GetGenerateOverlapEvents(), TEXT("nor is one heard of whose own box generates none"));
	Until(72);
	Check(See(1, 0, 0), TEXT("until it does again"));
	Check(Bridge->Left->GetCollisionEnabled() == ECollisionEnabled::PhysicsOnly, TEXT("Physics Only is shown as it is"));
	Until(110);
	Check(See(1, 0, 1), TEXT("and another Actor may turn it on"));
	Check(Its->GetGenerateOverlapEvents() && Read<bool>(Drawn, TEXT("Hears")), TEXT("as a Blueprint may"));
	Check(Bridge->Left->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics && Bridge->Rights[0]->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics
		&& Its->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics && Read<bool>(Drawn, TEXT("Shut")), TEXT("and each is on again where the match turned it on, by another Actor or by what it was"));
	Match->Stop();
	for (AActor* One : Made) One->Destroy();
}

namespace
{
	// A lid whose graph makes it narrow 30 ticks in, keeps how big it was, and moves its other box up by its height
	UClass* Narrows()
	{
		FFlowDrawing Drawn(TEXT("BP_Narrows"), ASimulatedActor::StaticClass());
		USimpleConstructionScript* Parts = Drawn.Blueprint->SimpleConstructionScript;
		auto Box = [&](const TCHAR* Name, const FVector& At)
		{
			USCS_Node* Node = Parts->CreateNode(UBoxComponent::StaticClass(), Name);
			UBoxComponent* Is = CastChecked<UBoxComponent>(Node->ComponentTemplate);
			Is->SetBoxExtent(FVector(100, 100, 10));
			Is->SetRelativeLocation(At);
			Is->SetCollisionProfileName(TEXT("BlockAllDynamic"));
			return Node;
		};
		USCS_Node* Rim = Box(TEXT("Rim"), FVector::ZeroVector);
		Parts->AddNode(Rim);
		Rim->AddChildNode(Box(TEXT("The Step"), FVector(300, 0, 0)));
		USCS_Node* Body = Parts->CreateNode(UPurrBodyComponent::StaticClass(), TEXT("Body"));
		CastChecked<UPurrBodyComponent>(Body->ComponentTemplate)->Type = EPurrBodyType::Kinematic;
		Parts->AddNode(Body);
		Drawn.Variable(TEXT("Ticks"), FDrawing::Type(S::PC_Int));
		Drawn.Variable(TEXT("Was"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
		Drawn.Compile();
		auto Its = [&Drawn](const TCHAR* Of, UClass* Class, const TCHAR* Function)
		{
			UEdGraphNode* Node = Drawn.Call(Class, Function);
			Drawn.Wire(Drawn.Get(Of), Of, Node, TEXT("self"));
			return Node;
		};
		Drawn.From(Drawn.Event(TEXT("SimulatedTick")));
		Drawn.Grow(TEXT("Ticks"));
		Drawn.When(TEXT("Ticks"), 30);
		Drawn.Keep(TEXT("Was"), Its(TEXT("Rim"), UBoxComponent::StaticClass(), TEXT("GetUnscaledBoxExtent")));
		Drawn.Say(Drawn.Do(Its(TEXT("Rim"), UBoxComponent::StaticClass(), TEXT("SetBoxExtent"))), TEXT("InBoxExtent"), TEXT("20,20,10"));
		Drawn.Say(Drawn.Do(Its(TEXT("The Step"), USceneComponent::StaticClass(), TEXT("K2_SetRelativeLocation"))), TEXT("NewLocation"), TEXT("300,0,-200"));
		return Drawn.Compile();
	}
}

// A collision component sized and moved on its Actor by code (compiler/unreal/tests/collision-sizes), on an Actor as it was made,
// on one the level turned and scaled, and by a Blueprint's graph: what the match meets, and what this machine's components show
void CheckSizes(UPurrMatch* Match, UWorld* World)
{
	TArray<AActor*> Made;
	AStretcher* Plain = World->SpawnActor<AStretcher>(FVector(0, 0, 3000), FRotator::ZeroRotator);
	FActorSpawnParameters How;
	How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStretcher* Turned = World->SpawnActor<AStretcher>(AStretcher::StaticClass(), FTransform(FRotator(0, 90, 0), FVector(0, 5000, 3000), FVector(2)), How);
	Turned->bGrows = false;
	ADucker* Ducks = World->SpawnActor<ADucker>(FVector(5000, 0, 3000), FRotator::ZeroRotator);
	Ducks->Other = Plain;
	AHatchway* Hatch = World->SpawnActor<AHatchway>(FVector(5000, 5000, 3000), FRotator::ZeroRotator);
	AActor* Drawn = World->SpawnActor<AActor>(Narrows(), FVector(0, -5000, 3000), FRotator::ZeroRotator);
	auto Falls = [&](double X)
	{
		AFaller* One = World->SpawnActor<AFaller>(FVector(X, -5000, 3061), FRotator::ZeroRotator);
		One->Named = FString::Printf(TEXT("sized %d"), Made.Num());
		Made.Add(One);
		return One;
	};
	const AFaller* Mid = Falls(0), * Edge = Falls(80), * Far = Falls(300);
	Made.Append({ Plain, Turned, Ducks, Hatch, Drawn });
	UBoxComponent* Rim = nullptr, * Step = nullptr;
	TInlineComponentArray<UBoxComponent*> Boxes(Drawn);
	for (UBoxComponent* One : Boxes) (One->GetName().Contains(TEXT("Rim")) ? Rim : Step) = One;
	Check(Rim && Step && FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose code sizes its collision components and moves them builds"));
	auto Until = [&](int32 Tick)
	{
		for (int32 Frame = 0; Frame < 400 && Plain->Ticks < Tick; Frame++) Match->Advance(1 / 60.0f);
	};
	auto Saw = [](const AStretcher* One, const FVector& What) { return One->Seen.Equals(What, 1); };
	Until(4);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      at 4: %s, and %s"), *Plain->Seen.ToString(), *Turned->Seen.ToString());
	Check(Saw(Plain, FVector(90, 110, 10)) && Saw(Turned, FVector(180, 20, 219)), TEXT("each shape is met where the level has it, on a turned and scaled Actor too"));
	Until(9);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      at 9: %s, and %s"), *Plain->Seen.ToString(), *Turned->Seen.ToString());
	Check(Saw(Plain, FVector(210, 180, -1000)) && Saw(Turned, FVector(420, 366, 359)), TEXT("and by the size and the place code gives it, with what's attached to it"));
	Check(Plain->Deck->GetUnscaledBoxExtent().Equals(FVector(150, 200, 20)) && Plain->Ball->GetUnscaledSphereRadius() == 60 && Plain->Pill->GetUnscaledCapsuleRadius() == 30 && Plain->Pill->GetUnscaledCapsuleHalfHeight() == 30
		&& Plain->Ball->GetRelativeLocation().Equals(FVector(0, 0, 150)) && Turned->Ball->GetRelativeLocation().Equals(FVector(0, 0, 150)), TEXT("as this machine's components show"));
	Check(Hatch->Lid->GetUnscaledBoxExtent().Equals(FVector(50, 50, 40)) && Hatch->Lid->GetRelativeLocation().Equals(FVector(300, 0, 0)), TEXT("and those of one sized as it spawned"));
	Check(Ducks->Capsule->GetUnscaledCapsuleHalfHeight() == 80, TEXT("a capsule shows how tall it is"));
	Until(25);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      at 25: %s"), *Plain->Seen.ToString());
	Check(Saw(Plain, FVector(320, 266, 319)) && Mid->GetActorLocation().Z > 3050 && Edge->GetActorLocation().Z > 3050 && Far->GetActorLocation().Z > 3050, TEXT("an Actor given another scale keeps to both"));
	Until(60);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      at 60: mid %.0f, edge %.0f, far %.0f"), Mid->GetActorLocation().Z, Edge->GetActorLocation().Z, Far->GetActorLocation().Z);
	Check(Mid->GetActorLocation().Z > 3050 && Edge->GetActorLocation().Z < 3000 && Far->GetActorLocation().Z < 3000, TEXT("a Blueprint's Set Box Extent lets fall what stood on the edge, and its Set Relative Location what stood on the step"));
	Check(Read<FVector>(Drawn, TEXT("Was")).Equals(FVector(100, 100, 10)) && Rim->GetUnscaledBoxExtent().Equals(FVector(20, 20, 10)) && Step->GetRelativeLocation().Equals(FVector(300, 0, -200)), TEXT("and both show it"));
	Match->Stop();
	for (AActor* One : Made) One->Destroy();
}
