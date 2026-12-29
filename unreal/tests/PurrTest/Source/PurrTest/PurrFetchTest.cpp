#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PurrTestCheck.h"
#include "PurrToolchain.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	using EPhase = FPurrToolchain::EPhase;

	const TCHAR* const Phases[] = { TEXT("none"), TEXT("missing"), TEXT("idle"), TEXT("fetching"), TEXT("ready"), TEXT("failed") };

	/** One of C10_fetch_faults' cases: its phase, its words, and nothing left beside purr's folder but what the case names. The server says what it was asked. */
	void Case(const FJsonObject& Is, const FString& Root)
	{
		IFileManager& Files = IFileManager::Get();
		if (!Is.GetBoolField(TEXT("kept")))
		{
			Files.DeleteDirectory(*Root, false, true);
		}
		FPlatformMisc::SetEnvironmentVar(TEXT("PURR_RELEASES"), *Is.GetStringField(TEXT("source")));
		FPurrToolchain One(Is.GetStringField(TEXT("release")), TEXT("0.0.1"), 0.2f);
		One.Begin();
		for (int32 i = 0; i < 3000 && One.GetPhase() == EPhase::Fetching; i++)
		{
			FPlatformProcess::Sleep(0.02f);
		}
		const FString Phase = Phases[int32(One.GetPhase())], Wanted = Is.GetStringField(TEXT("phase")), Words = One.GetWords();
		TArray<FString> Says, Found;
		Is.TryGetStringArrayField(TEXT("says"), Says);
		bool bSays = Says.Num() > 0 || Words.IsEmpty();
		for (const FString& Part : Says)
		{
			bSays &= Words.Contains(Part, ESearchCase::CaseSensitive);
		}
		Files.FindFiles(Found, *(Root / TEXT("*")), true, true);
#if !PLATFORM_WINDOWS
		Found.RemoveAll([](const FString& File) { return File.EndsWith(TEXT(".lock")); }); // The lock's empty file stays, except on Windows
#endif
		const bool bReady = Phase == TEXT("ready"), bThere = FPaths::FileExists(One.GetCommand());
		const int32 Leaves = Is.GetIntegerField(TEXT("leaves"));
		const bool bLeft = Found.Num() == int32(bReady) + Leaves && (Leaves == 0 || Found[0].EndsWith(TEXT(".part")));
		Check(Phase == Wanted && bSays && bThere == bReady && bLeft,
			*FString::Printf(TEXT("%s (%s, %s: %s)"), *Is.GetStringField(TEXT("what")), *Phase, *FString::Join(Found, TEXT(", ")), *Words));
	}
}

void CheckFetch(const FString& ServerFile)
{
	FString Text;
	TSharedPtr<FJsonObject> Info;
	const TArray<TSharedPtr<FJsonValue>>* Cases = nullptr;
	FFileHelper::LoadFileToString(Text, *ServerFile);
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Info) || !Info->TryGetArrayField(TEXT("cases"), Cases))
	{
		Check(false, TEXT("the fetch's server says its cases"));
		return;
	}
	// A user's name may have letters the system's code page hasn't
	const FString Root = FPaths::GetPath(ServerFile) / TEXT("purrs of Zoë 猫");
	if (!FPaths::IsSamePath(Root, FPlatformMisc::GetEnvironmentVariable(TEXT("PURR_TOOLCHAINS"))))
	{
		Check(false, TEXT("the test and the plugin use the same Unicode cache folder"));
		return;
	}
	for (const TSharedPtr<FJsonValue>& One : *Cases)
	{
		Case(*One->AsObject(), Root);
	}
	IFileManager::Get().DeleteDirectory(*Root, false, true);

	// A purr the developer names, held to the plugin's version as every engine holds it
	const FString Built = FPurrToolchain::FindPurr();
	int32 Code = 0;
	FString Said, None, Has;
	FPlatformProcess::ExecProcess(*Built, TEXT("--for 0.0.1"), &Code, &Said, &None);
	Said.TrimStartAndEnd().Split(TEXT(" "), nullptr, &Has); // "purr 0.3.0-dev"
	const FString Good = (*Cases)[0]->AsObject()->GetStringField(TEXT("release"));
	FString Why;
	const bool bSame = FPurrToolchain(Good, Has).Fits(Built, nullptr, Why);
	const bool bCheckout = FPurrToolchain::The().Fits(Built, nullptr, Why);
	Check(!Has.IsEmpty() && bSame && bCheckout && Why.IsEmpty(),
		TEXT("a named purr of the plugin's version builds, and any for a checkout's plugin"));
	const bool bOther = FPurrToolchain(Good, TEXT("0.0.1")).Fits(Built, TEXT("PURR"), Why);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s"), *Why);
	Check(!bOther && Why.Contains(TEXT("PURR names ")) && Why.Contains(TEXT("(purr ") + Has + TEXT(")")) && Why.Contains(TEXT("the plugin needs purr 0.0.1")),
		TEXT("one of another version doesn't, and says both and what to do"));
	const FString Nowhere = FPaths::GetPath(Built) / TEXT("no-purr-here");
	Check(!FPurrToolchain::The().Fits(Nowhere, nullptr, Why) && Why.Contains(TEXT("Purr Path names ") + Nowhere + TEXT(", which isn't there")),
		TEXT("nor one that isn't there, in a checkout too"));
}
