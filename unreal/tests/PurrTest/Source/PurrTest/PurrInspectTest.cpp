// Details in Play: a Purr Body's and a Purr Wheel's settings are the match's, and what a change of can't reach the match is
// greyed

#include "Components/BoxComponent.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "InputActionValue.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "physics/Crate.h"
#include "wheels/Car.h"

namespace
{
	struct FInspecting
	{
		int32 Step = 0, Waited = 0;
		double Until = 0;
		FPurrPatience Starts;
	};

	// Changed as Details does
	template <typename TSet>
	void Type(UObject* Of, const TCHAR* Name, TSet Set)
	{
		FProperty* Property = Of->GetClass()->FindPropertyByName(Name);
		check(Property);
		Of->PreEditChange(Property);
		Set();
		FPropertyChangedEvent Event(Property, EPropertyChangeType::ValueSet);
		Event.MemberProperty = Property;
		Of->PostEditChangeProperty(Event);
	}

	bool Edits(const UObject* Of, const TCHAR* Name)
	{
		const FProperty* Property = Of->GetClass()->FindPropertyByName(Name);
		return Property && Of->CanEditChange(Property);
	}
}
DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPurrInspected, FAutomationTestBase*, Test, TSharedRef<FInspecting>, Its);

bool FPurrInspected::Update()
{
	UWorld* World = GEditor->PlayWorld;
	UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	const bool bRuns = Match && Match->IsRunning(), bLate = Its->Starts.IsOver(bRuns);
	if (!bRuns)
	{
		if (!Its->Step && !bLate) // Play begins a frame after it's asked for
		{
			return false;
		}
		Test->AddError(TEXT("no match to inspect"));
		return true;
	}
	const TActorIterator<ACrate> Crates(World);
	const TActorIterator<ACar> Cars(World);
	if (!Crates || !Cars)
	{
		Test->AddError(TEXT("the level's Actors aren't there"));
		return true;
	}
	ACrate* Crate = *Crates;
	ACar* Car = *Cars;
	UPurrBodyComponent* Body = Crate->Body;
	UPurrWheelComponent* Wheel = Car->FrontLeft;
	if (Its->Step == 0) // Its own code turns its gravity off at tick 61, and turns it
	{
		if (Crate->Ticks < 80 && !bLate)
		{
			return false;
		}
		Test->TestTrue(TEXT("the crate's match runs"), Crate->Ticks >= 80);
		GEditor->SelectNone(false, true);
		GEditor->SelectActor(Crate, true, true);
		Its->Until = FPlatformTime::Seconds() + 20;
		Its->Step++;
		return false;
	}
	const bool bFalls = Its->Step == 2; // Which takes the match's own time, and the rest only a few frames
	if (++Its->Waited < 10 || (bFalls && !FMath::IsNearlyEqual(Crate->GetActorLocation().Z, 50.0, 1.0) && FPlatformTime::Seconds() < Its->Until))
	{
		return false;
	}
	Its->Waited = 0;
	Its->Until = FPlatformTime::Seconds() + 20;
	const FString File = FPaths::ProjectSavedDir() / TEXT("inspected.purrrec");
	switch (Its->Step++)
	{
	case 1:
	{
		const FStructProperty* Turns = FindFProperty<FStructProperty>(UPurrBodyComponent::StaticClass(), TEXT("AngularVelocity"));
		Test->TestEqual(TEXT("a selected body's Details have what code made its gravity"), Body->GravityScale, 0.0f);
		Test->TestTrue(TEXT("and how fast it turns"), Turns && FMath::IsNearlyEqual(Turns->ContainerPtrToValuePtr<FVector>(Body)->Z, 90.0, 0.5));
		Test->TestTrue(FString::Printf(TEXT("its own Max Angular Velocity, and the project's of one with none: %f"), Body->MaxAngularVelocity), Body->bOverrideMaxAngularVelocity
			&& FMath::IsNearlyEqual(Body->MaxAngularVelocity, 1000.0f, 0.01f) && !Car->Body->bOverrideMaxAngularVelocity);
		Test->TestEqual(TEXT("nothing keeps the match from being changed"), Match->WhyFixed(), FString());
		Test->TestTrue(TEXT("a body's settings can be changed"), Edits(Body, TEXT("GravityScale")) && Edits(Body, TEXT("Mass")) && Edits(Crate->GetRootComponent(), TEXT("RelativeLocation")));
		Test->TestFalse(TEXT("its collision can't: the match took it as it was built"), Edits(Crate->GetRootComponent(), TEXT("BoxExtent")) || Edits(Crate->GetRootComponent(), TEXT("BodyInstance")));
		Type(Body, TEXT("GravityScale"), [Body] { Body->GravityScale = 1; });
		Type(Body, TEXT("Mass"), [Body] { Body->Mass = 40; });
		Type(Body, TEXT("MaxAngularVelocity"), [Body] { Body->MaxAngularVelocity = 45; });
		Type(Car->Body, TEXT("bLockYRotation"), [Car] { Car->Body->bLockYRotation = true; });
		Type(Body, TEXT("bLockXTranslation"), [Body] { Body->bLockXTranslation = true; });
		Type(Wheel, TEXT("SpringRate"), [Wheel] { Wheel->SpringRate = 50000; });
		Type(Wheel, TEXT("WheelRadius"), [Wheel] { Wheel->WheelRadius = 40; });
		Type(Wheel, TEXT("SuspensionMaxRaise"), [Wheel] { Wheel->SuspensionMaxRaise = 20; });
		return false;
	}
	case 2:
		Test->TestTrue(FString::Printf(TEXT("given its gravity back in Details, it falls: %s"), *Crate->GetActorLocation().ToString()), FMath::IsNearlyEqual(Crate->GetActorLocation().Z, 50.0, 1.0));
		Test->TestTrue(TEXT("what it weighs is the match's too"), Body->Mass == 40 && Body->GravityScale == 1);
		Test->TestTrue(FString::Printf(TEXT("and how fast it spins at most: %f"), Body->MaxAngularVelocity), Body->bOverrideMaxAngularVelocity && FMath::IsNearlyEqual(Body->MaxAngularVelocity, 45.0f, 0.01f));
		Test->TestTrue(TEXT("a lock of one that was built with locks"), Car->Body->bLockYRotation && Car->Body->bLockXRotation && !Car->Body->bLockZRotation);
		Test->TestFalse(TEXT("one of a body built with none is refused, and put back"), Body->bLockXTranslation);
		Test->TestTrue(FString::Printf(TEXT("a wheel's settings are the match's: %f, %f, %f"), Wheel->GetSpringRate(), Wheel->GetWheelRadius(), Wheel->GetSuspensionMaxRaise()),
			Wheel->GetSpringRate() == 50000 && FMath::IsNearlyEqual(Wheel->GetWheelRadius(), 40.0f, 0.01f) && FMath::IsNearlyEqual(Wheel->GetSuspensionMaxRaise(), 20.0f, 0.01f));
		Test->TestTrue(TEXT("its rest and its drop stay as they were"), FMath::IsNearlyEqual(Wheel->GetRestLocation().Z, -30.0, 0.01) && FMath::IsNearlyEqual(Wheel->GetSuspensionMaxDrop(), 10.0f, 0.01f));
		Type(Body, TEXT("Type"), [Body] { Body->Type = EPurrBodyType::Kinematic; });
		Type(Crate->GetRootComponent(), TEXT("RelativeLocation"), [Crate] { Crate->SetActorRelativeLocation(FVector(0, 0, 300)); });
		return false;
	case 3:
	{
		FString Why;
		Test->TestTrue(FString::Printf(TEXT("made Kinematic, it stays where it's put: %s"), *Crate->GetActorLocation().ToString()), Body->Type == EPurrBodyType::Kinematic && FMath::IsNearlyEqual(Crate->GetActorLocation().Z, 300.0, 0.1));
		Test->TestTrue(TEXT("a recording shows"), Match->SetPaused(true) && Match->SaveRecording(File) && Match->Replay(File, Why) && Match->ShowTick(Match->GetTravel().Last));
		return false;
	}
	case 4:
		Test->TestFalse(TEXT("while it does, no field of the match can be changed"), Edits(Car, TEXT("bQuiet")));
		Test->TestTrue(FString::Printf(TEXT("and why is said: %s"), *Match->WhyFixed()), Match->WhyFixed().StartsWith(TEXT("a recording is showing")));
		Test->TestFalse(TEXT("nor a body's, a wheel's or a place"), Edits(Body, TEXT("GravityScale")) || Edits(Wheel, TEXT("SpringRate")) || Edits(Crate->GetRootComponent(), TEXT("RelativeLocation")));
		Test->TestTrue(TEXT("and what's this machine's own can"), Edits(Crate, TEXT("CustomTimeDilation")));
		Match->EndReplay();
		return false;
	default:
		Test->TestTrue(TEXT("back in the match it all can"), Edits(Body, TEXT("GravityScale")) && Edits(Crate->GetRootComponent(), TEXT("RelativeLocation")) && Edits(Car, TEXT("bQuiet")) && Edits(Wheel, TEXT("SpringRate")));
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrInspectTest, "Purr.Inspect", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrInspectTest::RunTest(const FString&)
{
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	TestAction(TEXT("IA_Lift"), EInputActionValueType::Axis1D); // The project's code reads it
	AStaticMeshActor* Floor = Level->SpawnActor<AStaticMeshActor>(FVector(0, 0, -50), FRotator::ZeroRotator);
	Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Floor->SetActorScale3D(FVector(100, 100, 1));
	ACrate* Crate = Level->SpawnActor<ACrate>(FVector(0, 0, 100), FRotator::ZeroRotator);
	Crate->Body->bOverrideMaxAngularVelocity = true;
	Crate->Body->MaxAngularVelocity = 1000;
	ACar* Car = Level->SpawnActor<ACar>(FVector(0, -2000, 82), FRotator::ZeroRotator);
	Car->bQuiet = true;
	Car->Body->bLockXRotation = true;
	TestTrue(TEXT("outside Play its collision is changed as ever"), Edits(Crate->GetRootComponent(), TEXT("BoxExtent")));
	AddExpectedMessage(TEXT("Can't change bLockXTranslation of Body: the match was built with nothing of this body locked"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	const TSharedRef<FInspecting> Its = MakeShared<FInspecting>();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrInspected(this, Its));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
