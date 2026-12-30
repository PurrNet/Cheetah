// The plugin's telemetry (PurrTelemetry.cpp): what an event has, which matches count and what carries them, and that nothing
// is sent where it's turned off, by a commandlet or on CI. That a match in a room is counted once is PurrJoinTest.cpp's

#include "Interfaces/IPluginManager.h"
#include "Misc/EngineVersion.h"
#include "PurrSettings.h"
#include "PurrTelemetry.h"
#include "PurrTestCheck.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

FPurrSent::FPurrSent() : Allowed(FPurrTelemetry::Allowed), Send(FPurrTelemetry::Send)
{
	FPurrTelemetry::Allowed = [] { return true; };
	FPurrTelemetry::Send = [this](const FString& Json) { Events.Add(Json); };
}

FPurrSent::~FPurrSent()
{
	FPurrTelemetry::Allowed = MoveTemp(Allowed);
	FPurrTelemetry::Send = MoveTemp(Send);
}

bool FPurrSent::AreAll(const TCHAR* Transport, int32 Players, int32 Matches) const
{
	const FString Its = FString::Printf(TEXT("\"transport\":\"%s\",\"player_count\":%d}"), Transport, Players);
	return Events.Num() == Matches && !Events.ContainsByPredicate([&](const FString& One) { return !One.Contains(TEXT("\"cheetah_connection\"")) || !One.Contains(Its); });
}

void CheckTelemetry()
{
	Check(!FPurrTelemetry::IsOn(), TEXT("a commandlet sends no telemetry"));
	Check(FPurrTelemetry::MaySend(true, TEXT("")) && !FPurrTelemetry::MaySend(false, TEXT("")) && !FPurrTelemetry::MaySend(true, TEXT("True")), TEXT("nor does a game with no window, or CI"));
	FPurrSent Sent;
	UPurrSettings* const Settings = GetMutableDefault<UPurrSettings>();
	Settings->bSendTelemetry = false;
	FPurrTelemetry::Started();
	Check(Sent.Events.IsEmpty(), TEXT("nor a project that turned it off"));
	Settings->bSendTelemetry = true;
	FPurrTelemetry::Started();
	FPurrTelemetry::Connection(TEXT("Consensus"), 3);
	const FString Id = TEXT("0000000100000002000000030000000a"); // An FGuid's
	FGuid Project;
	FGuid::Parse(Id, Project);
	// sha256("00000001-0000-0002-0000-00030000000a")
	Check(FPurrTelemetry::ProjectOf(Project) == TEXT("0a4d13b05144e8f50039aed38d8ff553b297831806134b8b6b8a8d0e655ffec4") && FPurrTelemetry::ProjectOf(FGuid()).IsEmpty(),
		TEXT("a project's id is a hash of Unreal's, and none where it has none"));
	const auto Read = [&](int32 At)
	{
		TSharedPtr<FJsonObject> Its;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Sent.Events.IsValidIndex(At) ? Sent.Events[At] : FString()), Its);
		return Its ? Its.ToSharedRef() : MakeShared<FJsonObject>();
	};
	const TSharedRef<FJsonObject> Start = Read(0), Meet = Read(1);
	const auto Text = [](const TSharedRef<FJsonObject>& Of, const TCHAR* Name)
	{
		FString Its;
		const TSharedPtr<FJsonObject>* Metadata;
		if (!Of->TryGetStringField(Name, Its) && Of->TryGetObjectField(TEXT("metadata"), Metadata))
		{
			(*Metadata)->TryGetStringField(Name, Its);
		}
		return Its;
	};
	const FString Version = IPluginManager::Get().FindPlugin(TEXT("Purr"))->GetDescriptor().VersionName, Engine = FEngineVersion::Current().ToString(EVersionComponent::Patch);
	FGuid Installation;
	Check(Text(Start, TEXT("event_type")) == TEXT("cheetah_project_start") && !Text(Start, TEXT("os")).IsEmpty() && Text(Start, TEXT("source")) == TEXT("editor")
		&& Text(Start, TEXT("cheetah_version")) == Version && Text(Start, TEXT("unreal_version")) == Engine, TEXT("a project's start says the versions and the system"));
	Check(Text(Meet, TEXT("event_type")) == TEXT("cheetah_connection") && Text(Meet, TEXT("transport")) == TEXT("Consensus") && Text(Meet, TEXT("cheetah_version")) == Version
		&& Sent.Events.IsValidIndex(1) && Sent.Events[1].Contains(TEXT("\"player_count\":3")), TEXT("a match says what carries it and its players"));
	Check(FGuid::ParseExact(Text(Start, TEXT("installation_id")), EGuidFormats::DigitsWithHyphensLower, Installation) && Text(Start, TEXT("installation_id")) == Text(Meet, TEXT("installation_id")),
		TEXT("both of one installation, a random id"));

	Check(FPurrTelemetry::TransportOf(2, false, 1, FString()) == TEXT("Consensus") && FPurrTelemetry::TransportOf(0, true, 1, FString()).IsEmpty() && FPurrTelemetry::TransportOf(0, false, 0, FString()).IsEmpty()
		&& FPurrTelemetry::TransportOf(0, true, 1, TEXT("ABC234")) == TEXT("PurrLay") && FPurrTelemetry::TransportOf(0, false, 2, FString()) == TEXT("Direct")
		&& FPurrTelemetry::TransportOf(0, false, 2, TEXT("play.example.com:5001/1")) == TEXT("Direct"), TEXT("each kind of match by its name, and none for one played alone"));
}
