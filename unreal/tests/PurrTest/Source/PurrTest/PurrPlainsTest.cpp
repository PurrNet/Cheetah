// An Actor of the level whose class isn't simulated comes into the match as a simulated one's code reads a UPROPERTY that
// points at it: a Target Point, a mesh dragged in. In C++ and in a graph; and it's the level's own again once the match ends

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Kismet/KismetMathLibrary.h"
#include "PurrAttachedTest.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"

namespace
{
	AStaticMeshActor* Cube(UWorld* World, const FVector& At)
	{
		AStaticMeshActor* One = World->SpawnActor<AStaticMeshActor>(At, FRotator::ZeroRotator); // Static, as one dragged in is
		One->SetMobility(EComponentMobility::Movable);
		One->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		One->SetMobility(EComponentMobility::Static);
		return One;
	}

	ATargetPoint* Point(UWorld* World, const FVector& At)
	{
		return World->SpawnActor<ATargetPoint>(At, FRotator::ZeroRotator);
	}

	void Coded(UPurrMatch* Match, UWorld* World)
	{
		AStaticMeshActor *const Lift = Cube(World, FVector(1000, 0, 0)), *const Lamp = Cube(World, FVector(0, 3000, 0));
		Lift->Tags.Add(TEXT("Lifts"));
		AStaticMeshActor* const Load = Cube(World, FVector(1000, 0, 200)); // On it, and nothing points at that
		Load->AttachToActor(Lift, FAttachmentTransformRules::KeepWorldTransform);
		ATargetPoint *const Hook = Point(World, FVector(10, 20, 30)), *const First = Point(World, FVector(100, 0, 0)), *const Second = Point(World, FVector(200, 0, 0)), *const Stop = Point(World, FVector(1, 2, 3));
		AFerry* Winch = World->SpawnActor<AFerry>(FVector(0, -500, 0), FRotator::ZeroRotator);
		Winch->Hook = Hook;
		Winch->Lift = Lift;
		Winch->Path = { First, Second };
		Winch->Stop.At = Stop;
		Winch->Stop.Waits = 2;
		Winch->Lamp = Lamp;
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level where a simulated Actor points at a Target Point and a mesh builds"));
		bool bShown = true, bOn = false;
		int32 Shows = 0;
		const auto Until = [&](int32 Ticks)
		{
			for (int32 Frame = 0; Frame < 600 && Winch->Steps < Ticks; Frame++)
			{
				Match->Advance(1 / 60.0f);
				if (Winch->Steps > 2 && Winch->Steps < 27)
				{
					Shows++;
					bShown &= Lift->GetActorLocation().Equals(Winch->Lifted, 0.1);
				}
				bOn |= Winch->Steps > 29 && Winch->Steps < 38 && Winch->GetAttachParentActor() == Lift;
			}
		};
		Until(27);
		Check(Winch->Hooked.Equals(FVector(10, 20, 30), 0.01), TEXT("simulated code reads where a Target Point is"));
		Check(FMath::IsNearlyEqual(Winch->Along, 300, 0.01) && Winch->Stops.Equals(FVector(2, 4, 6), 0.01), TEXT("...those an array has, and one in a struct"));
		Check(Winch->bTagged, TEXT("...and a mesh's tags"));
		Check(!Winch->bSimulated, TEXT("Cast<ASimulatedActor> of one is null"));
		Check(bShown && Shows > 10 && Lift->GetActorLocation().Equals(FVector(1000, 0, 400), 0.1) && FMath::IsNearlyEqual(Lift->GetActorRotation().Yaw, 90, 0.1),
			*FString::Printf(TEXT("a mesh the match moves is moved in Unreal: %s"), *Lift->GetActorLocation().ToString()));
		Check(Winch->bHitFirst && !Winch->bHitWhereItWas && Winch->bHitWhereItIs, *FString::Printf(TEXT("...with its collision, which it leaves none of behind: %d %d %d"), Winch->bHitFirst, Winch->bHitWhereItWas, Winch->bHitWhereItIs));
		Check(Winch->bLoadFirst && !Winch->bLoadWhereItWas && Winch->bLoadWhereItIs && Load->GetActorLocation().Equals(FVector(1000, 0, 600), 0.1) && Load->GetAttachParentActor() == Lift,
			*FString::Printf(TEXT("what's attached to one goes with it, with its collision too: %d %d %d, %s"), Winch->bLoadFirst, Winch->bLoadWhereItWas, Winch->bLoadWhereItIs, *Load->GetActorLocation().ToString()));
		Check(Winch->Hook == Hook && Winch->Lift == Lift && Winch->Path.Num() == 2 && Winch->Path[1] == Second && Winch->Stop.At == Stop && Winch->Lamp == Lamp, TEXT("what points at them still does on this machine"));
		Check(Lamp->GetActorLocation().Equals(FVector(0, 3000, 0)) && Lamp->GetRootComponent()->Mobility == EComponentMobility::Static, TEXT("one no simulated code reads is left alone"));
		Until(38);
		Check(bOn && Winch->GetActorLocation().Equals(FVector(0, -400, 0), 0.1), *FString::Printf(TEXT("a simulated Actor is attached to one, and goes with it: %s"), *Winch->GetActorLocation().ToString()));
		Until(44);
		Check(Hook->GetAttachParentActor() == Winch && Hook->GetActorLocation().Equals(Winch->GetActorLocation(), 0.1), TEXT("...and one to a simulated Actor"));
		const TWeakObjectPtr<AActor> Went = Second;
		Winch->SendCommand<&AFerry::Tell>(Stop);
		Until(55);
		Check(!Went.IsValid() && Winch->Left == 1, *FString::Printf(TEXT("one the match destroys is gone from the level: %d"), Winch->Left));
		Check(Winch->Told == Stop, TEXT("a command takes one"));
		Match->Stop();
		for (AActor* One : TArray<AActor*>{ Winch, Load, Lift, Lamp, Hook, First, Stop }) One->Destroy();
	}

	void Drawn(UPurrMatch* Match, UWorld* World)
	{
		FFlowDrawing On(TEXT("BP_Aimer"), ASimulatedActor::StaticClass());
		On.Variable(TEXT("Ticks"), FDrawing::Type(S::PC_Int));
		On.Variable(TEXT("Spot"), FDrawing::Type(S::PC_Object, AActor::StaticClass()));
		On.Variable(TEXT("Moves"), FDrawing::Type(S::PC_Object, AStaticMeshActor::StaticClass()));
		On.Variable(TEXT("Where"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
		On.Compile();
		On.From(On.Event(TEXT("SimulatedTick")));
		On.Grow(TEXT("Ticks"));
		UEdGraphNode* At = On.Call(AActor::StaticClass(), TEXT("K2_GetActorLocation"));
		On.Wire(On.Get(TEXT("Spot")), TEXT("Spot"), At, TEXT("self"));
		On.Keep(TEXT("Where"), At);
		UEdGraphNode* Put = On.Do(On.Call(AActor::StaticClass(), TEXT("K2_SetActorLocation")));
		On.Wire(On.Get(TEXT("Moves")), TEXT("Moves"), Put, TEXT("self"));
		On.Say(Put, TEXT("NewLocation"), TEXT("700, 800, 900"));

		ATargetPoint* Spot = Point(World, FVector(5, 6, 7));
		AStaticMeshActor* Moves = Cube(World, FVector(0, 2000, 0));
		AActor* Aimer = World->SpawnActor<AActor>(On.Compile());
		const auto Set = [Aimer](const TCHAR* Name, AActor* To)
		{
			const FObjectProperty* Property = CastFieldChecked<FObjectProperty>(Aimer->GetClass()->FindPropertyByName(Name));
			Property->SetObjectPropertyValue_InContainer(Aimer, To);
		};
		Set(TEXT("Spot"), Spot);
		Set(TEXT("Moves"), Moves);
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph that reads variables of the types Actor and Static Mesh Actor builds"));
		for (int32 Frame = 0; Frame < 60 && Read<int32>(Aimer, TEXT("Ticks")) < 5; Frame++) Match->Advance(1 / 60.0f);
		Check(Read<FVector>(Aimer, TEXT("Where")).Equals(FVector(5, 6, 7), 0.01), TEXT("...reads where one is"));
		Check(Moves->GetActorLocation().Equals(FVector(700, 800, 900), 0.1), TEXT("...and moves the other"));
		Match->Stop();
		for (AActor* One : TArray<AActor*>{ Aimer, Spot, Moves }) One->Destroy();
	}
}

void CheckPlains(UPurrMatch* Match, UWorld* World)
{
	Coded(Match, World);
	Drawn(Match, World);
}
