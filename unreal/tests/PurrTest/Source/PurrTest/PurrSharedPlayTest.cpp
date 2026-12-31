// One of the two editors of shared_play.mjs or shared_rooms.mjs, which says what to do by <folder>/do.json and reads what is so from
// <folder>/is.json:

#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "PlayInEditorDataTypes.h"
#include "PurrDrifter.h"
#include "PurrMatch.h"
#include "PurrWidgets.h"
#include "PurrTestCheck.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tests/AutomationEditorCommon.h"
#include "Widgets/SWindow.h"

namespace
{
	struct FPuppet
	{
		FString Folder;
		double Said = 0;
		TArray<FString> Notes; // What stood over the editor, each once in a row
	};

	TArray<TSharedRef<SWindow>> Over()
	{
		TArray<TSharedRef<SWindow>> Windows;
		FSlateNotificationManager::Get().GetWindows(Windows);
		return Windows;
	}

	ADrifter* Drifter(UWorld* World)
	{
		if (!World)
		{
			return nullptr;
		}
		const TActorIterator<ADrifter> Found(World);
		return Found ? *Found : nullptr;
	}

	void Do(const FJsonObject& Order, UPurrMatch* Match)
	{
		const FString What = Order.GetStringField(TEXT("do"));
		const int32 Port = Order.GetIntegerField(TEXT("port"));
		if (What == TEXT("play"))
		{
			GEditor->RequestPlaySession(FRequestPlaySessionParams());
		}
		else if (What == TEXT("stop"))
		{
			GEditor->RequestEndPlayMap();
		}
		else if (What == TEXT("press"))
		{
			for (const TSharedRef<SWindow>& Window : Over())
			{
				if (Press(Window, Order.GetStringField(TEXT("button"))))
				{
					break;
				}
			}
		}
		else if (ADrifter* One = What == TEXT("ticks") ? Drifter(GEditor->PlayWorld) : nullptr) // Changed as Details does
		{
			FProperty* Property = ADrifter::StaticClass()->FindPropertyByName(GET_MEMBER_NAME_CHECKED(ADrifter, Ticks));
			One->PreEditChange(Property);
			One->Ticks = Order.GetIntegerField(TEXT("ticks"));
			FPropertyChangedEvent Event(Property, EPropertyChangeType::ValueSet);
			One->PostEditChangeProperty(Event);
		}
		else if (Match && What == TEXT("open"))
		{
			Match->Open(Port);
		}
		else if (Match && What == TEXT("open room"))
		{
			Match->Open();
		}
		else if (Match && What == TEXT("join room"))
		{
			Match->Join(Order.GetStringField(TEXT("room")));
		}
		else if (Match && What == TEXT("join"))
		{
			Match->ConnectTo(TEXT("127.0.0.1"), Port);
		}
		else if (Match && What == TEXT("leave"))
		{
			Match->Leave();
		}
		else if (Match && What == TEXT("start"))
		{
			Match->Start(FString());
		}
	}
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FPurrPuppet, TSharedRef<FPuppet>, Its);

bool FPurrPuppet::Update()
{
	UWorld* World = GEditor->PlayWorld;
	UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	Match = Match && Match->IsRunning() ? Match : nullptr;
	const FString File = Its->Folder / TEXT("do.json"), Is = Its->Folder / TEXT("is.json");
	FString Text;
	if (IFileManager::Get().FileExists(*File) && FFileHelper::LoadFileToString(Text, *File))
	{
		TSharedPtr<FJsonObject> Order;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Order);
		if (!Order || Order->GetStringField(TEXT("do")) == TEXT("quit"))
		{
			return true;
		}
		Do(*Order, Match);
		IFileManager::Get().Delete(*File);
		return false;
	}
	FString Says;
	for (const TSharedRef<SWindow>& Window : Over())
	{
		Says += TextIn(Window);
	}
	if (!Says.IsEmpty() && (Its->Notes.IsEmpty() || Its->Notes.Last() != Says))
	{
		Its->Notes.Add(Says);
	}
	if (FPlatformTime::Seconds() - Its->Said < 0.05)
	{
		return false;
	}
	Its->Said = FPlatformTime::Seconds();
	const ADrifter* One = Drifter(World);
	const TSharedRef<FJsonObject> Now = MakeShared<FJsonObject>();
	Now->SetBoolField(TEXT("playing"), Match != nullptr);
	Now->SetNumberField(TEXT("tick"), Match ? Match->GetTick() : 0);
	Now->SetBoolField(TEXT("server"), Match && Match->IsServer());
	Now->SetNumberField(TEXT("state"), Match ? int32(Match->GetState()) : 0);
	Now->SetNumberField(TEXT("rule"), One ? One->Rule : 0);
	Now->SetNumberField(TEXT("pace"), One ? One->Pace : 0);
	Now->SetStringField(TEXT("room"), Match ? Match->GetRoom() : FString());
	Now->SetStringField(TEXT("fixed"), Match ? Match->WhyFixed() : FString());
	Now->SetNumberField(TEXT("ticks"), One ? One->Ticks : 0);
	Now->SetBoolField(TEXT("asks"), Says.Contains(TEXT("Run their edits on this machine?")));
	Now->SetStringField(TEXT("notes"), FString::Join(Its->Notes, TEXT("\n")));
	FString Out;
	FJsonSerializer::Serialize(Now, TJsonWriterFactory<>::Create(&Out));
	// Whole, or not there
	FFileHelper::SaveStringToFile(Out, *(Is + TEXT(".part")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	IFileManager::Get().Move(*Is, *(Is + TEXT(".part")), true, true);
	return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrSharedPlayTest, "PurrPair.SharedPlay", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrSharedPlayTest::RunTest(const FString&)
{
	TestAction(TEXT("IA_Lift"), EInputActionValueType::Axis1D); // Every match the project's own C++ makes reads it
	const TSharedRef<FPuppet> Its = MakeShared<FPuppet>();
	if (!FParse::Value(FCommandLine::Get(), TEXT("-SharedPlay="), Its->Folder))
	{
		return true; // shared_play.mjs's alone
	}
	FAutomationEditorCommonUtils::CreateNewMap()->SpawnActor<ADrifter>();
	ADD_LATENT_AUTOMATION_COMMAND(FPurrPuppet(Its));
	return true;
}
