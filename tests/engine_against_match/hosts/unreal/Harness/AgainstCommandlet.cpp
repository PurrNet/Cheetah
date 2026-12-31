#include "AgainstCommandlet.h"

#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "PhysicsEngine/PhysicsSettings.h"
#include "Play.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, Against, "Against");

namespace
{
	FString Said(const TArray<Against::FSaid>& All)
	{
		return TEXT("[") + FString::JoinBy(All, TEXT(","), [](const Against::FSaid& One)
		{
			return FString::Printf(TEXT("{\"code\":\"%s\",\"message\":%s}"), *One.Code, *Against::Quoted(One.Message));
		}) + TEXT("]");
	}

	// { "scenario": what judge.mjs is told of it, "trace" or "refused" or "broken", "warned" }
	FString Written(const Against::FScenario& One, const Against::FPlayed& Its)
	{
		FString Watch, Allow, Trace;
		for (const Against::FWatched& Value : One.Watched)
		{
			Watch += FString::Printf(TEXT("%s\"%s\":\"%s\""), Watch.IsEmpty() ? TEXT("") : TEXT(","), *Value.Value, *Value.Kind);
			Trace += FString::Printf(TEXT("%s\"%s\":[%s]"), Trace.IsEmpty() ? TEXT("") : TEXT(","), *Value.Value, *FString::Join(Value.After, TEXT(",")));
		}
		for (const auto& [Kind, Is] : One.Allowed)
		{
			Allow += FString::Printf(TEXT("%s\"%s\":{\"within\":%g,\"ticks\":%d}"), Allow.IsEmpty() ? TEXT("") : TEXT(","), *Kind, Is.Within, Is.Ticks);
		}
		FString Out = FString::Printf(TEXT("{\"scenario\":{\"name\":\"%s\",\"says\":%s,\"ticks\":%d,\"from\":%d,\"unit\":\"cm\",\"watch\":{%s},\"allow\":{%s}},\"warned\":%s"), *One.Name, *Against::Quoted(One.Says), One.Ticks(), One.From,
			*Watch, *Allow, *Said(Its.Warned));
		if (Its.bRefused) Out += TEXT(",\"refused\":") + Said(Its.Refused);
		else if (!Its.Broken.IsEmpty()) Out += TEXT(",\"broken\":") + Against::Quoted(Its.Broken);
		else Out += TEXT(",\"trace\":{") + Trace + TEXT("}");
		return Out + TEXT("}");
	}
}

int32 UAgainstCommandlet::Main(const FString& Params)
{
	FString Out, Only;
	FParse::Value(*Params, TEXT("Out="), Out);
	FParse::Value(*Params, TEXT("Only="), Only, false);
	TArray<FString> Asked;
	Only.ParseIntoArray(Asked, TEXT(","));
	FString Had; // By a run before this one, which the match ended (hosts/unreal.mjs)
	FFileHelper::LoadFileToString(Had, *Out);
	TArray<TArray<Against::FScenario*>> Levels; // Those played together
	for (Against::FScenario& One : Against::All())
	{
		if (Asked.Num() && !Asked.ContainsByPredicate([&One](const FString& Name) { return One.Name.MatchesWildcard(Name, ESearchCase::CaseSensitive); })) continue;
		if (Had.Contains(FString::Printf(TEXT("{\"scenario\":{\"name\":\"%s\""), *One.Name), ESearchCase::CaseSensitive)) continue;
		const bool bWith = Levels.Num() && !One.bAlone && !Levels.Last()[0]->bAlone && Levels.Last()[0]->Game == One.Game;
		TArray<Against::FScenario*>* Shares = bWith ? &Levels.Last() : One.bAlone ? nullptr : Levels.FindByPredicate([&One](const auto& Its) { return !Its[0]->bAlone && Its[0]->Game == One.Game; });
		if (Shares) Shares->Add(&One);
		else Levels.Add({ &One });
	}
	// A scene a line, which are there once their level is played: what a crash finds is what came before it, and Out.now whose it is
	IFileManager& Files = IFileManager::Get();
	bool bWrote = true;
	for (const TArray<Against::FScenario*>& Level : Levels)
	{
		const double Began = FPlatformTime::Seconds();
		FFileHelper::SaveStringToFile(FString::JoinBy(Level, TEXT("\n"), [](const Against::FScenario* One) { return One->Name; }), *(Out + TEXT(".now")));
		TArray<FString> All;
		UPhysicsSettings::Get()->MaxAngularVelocity = Level[0]->TopSpin;
		const TMap<Against::FScenario*, Against::FPlayed> Did = Against::Play(Level);
		for (Against::FScenario* One : Level) All.Add(Written(*One, Did.FindChecked(One)));
		bWrote &= FFileHelper::SaveStringArrayToFile(All, *Out, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &Files, FILEWRITE_Append);
		UE_LOG(LogTemp, Display, TEXT("[against] %s: %d scenes in %.1f s"), Level[0]->bAlone ? *Level[0]->Name : *Level[0]->Game, Level.Num(), FPlatformTime::Seconds() - Began);
	}
	return bWrote ? 0 : 1;
}
