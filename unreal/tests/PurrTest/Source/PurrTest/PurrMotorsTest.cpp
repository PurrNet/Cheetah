// A Physics Constraint's motors move in the match what they move in Unreal: each held Actor is made twice, simulated by
// Unreal in a world of its own and by the match

#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "PhysicsEngine/PhysicsConstraintActor.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "PurrBody.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"

namespace
{
	constexpr int32 DrivenFor = 180, DrivenEarly = 24; // Ticks: at rest or at its speed, and on its way

	// Linear X, Y, Z and then Twist, Swing 2 and Swing 1, which are about x, y and z: what is free
	struct FMotorRig
	{
		const TCHAR* Says;
		bool bFree[6];
		FRotator Turned; // The constraint's
		bool bFalls, bPair;
		TFunction<void(FConstraintInstance&)> Set;
	};

	void Drive(FConstraintDrive& One, float Stiffness, float Damping, float Most = 0)
	{
		One.bEnablePositionDrive = Stiffness > 0;
		One.bEnableVelocityDrive = Damping > 0;
		One.Stiffness = Stiffness;
		One.Damping = Damping;
		One.MaxForce = Most;
	}

	const TArray<FMotorRig>& Motors()
	{
		static const FRotator Straight = FRotator::ZeroRotator;
		static const TArray<FMotorRig> All =
		{
			{ TEXT("a slider pulled to its place"), { true }, FRotator(0, 30, 0), false, false, [](FConstraintInstance& Is)
			{
				Drive(Is.ProfileInstance.LinearDrive.XDrive, 50, 10);
				Is.ProfileInstance.LinearDrive.PositionTarget = FVector(100, 0, 0);
			} },
			{ TEXT("a lift that sags by its weight, its spring one of force"), { false, false, true }, Straight, true, false, [](FConstraintInstance& Is)
			{
				Drive(Is.ProfileInstance.LinearDrive.ZDrive, 2000, 400);
				Is.ProfileInstance.LinearDrive.PositionTarget = FVector(0, 0, 50);
				Is.ProfileInstance.LinearDrive.bAccelerationMode = false;
			} },
			{ TEXT("a slider that speeds up by its Max Force"), { false, true }, Straight, false, false, [](FConstraintInstance& Is)
			{
				Drive(Is.ProfileInstance.LinearDrive.YDrive, 0, 1000, 60);
				Is.ProfileInstance.LinearDrive.VelocityTarget = FVector(0, -100, 0);
			} },
			{ TEXT("a wheel that turns by Twist"), { false, false, false, true }, Straight, false, false, [](FConstraintInstance& Is)
			{
				Is.ProfileInstance.AngularDrive.AngularDriveMode = EAngularDriveMode::TwistAndSwing;
				Drive(Is.ProfileInstance.AngularDrive.TwistDrive, 0, 2);
				Is.ProfileInstance.AngularDrive.AngularVelocityTarget = FVector(0.25, 0, 0);
			} },
			{ TEXT("a hatch that opens by Swing 2"), { false, false, false, false, true }, Straight, false, false, [](FConstraintInstance& Is)
			{
				Is.ProfileInstance.AngularDrive.AngularDriveMode = EAngularDriveMode::TwistAndSwing;
				Drive(Is.ProfileInstance.AngularDrive.SwingDrive, 40, 8);
				Is.ProfileInstance.AngularDrive.OrientationTarget = FRotator(35, 0, 0);
			} },
			{ TEXT("a door that opens by Swing 1"), { false, false, false, false, false, true }, FRotator(0, 20, 0), false, false, [](FConstraintInstance& Is)
			{
				Is.ProfileInstance.AngularDrive.AngularDriveMode = EAngularDriveMode::TwistAndSwing;
				Drive(Is.ProfileInstance.AngularDrive.SwingDrive, 40, 8);
				Is.ProfileInstance.AngularDrive.OrientationTarget = FRotator(0, 35, 0);
			} },
			{ TEXT("a ball turned to a pose by SLERP"), { false, false, false, true, true, true }, FRotator(10, 20, 30), false, false, [](FConstraintInstance& Is)
			{
				Is.ProfileInstance.AngularDrive.AngularDriveMode = EAngularDriveMode::SLERP;
				Drive(Is.ProfileInstance.AngularDrive.SlerpDrive, 40, 8);
				Is.ProfileInstance.AngularDrive.OrientationTarget = FRotator(20, 30, 40);
			} },
			{ TEXT("a ball that spins by SLERP"), { false, false, false, true, true, true }, FRotator(10, 20, 30), false, false, [](FConstraintInstance& Is)
			{
				Is.ProfileInstance.AngularDrive.AngularDriveMode = EAngularDriveMode::SLERP;
				Drive(Is.ProfileInstance.AngularDrive.SlerpDrive, 0, 8);
				Is.ProfileInstance.AngularDrive.AngularVelocityTarget = FVector(0.05, 0.1, -0.15);
			} },
			{ TEXT("a ball held in its swing as it twists"), { false, false, false, true, true, true }, FRotator(0, 0, 90), false, false, [](FConstraintInstance& Is)
			{
				Is.ProfileInstance.AngularDrive.AngularDriveMode = EAngularDriveMode::TwistAndSwing;
				Drive(Is.ProfileInstance.AngularDrive.SwingDrive, 40, 8);
				Drive(Is.ProfileInstance.AngularDrive.TwistDrive, 0, 4);
				Is.ProfileInstance.AngularDrive.OrientationTarget = FRotator(20, 0, 0);
				Is.ProfileInstance.AngularDrive.AngularVelocityTarget = FVector(-0.05, 0, 0); // Past a quarter turn Unreal's swing pushes away from its target
			} },
			{ TEXT("two Actors pushed apart"), { true }, Straight, false, true, [](FConstraintInstance& Is)
			{
				Drive(Is.ProfileInstance.LinearDrive.XDrive, 50, 10);
				Is.ProfileInstance.LinearDrive.PositionTarget = FVector(-60, 0, 0);
			} },
			{ TEXT("a hinge by SLERP, which Unreal turns nothing by"), { false, false, false, true }, Straight, false, false, [](FConstraintInstance& Is)
			{
				Is.ProfileInstance.AngularDrive.AngularDriveMode = EAngularDriveMode::SLERP;
				Drive(Is.ProfileInstance.AngularDrive.SlerpDrive, 40, 8);
				Is.ProfileInstance.AngularDrive.OrientationTarget = FRotator(0, 0, 40);
			} },
		};
		return All;
	}

	// What each rig holds, its first and where it has one its second, made by `Put`
	void MakeMotors(UWorld* World, TFunctionRef<AActor*(FVector, bool)> Put, TArray<AActor*>& Held, TArray<AActor*>& Constraints)
	{
		const TArray<FMotorRig>& All = Motors();
		for (int32 k = 0; k < All.Num(); k++)
		{
			const FMotorRig& Rig = All[k];
			const FVector At(0, k * 1000, 500);
			AActor* First = Put(At + FVector(Rig.bPair ? 80 : 0, 0, 0), Rig.bFalls);
			AActor* Second = Rig.bPair ? Put(At - FVector(80, 0, 0), Rig.bFalls) : nullptr;
			APhysicsConstraintActor* Joint = World->SpawnActorDeferred<APhysicsConstraintActor>(APhysicsConstraintActor::StaticClass(), FTransform(Rig.Turned, At));
			UPhysicsConstraintComponent* Is = Joint->GetConstraintComp();
			FConstraintInstance& Of = Is->ConstraintInstance;
			const auto Moves = [&Rig](int32 Axis) { return Rig.bFree[Axis] ? LCM_Free : LCM_Locked; };
			const auto Turns = [&Rig](int32 Axis) { return Rig.bFree[Axis] ? ACM_Free : ACM_Locked; };
			Of.SetLinearLimits(Moves(0), Moves(1), Moves(2), 0);
			Of.SetAngularTwistLimit(Turns(3), 0);
			Of.SetAngularSwing2Limit(Turns(4), 0);
			Of.SetAngularSwing1Limit(Turns(5), 0);
			Rig.Set(Of);
			Is->ConstraintActor1 = First;
			Is->ConstraintActor2 = Second;
			Joint->FinishSpawning(FTransform(Rig.Turned, At));
			Held.Add(First);
			if (Second)
			{
				Held.Add(Second);
			}
			Constraints.Add(Joint);
		}
	}

	TArray<FTransform> Places(const TArray<AActor*>& Of)
	{
		TArray<FTransform> Out;
		for (const AActor* One : Of) Out.Add(One->GetActorTransform());
		return Out;
	}

	void MovedByUnreal(TArray<FTransform>& Early, TArray<FTransform>& Late)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		World->GetWorldSettings()->NotifyBeginPlay();
		World->GetWorldSettings()->NotifyMatchStarted();
		TArray<AActor*> Held, Constraints;
		MakeMotors(World, [World](FVector At, bool bFalls)
		{
			AActor* Made = World->SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
			UBoxComponent* Box = NewObject<UBoxComponent>(Made);
			Box->SetBoxExtent(FVector(50, 40, 30));
			Box->SetCollisionProfileName(TEXT("PhysicsActor"));
			Made->SetRootComponent(Box);
			Box->SetWorldLocation(At);
			Box->RegisterComponent();
			Box->SetMassOverrideInKg(NAME_None, 20);
			Box->SetEnableGravity(bFalls);
			Box->SetAngularDamping(0);
			Box->SetLinearDamping(0);
			Box->SetSimulatePhysics(true);
			return Made;
		}, Held, Constraints);
		for (int32 Tick = 1; Tick <= DrivenFor; Tick++)
		{
			GFrameCounter++;
			World->Tick(LEVELTICK_All, 1 / 60.0f);
			if (Tick == DrivenEarly - 1) Early = Places(Held); // The match shows the tick before its newest
			if (Tick == DrivenFor - 1) Late = Places(Held);
		}
		for (AActor* One : FActorRange(World)) One->RouteEndPlay(EEndPlayReason::LevelTransition);
		World->DestroyWorld(true);
		World->SetPhysicsScene(nullptr);
		GEngine->DestroyWorldContext(World);
	}

	UClass* Driven(const TCHAR* Name, bool bFalls)
	{
		FDrawing Drawn(Name, ASimulatedActor::StaticClass());
		USimpleConstructionScript* Parts = Drawn.Blueprint->SimpleConstructionScript;
		USCS_Node* Box = Parts->CreateNode(UBoxComponent::StaticClass(), TEXT("Box"));
		CastChecked<UBoxComponent>(Box->ComponentTemplate)->SetBoxExtent(FVector(50, 40, 30));
		CastChecked<UBoxComponent>(Box->ComponentTemplate)->SetCollisionProfileName(TEXT("PhysicsActor"));
		Parts->AddNode(Box);
		USCS_Node* Body = Parts->CreateNode(UPurrBodyComponent::StaticClass(), TEXT("Body"));
		UPurrBodyComponent* Is = CastChecked<UPurrBodyComponent>(Body->ComponentTemplate);
		Is->Mass = 20;
		Is->GravityScale = bFalls ? 1 : 0;
		Is->LinearDamping = Is->AngularDamping = 0;
		Parts->AddNode(Body);
		return Drawn.Compile();
	}
}

void CheckMotors(UPurrMatch* Match, UWorld* World)
{
	TArray<FTransform> Unreals[2];
	MovedByUnreal(Unreals[0], Unreals[1]);
	UClass* Classes[] = { Driven(TEXT("BP_Driven"), false), Driven(TEXT("BP_DrivenDown"), true) };
	TArray<AActor*> Held, Constraints;
	MakeMotors(World, [&](FVector At, bool bFalls) { return World->SpawnActor<ASimulatedActor>(Classes[bFalls], At, FRotator::ZeroRotator); }, Held, Constraints);
	const TArray<FTransform> Began = Places(Held);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose Physics Constraints have motors builds"));
	TArray<FTransform> Ours[2];
	for (int32 Frame = 0; Frame < 600 && Match->GetTick() < DrivenFor; Frame++)
	{
		Match->Advance(1 / 60.0f);
		if (Match->GetTick() <= DrivenEarly) Ours[0] = Places(Held);
	}
	Ours[1] = Places(Held);
	int32 One = 0;
	for (const FMotorRig& Rig : Motors())
	{
		for (int32 k = 0; k < (Rig.bPair ? 2 : 1); k++, One++)
		{
			bool bSame = true;
			for (int32 When = 0; When < 2; When++)
			{
				const FTransform& A = Unreals[When][One], &B = Ours[When][One];
				const double Off = FVector::Dist(A.GetLocation(), B.GetLocation()), Aside = FMath::RadiansToDegrees(A.GetRotation().AngularDistance(B.GetRotation()));
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s, %s: %s %s in Unreal, %s %s in the match: %.2f cm and %.2f degrees apart"), Rig.Says, When ? TEXT("late") : TEXT("early"), *(A.GetLocation() - Began[One].GetLocation()).ToString(),
					*A.Rotator().ToString(), *(B.GetLocation() - Began[One].GetLocation()).ToString(), *B.Rotator().ToString(), Off, Aside);
				bSame &= Off < 2 && Aside < 4; // The one that spins about no axis of its own is 3 off: Unreal leaves out what its spin does to it
			}
			Check(bSame, *FString::Printf(TEXT("%s, as Unreal's own is"), Rig.Says));
		}
	}
	Match->Stop();
	Held.Append(Constraints);
	for (AActor* Gone : Held) Gone->Destroy();
}
