// Where an Actor's components are, in simulated code (compiler/unreal/tests/component-places): a gate the code turns on its
// hinge, on an Actor as it was made, on one the level turned and scaled and on one the code spawns, and a Blueprint's own

#include "Camera/CameraComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "PurrBody.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "collision-enabled/Gate.h"
#include "component-places/HingedGate.h"

namespace
{
	// An arm whose graph turns it a quarter 30 ticks in, with a cylinder on it, whose shape is a hull, and keeps where its tip is
	UClass* Swings()
	{
		FFlowDrawing Drawn(TEXT("BP_PlacedArm"), ASimulatedActor::StaticClass());
		USimpleConstructionScript* Parts = Drawn.Blueprint->SimpleConstructionScript;
		USCS_Node* Arm = Parts->CreateNode(USceneComponent::StaticClass(), TEXT("The Arm"));
		CastChecked<USceneComponent>(Arm->ComponentTemplate)->SetRelativeLocation(FVector(0, 0, 100));
		USCS_Node* Drum = Parts->CreateNode(UStaticMeshComponent::StaticClass(), TEXT("Drum"));
		UStaticMeshComponent* Is = CastChecked<UStaticMeshComponent>(Drum->ComponentTemplate);
		UStaticMesh* Mesh = DuplicateObject<UStaticMesh>(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")), GetTransientPackage(), TEXT("PlacedDrum"));
		UStaticMeshSocket* Socket = NewObject<UStaticMeshSocket>(Mesh);
		Socket->SocketName = TEXT("Side");
		Socket->RelativeLocation = FVector(10, 0, 0);
		Mesh->AddSocket(Socket);
		Is->SetStaticMesh(Mesh);
		Is->SetRelativeLocation(FVector(300, 0, 0));
		Is->SetRelativeScale3D(FVector(2, 2, 0.2));
		Is->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		USCS_Node* Tip = Parts->CreateNode(UArrowComponent::StaticClass(), TEXT("Tip"));
		CastChecked<USceneComponent>(Tip->ComponentTemplate)->SetRelativeLocation(FVector(50, 0, 0));
		USCS_Node* Nub = Parts->CreateNode(USceneComponent::StaticClass(), TEXT("Nub"));
		CastChecked<USceneComponent>(Nub->ComponentTemplate)->SetRelativeLocation(FVector(5, 0, 0));
		Nub->AttachToName = TEXT("Side");
		USCS_Node* Root = Parts->CreateNode(USceneComponent::StaticClass(), TEXT("Base"));
		Parts->AddNode(Root);
		Root->AddChildNode(Arm);
		Arm->AddChildNode(Drum);
		Drum->AddChildNode(Tip);
		Drum->AddChildNode(Nub);
		USCS_Node* Body = Parts->CreateNode(UPurrBodyComponent::StaticClass(), TEXT("Body"));
		CastChecked<UPurrBodyComponent>(Body->ComponentTemplate)->Type = EPurrBodyType::Kinematic;
		Parts->AddNode(Body);
		Drawn.Variable(TEXT("Ticks"), FDrawing::Type(S::PC_Int));
		Drawn.Variable(TEXT("Was"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
		Drawn.Variable(TEXT("Now"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
		Drawn.Variable(TEXT("Side"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
		Drawn.Variable(TEXT("Faces"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
		Drawn.Compile();
		auto Its = [&Drawn](const TCHAR* Of, const TCHAR* Function)
		{
			UEdGraphNode* Node = Drawn.Call(USceneComponent::StaticClass(), Function);
			Drawn.Wire(Drawn.Get(Of), Of, Node, TEXT("self"));
			return Node;
		};
		Drawn.From(Drawn.Event(TEXT("SimulatedTick")));
		Drawn.Grow(TEXT("Ticks"));
		Drawn.When(TEXT("Ticks"), 30);
		Drawn.Keep(TEXT("Was"), Its(TEXT("Tip"), TEXT("K2_GetComponentLocation")));
		Drawn.Say(Drawn.Do(Its(TEXT("The Arm"), TEXT("K2_AddLocalRotation"))), TEXT("DeltaRotation"), TEXT("0,90,0"));
		Drawn.Keep(TEXT("Now"), Its(TEXT("Tip"), TEXT("K2_GetComponentLocation")));
		Drawn.Keep(TEXT("Side"), Its(TEXT("Nub"), TEXT("K2_GetComponentLocation")));
		Drawn.Keep(TEXT("Faces"), Its(TEXT("Tip"), TEXT("GetForwardVector")));
		return Drawn.Compile();
	}
}

void CheckPlaces(UPurrMatch* Match, UWorld* World)
{
	TArray<AActor*> Made;
	FActorSpawnParameters How;
	How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AHingedGate* Plain = World->SpawnActor<AHingedGate>(FVector(0, 0, 3000), FRotator::ZeroRotator, How);
	AHingedGate* Turned = World->SpawnActor<AHingedGate>(AHingedGate::StaticClass(), FTransform(FRotator(0, 90, 0), FVector(0, 5000, 3000), FVector(2)), How);
	APlacer* Asks = World->SpawnActor<APlacer>(FVector(5000, 0, 3000), FRotator::ZeroRotator, How);
	Asks->Gate = Plain;
	Asks->Makes = AHingedGate::StaticClass();
	Asks->Eye->bUsePawnControlRotation = true;
	FDrawing Rides(TEXT("BP_PlacedRider"), ASimulatedActor::StaticClass());
	ASimulatedActor* Rider = World->SpawnActor<ASimulatedActor>(Rides.Compile(), FVector(100, 0, 3000), FRotator::ZeroRotator, How);
	Rider->SetActorLabel(TEXT("Rider"));
	Rider->AttachToComponent(Plain->Panel, FAttachmentTransformRules::KeepWorldTransform);
	AActor* Drawn = World->SpawnActor<AActor>(Swings(), FVector(0, -5000, 3000), FRotator::ZeroRotator, How);
	auto Falls = [&](const FVector& At)
	{
		AFaller* One = World->SpawnActor<AFaller>(At, FRotator::ZeroRotator, How);
		One->Named = FString::Printf(TEXT("placed %d"), Made.Num());
		Made.Add(One);
		return One;
	};
	const AFaller* Held = Falls(FVector(300, -5000, 3165)); // On the cylinder's top
	Made.Append({ Plain, Turned, Asks, Rider, Drawn });
	FListens Hears;
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose code asks where its components are, and moves them, builds"));
	Check(Hears.Said.Contains(TEXT("Eye turns as its player looks")) && Hears.Said.Contains(TEXT("Input::GetControlRotation()")), TEXT("a camera that turns as its player looks is said to be where it rests"));
	Check(Hears.Said.Contains(TEXT("Rider is attached to")) && Hears.Said.Contains(TEXT("which simulated code may move")), TEXT("and so is an Actor of the level on what code moves"));
	auto Until = [&](int32 Tick)
	{
		for (int32 Frame = 0; Frame < 400 && Plain->Ticks < Tick; Frame++) Match->Advance(1 / 60.0f);
	};
	Until(20);
	TSet<int32> Turns;
	for (int32 Frame = 0; Frame < 12; Frame++) // Several frames a tick
	{
		Match->Advance(1 / 480.0f);
		Turns.Add(FMath::RoundToInt(Plain->Hinge->GetRelativeRotation().Yaw * 100));
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d turns shown in 12 frames, at %.2f"), Turns.Num(), Plain->Hinge->GetRelativeRotation().Yaw);
	Check(Turns.Num() >= 8, TEXT("this machine shows a hinge turning smoothly between the match's ticks"));
	const double Rested = Held->GetActorLocation().Z;
	Until(50); // What it said at 49, which is shown a tick on
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      open: %s, bell %s, and turned %.0f, bell %s"), *Plain->Tops.ToString(), *Plain->Rang.ToString(), Turned->OnPanel, *Turned->Rang.ToString());
	Check(Plain->Tops.Equals(FVector(-1000, 50, -1000), 1) && Plain->OnPanel > 49 && Plain->Rang.Equals(FVector(100, 200, 50), 0.5), TEXT("what's met of a panel is where its hinge has turned it, and so is what's on it"));
	Check(FMath::IsNearlyEqual(Turned->OnPanel, 100, 1) && Turned->Rang.Equals(FVector(-400, 200, 100), 1), TEXT("on a turned and scaled Actor too"));
	const FVector Shown = Plain->Bell->GetComponentLocation() - Plain->GetActorLocation();
	Check(FMath::IsNearlyEqual(Shown.X, 100, 1) && Shown.Y > 190 && Shown.Y < 410, TEXT("and this machine's components are there"));
	const FVector Was = Read<FVector>(Drawn, TEXT("Was")) - Drawn->GetActorLocation(), Now = Read<FVector>(Drawn, TEXT("Now")) - Drawn->GetActorLocation();
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      tip %s, then %s facing %s, and the one on it %.0f, then %.0f"), *Was.ToString(), *Now.ToString(), *Read<FVector>(Drawn, TEXT("Faces")).ToString(), Rested, Held->GetActorLocation().Z);
	Check(Was.Equals(FVector(400, 0, 100), 0.5) && Now.Equals(FVector(0, 400, 100), 0.5) && Read<FVector>(Drawn, TEXT("Faces")).Equals(FVector(0, 1, 0), 0.01), TEXT("a Blueprint's graph asks where a component is, and turns what it's on"));
	Check((Read<FVector>(Drawn, TEXT("Side")) - Drawn->GetActorLocation()).Equals(FVector(0, 330, 100), 0.5), TEXT("one on a mesh's socket is where that is"));
	Check(Rested > 3140 && Held->GetActorLocation().Z < Rested - 30, TEXT("and what stood on a mesh that turned away falls"));
	Until(60);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      raised: %s, bell %s"), *Plain->Tops.ToString(), *Plain->Rang.ToString());
	Check(Plain->Tops.Equals(FVector(300, -1000, -1000), 1) && Plain->Rang.Equals(FVector(300, 0, 300), 0.5) && Plain->Hinge->GetRelativeLocation().Equals(FVector(100, 0, 100), 0.5), TEXT("a component is moved and scaled, with its Actor's own scale"));
	Until(66);
	const AHingedGate* New = Asks->Made;
	Check(New && New->Rang.Equals(FVector(300, 0, 300), 0.5) && New->Tops.Equals(FVector(300, -1000, -1000), 1) && New->Hinge->GetRelativeLocation().Equals(FVector(100, 0, 100), 0.5), TEXT("and one that code spawned has its own"));
	Match->Stop();
	for (AActor* One : Made) One->Destroy();
}
