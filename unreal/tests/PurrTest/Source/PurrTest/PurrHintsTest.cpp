// What the editor says the match takes of an Actor: the Outliner's mark and its tip, and the Actor's Details

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "IDetailsView.h"
#include "ISceneOutliner.h"
#include "Misc/AutomationTest.h"
#include "NavLinkCustomComponent.h"
#include "NavModifierComponent.h"
#include "Navigation/NavLinkProxy.h"
#include "PropertyEditorModule.h"
#include "PurrBody.h"
#include "PurrWidgets.h"
#include "SceneOutlinerModule.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "runs/Counter.h"

namespace
{
	// The tips of what shows, each with a | after it
	FString TipsIn(const TSharedRef<SWidget>& Of)
	{
		FString Out;
		const TSharedPtr<IToolTip> Tip = Of->GetToolTip();
		if (Of->GetVisibility().IsVisible())
		{
			Out = Tip && !Tip->IsEmpty() ? TextIn(Tip->GetContentWidget()) : FString();
			FChildren* Its = Of->GetAllChildren();
			for (int32 i = 0; i < Its->Num(); i++)
			{
				Out += TipsIn(Its->GetChildAt(i));
			}
		}
		return Out;
	}

	template <typename T>
	T* Part(AActor* Of, const TCHAR* Name)
	{
		T* Made = NewObject<T>(Of, Name, RF_Transactional);
		Of->AddInstanceComponent(Made);
		if (USceneComponent* Scene = Cast<USceneComponent>(static_cast<UActorComponent*>(Made)))
		{
			Of->GetRootComponent() ? Scene->SetupAttachment(Of->GetRootComponent()) : (void)Of->SetRootComponent(Scene);
		}
		return Made;
	}

	struct FHints
	{
		TWeakObjectPtr<AActor> Counts;
		TSharedPtr<ISceneOutliner> Outliner;
		TSharedPtr<IDetailsView> Details;
		int32 Step = 0;
		double Until = 0;
	};
}
DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPurrHintsSeen, FAutomationTestBase*, Test, TSharedRef<FHints>, Its);

bool FPurrHintsSeen::Update()
{
	LayOut(Its->Outliner.ToSharedRef());
	LayOut(Its->Details.ToSharedRef());
	const FString Tips = TipsIn(Its->Outliner.ToSharedRef()), Says = TextIn(Its->Details.ToSharedRef());
	const bool bLate = FPlatformTime::Seconds() > Its->Until;
	if (Its->Step == 0)
	{
		const TCHAR* Marks[] = { TEXT("In the match, on every machine\n"), TEXT("Cube (Simulated): its collision is the match's"), TEXT("Cube (Not taken): Simulate Physics does nothing in the match. Add a Purr Body"),
			TEXT("Falls (Not taken): it moves this machine's copy alone"),
			TEXT("Bar (Simulated): it changes the match's NavMeshes"), TEXT("Gate (Simulated): it's in the way of the match's agents"), TEXT("Unreal's alone: Place, Lamp"), TEXT("Scenery of the match\n"), TEXT("(Simulated): scenery: the match's bodies meet it"),
			TEXT("Links of the match\n"), TEXT("Simple Links (Simulated): the match's agents go over them"), TEXT("SmartLinkComp (Simulated): the match's agents go over it, and hear On Smart Link Reached as they come to it") };
		const TCHAR* Rows[] = { TEXT("Cube|Simulated: its collision is the match's|"), TEXT("Falls|Not taken: it moves this machine's copy alone") };
		bool bAll = true;
		for (const TCHAR* Mark : Marks) bAll &= Tips.Contains(Mark);
		for (const TCHAR* Row : Rows) bAll &= Says.Contains(Row);
		if (!bAll && !bLate)
		{
			return false;
		}
		for (const TCHAR* Mark : Marks) Test->TestTrue(FString::Printf(TEXT("the Outliner's marks say '%s': %s"), Mark, *Tips.Left(2000)), Tips.Contains(Mark));
		for (const TCHAR* Row : Rows) Test->TestTrue(FString::Printf(TEXT("the Details say '%s': %s"), Row, *Says.Left(2000)), Says.Contains(Row));
		Test->TestFalse(TEXT("what's Unreal's alone has no row"), Says.Contains(TEXT("Lamp|Unreal's")));
		const auto Count = [&Tips](const TCHAR* Of)
		{
			int32 All = 0;
			for (int32 At = Tips.Find(Of); At != INDEX_NONE; At = Tips.Find(Of, ESearchCase::CaseSensitive, ESearchDir::FromStart, At + 1)) All++;
			return All;
		};
		Test->TestTrue(TEXT("an Actor the match has nothing of has no mark: two simulated ones and the floor do"), Count(TEXT("In the match, on every machine")) == 2 && Count(TEXT("Scenery of the match")) == 1);
		Part<UPurrBodyComponent>(Its->Counts.Get(), TEXT("Weight"))->RegisterComponent();
		Its->Counts->PostEditChange();
		Its->Until = FPlatformTime::Seconds() + 20;
		Its->Step++;
		return false;
	}
	const bool bNew = Tips.Contains(TEXT("Weight (Simulated): the match's physics moves it")) && !Tips.Contains(TEXT("Simulate Physics does nothing"));
	if (bNew || bLate)
	{
		Test->TestTrue(FString::Printf(TEXT("given a Purr Body, the mark says so: %s"), *Tips.Left(2000)), bNew);
		return true;
	}
	return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrHintsTest, "Purr.Hints", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrHintsTest::RunTest(const FString&)
{
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	const TSharedRef<FHints> Its = MakeShared<FHints>();
	AActor* Counts = Level->SpawnActor<ACounter>();
	Its->Counts = Counts;
	UStaticMeshComponent* Box = Part<UStaticMeshComponent>(Counts, TEXT("Cube"));
	Box->SetStaticMesh(Cube);
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->BodyInstance.bSimulatePhysics = true;
	Part<UProjectileMovementComponent>(Counts, TEXT("Falls"));
	Part<UNavModifierComponent>(Counts, TEXT("Bar"));
	UBoxComponent* Gate = Part<UBoxComponent>(Counts, TEXT("Gate"));
	Gate->SetCollisionProfileName(TEXT("NoCollision"));
	Gate->bDynamicObstacle = true;
	Part<UPointLightComponent>(Counts, TEXT("Lamp"));
	AActor* Bodied = Level->SpawnActor<ACounter>(); // With it the match has physics, and scenery
	Part<UPurrBodyComponent>(Bodied, TEXT("Body"));
	Counts->RegisterAllComponents();
	Bodied->RegisterAllComponents();
	AStaticMeshActor* Floor = Level->SpawnActor<AStaticMeshActor>();
	Floor->GetStaticMeshComponent()->SetStaticMesh(Cube);
	Level->SpawnActor<APointLight>();
	Level->SpawnActor<ANavLinkProxy>(); // With the one simple link it comes with
	ANavLinkProxy* Leap = Level->SpawnActor<ANavLinkProxy>();
	Leap->PointLinks.Reset();
	Leap->bSmartLinkIsRelevant = true;
	Leap->GetSmartLinkComp()->SetNavigationRelevancy(true);

	Its->Outliner = FModuleManager::LoadModuleChecked<FSceneOutlinerModule>("SceneOutliner").CreateActorBrowser(FSceneOutlinerInitializationOptions(), Level);
	TestTrue(TEXT("the Outliner has the match's column"), Its->Outliner->GetColumnIds().Contains(TEXT("PurrNetCheetah")));
	Its->Details = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").CreateDetailView(FDetailsViewArgs());
	Its->Details->SetObject(Counts);
	Its->Until = FPlatformTime::Seconds() + 20;
	ADD_LATENT_AUTOMATION_COMMAND(FPurrHintsSeen(this, Its));
	return true;
}
