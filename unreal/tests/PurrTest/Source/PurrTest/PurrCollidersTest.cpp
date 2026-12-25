// Set Collision Enabled of one component of an Actor's (compiler/unreal/tests/collision-enabled): the level's own Actors, baked
// with a box for each component the code names, what this machine shows of each, and a Blueprint's own by its graph

#include "Components/BoxComponent.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "PurrBody.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "collision-enabled/Gate.h"

namespace
{
	// A trapdoor whose graph opens it 30 ticks in, keeps what it was, and shuts it again when it is open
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
		Drawn.Compile();
		auto Its = [&Drawn](const TCHAR* Function)
		{
			UEdGraphNode* Node = Drawn.Call(UPrimitiveComponent::StaticClass(), Function);
			Drawn.Wire(Drawn.Get(TEXT("The Lid")), TEXT("The Lid"), Node, TEXT("self"));
			return Node;
		};
		Drawn.From(Drawn.Event(TEXT("SimulatedTick")));
		Drawn.Grow(TEXT("Ticks"));
		Drawn.Keep(TEXT("Shut"), Its(TEXT("K2_IsCollisionEnabled")));
		UEdGraphNode* First = Drawn.When(TEXT("Ticks"), 30);
		Drawn.Keep(TEXT("Was"), Its(TEXT("GetCollisionEnabled")));
		Drawn.Say(Drawn.Do(Its(TEXT("SetCollisionEnabled"))), TEXT("NewType"), TEXT("NoCollision"));
		Drawn.From(First, TEXT("else"));
		Drawn.When(TEXT("Ticks"), 90);
		Drawn.Wire(Drawn.Get(TEXT("Was")), TEXT("Was"), Drawn.Do(Its(TEXT("SetCollisionEnabled"))), TEXT("NewType"));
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
	const bool bStood = Left->GetActorLocation().Z > 550 && Right->GetActorLocation().Z > 550 && Rim->GetActorLocation().Z > 550 && Lid->GetActorLocation().Z > 550;
	Check(bStood && Under->GetActorLocation().Z < 480, TEXT("each stands on its own box, and falls past one that went as it spawned"));
	Check(Hatch->Lid->GetCollisionEnabled() == ECollisionEnabled::NoCollision, TEXT("which this machine's component shows too"));
	Until(50);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      at 50: left %.0f, right %.0f, rim %.0f, lid %.0f"), Left->GetActorLocation().Z, Right->GetActorLocation().Z, Rim->GetActorLocation().Z, Lid->GetActorLocation().Z);
	Check(Left->GetActorLocation().Z > 550 && Right->GetActorLocation().Z < 530, TEXT("one half of a bridge turned off lets through what stood on it, and the other holds"));
	Check(Bridge->Rights[0]->GetCollisionEnabled() == ECollisionEnabled::NoCollision && Bridge->Left->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics
		&& Bridge->Eye->GetCollisionEnabled() == ECollisionEnabled::QueryOnly, TEXT("as this machine's components say, each its own"));
	Check(Rim->GetActorLocation().Z > 550 && Lid->GetActorLocation().Z < 530 && !Read<bool>(Drawn, TEXT("Shut")) && Its->GetCollisionEnabled() == ECollisionEnabled::NoCollision,
		TEXT("a Blueprint's Set Collision Enabled does as much, and its Is Collision Enabled says so"));
	Until(72);
	Check(Bridge->Left->GetCollisionEnabled() == ECollisionEnabled::PhysicsOnly, TEXT("Physics Only is shown as it is"));
	Until(110);
	Check(Bridge->Left->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics && Bridge->Rights[0]->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics
		&& Its->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics && Read<bool>(Drawn, TEXT("Shut")), TEXT("and each is on again where the match turned it on, by another Actor or by what it was"));
	Match->Stop();
	for (AActor* One : Made) One->Destroy();
}
