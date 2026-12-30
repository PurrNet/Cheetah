// Curves in the match: ones of every kind Unreal draws, at times between their keys and past them, held to what Unreal's own
// give in the same method; one a player sends, one changed, and what a graph asks of one

#include "AssetRegistry/AssetRegistryModule.h"
#include "Curves/CurveFloat.h"
#include "Curves/CurveLinearColor.h"
#include "Curves/CurveVector.h"
#include "Engine/World.h"
#include "Misc/EngineVersionComparison.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "curves/Ramp.h"

namespace
{
	template <typename T> T* Asset(const TCHAR* Name)
	{
		T* Made = NewObject<T>(CreatePackage(*(FString(TEXT("/Game/Curves/")) + Name)), Name, RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Made);
		return Made;
	}

	void Until(UPurrMatch* Match, int32 Ticks)
	{
		for (int32 Frame = 0; Frame < 60 && Match->GetTick() < Ticks; Frame++)
		{
			Match->Advance(1 / 60.0f);
		}
	}

	// Keys with everything the curve editor can give them
	FRichCurve Roll(FRandomStream& Dice, int32 Count, bool bWeighted)
	{
		static const ERichCurveInterpMode Goes[] = { RCIM_Linear, RCIM_Constant, RCIM_Cubic, RCIM_Cubic, RCIM_Cubic };
		static const ERichCurveExtrapolation Past[] = { RCCE_Cycle, RCCE_CycleWithOffset, RCCE_Oscillate, RCCE_Linear, RCCE_Constant, RCCE_None };
		FRichCurve Out;
		TArray<FRichCurveKey> Keys;
		float Time = Dice.FRandRange(-1, 1);
		for (int32 i = 0; i < Count; i++, Time += Dice.FRandRange(0.1f, 1.5f))
		{
			FRichCurveKey& Key = Keys.Add_GetRef(FRichCurveKey(Time, Dice.FRandRange(-10, 10), Dice.FRandRange(-20, 20), Dice.FRandRange(-20, 20), Goes[Dice.RandHelper(UE_ARRAY_COUNT(Goes))]));
			Key.TangentMode = RCTM_Break;
			if (bWeighted)
			{
				Key.TangentWeightMode = ERichCurveTangentWeightMode(Dice.RandHelper(4));
				Key.ArriveTangentWeight = Dice.FRandRange(0, 6);
				Key.LeaveTangentWeight = Dice.FRandRange(0, 6);
			}
		}
		Out.SetKeys(Keys);
		Out.PreInfinityExtrap = Past[Dice.RandHelper(UE_ARRAY_COUNT(Past))];
		Out.PostInfinityExtrap = Past[Dice.RandHelper(UE_ARRAY_COUNT(Past))];
		return Out;
	}

	FRuntimeFloatCurve Held(const FRichCurve& Of)
	{
		FRuntimeFloatCurve Out;
		Out.EditorCurveData = Of;
		return Out;
	}

	// How many of the match's are not Unreal's
	FString Said(float Value) { return FString::SanitizeFloat(Value); }
	FString Said(const FVector& Value) { return Value.ToString(); }
	FString Said(const FLinearColor& Value) { return Value.ToString(); }

	template <typename T, typename TOff>
	int32 Off(const TArray<T>& Got, const TArray<T>& Want, const TCHAR* What, TOff Far)
	{
		int32 Count = Got.Num() == Want.Num() ? 0 : 1;
		double Most = 0;
		for (int32 i = 0; i < Want.Num() && i < Got.Num(); i++)
		{
			const double By = Far(Got[i], Want[i]);
			Most = FMath::Max(Most, By);
			if (By > 1e-4 && ++Count < 12)
			{
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s %d is %s, and Unreal's %s"), What, i, *Said(Got[i]), *Said(Want[i]));
			}
		}
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d %s, the farthest %g off"), Got.Num(), What, Most);
		return Count;
	}

	void Bent(UPurrMatch* Match, UWorld* World)
	{
		FRandomStream Dice(20);
		TArray<FRuntimeFloatCurve> Drawn;
		for (int32 i = 0; i < 48; i++)
		{
			Drawn.Add(Held(Roll(Dice, i % 7, i >= 24)));
		}
		UCurveFloat *Recoil = Asset<UCurveFloat>(TEXT("Recoil")), *Unsaid = Asset<UCurveFloat>(TEXT("Unsaid"));
		UCurveVector* Path = Asset<UCurveVector>(TEXT("Path"));
		Recoil->FloatCurve = Roll(Dice, 4, false);
		Unsaid->FloatCurve = Roll(Dice, 3, false);
		Path->FloatCurves[0] = Roll(Dice, 3, false);
		Path->FloatCurves[2] = Roll(Dice, 5, true);
		// Colors as bright as a screen's and far past them, each asset adjusted otherwise, and the first not at all
		const auto Hues = [&Dice](FRichCurve* Curves, bool bBright, bool bAlpha)
		{
			for (int32 i = 0; i < (bAlpha ? 4 : 3); i++)
			{
				Curves[i] = Roll(Dice, 3, false);
				Curves[i].PreInfinityExtrap = Curves[i].PostInfinityExtrap = RCCE_Constant;
				for (FRichCurveKey& Key : Curves[i].Keys)
				{
					Key.Value = bBright ? Key.Value * 0.3f : Key.Value * 0.05f + 0.5f;
					Key.ArriveTangent = Key.LeaveTangent = 0;
				}
			}
		};
		TArray<TObjectPtr<UCurveLinearColor>> Glows;
		for (const TCHAR* Name : { TEXT("Dusk"), TEXT("Neon"), TEXT("Embers"), TEXT("Sun") })
		{
			UCurveLinearColor* One = Asset<UCurveLinearColor>(Name);
			const int32 Which = Glows.Add(One);
			Hues(One->FloatCurves, Which > 1, Which != 0);
			if (Which)
			{
				One->AdjustHue = Dice.FRandRange(0, 359);
				One->AdjustSaturation = Dice.FRand();
				One->AdjustBrightness = Dice.FRand();
				One->AdjustBrightnessCurve = Which == 3 ? 1 : 2 * Dice.FRand();
				One->AdjustVibrance = Dice.FRand();
				One->AdjustMinAlpha = 0.1f;
				One->AdjustMaxAlpha = 0.8f;
			}
		}
		TArray<FRuntimeCurveLinearColor> Tints;
		Tints.SetNum(3);
		Hues(Tints[0].ColorCurves, false, false);
		Hues(Tints[1].ColorCurves, true, true);
		Tints[2].ExternalCurve = Glows[1];
		Drawn.AddDefaulted_GetRef().ExternalCurve = Recoil;
		Drawn.AddDefaulted_GetRef().EditorCurveData.DefaultValue = 4.5f; // One with no keys, and what it is then
		Drawn.Add(FRuntimeFloatCurve(Drawn[5])); // The same one twice
		URampSpec* Spec = NewObject<URampSpec>(CreatePackage(TEXT("/Game/Curves/Spec")), TEXT("Spec"), RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Spec);
		Spec->Falloff = Held(Roll(Dice, 4, false));
		Spec->Recoil = Recoil;

		ARamp *Shown = World->SpawnActor<ARamp>(), *Own = NewObject<ARamp>();
		UCurveFloat* Part = NewObject<UCurveFloat>(Shown, TEXT("Part")); // No asset of its own
		Part->FloatCurve = Roll(Dice, 4, true);
		UCurveLinearColor* Lamp = NewObject<UCurveLinearColor>(Shown, TEXT("Lamp"));
		Hues(Lamp->FloatCurves, false, true);
		Lamp->AdjustHue = 90;
		FRuntimeVectorCurve Way;
		for (FRichCurve& One : Way.VectorCurves) One = Roll(Dice, 3, false);
		const FRichCurve Rich = Roll(Dice, 5, true), Rise = Roll(Dice, 2, false);
		for (ARamp* One : { Shown, Own })
		{
			One->Drawn = Drawn;
			One->Curve = Part;
			One->Path = Path;
			One->Way = Way;
			One->Glows = Glows;
			One->Glows.Add(Lamp);
			One->Tints = Tints;
			One->Rich = Rich;
			One->Spec = Spec;
			One->Step.Rise = Held(Rise);
			One->bSays = false; // They're too many for the Output Log
		}
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose Actors hold curves builds"));
		Until(Match, 8);
		Own->Work();
#if UE_VERSION_OLDER_THAN(5, 7, 0)
		// A color darker than none has no brightness to raise to a power, and Unreal's Clamp made that 1 where it's 0 since 5.7, as in the
		// match. Each asset gives three, the last as it's drawn, and then the three tints one each
		for (int32 i = 0; i < Own->Colors.Num() && i < Shown->Colors.Num(); i++)
		{
			const int32 In = i % 18;
			if (In < 15 && In % 3 < 2 && Own->Colors[i - In % 3 + 2].GetMax() < 0) Own->Colors[i] = Shown->Colors[i];
		}
#endif
		const int32 Wrong = Off(Shown->Values, Own->Values, TEXT("numbers"), [](float A, float B) { return FMath::Abs(A - B) / FMath::Max(1.0f, FMath::Abs(B)); })
			+ Off(Shown->Places, Own->Places, TEXT("places"), [](const FVector& A, const FVector& B) { return FVector::Dist(A, B) / FMath::Max(1.0, B.Size()); })
			+ Off(Shown->Colors, Own->Colors, TEXT("colors"), [](const FLinearColor& A, const FLinearColor& B) { return FLinearColor::Dist(A, B) / FMath::Max(1.0f, B.GetMax()); });
		Check(!Wrong && Own->Values.Num() > 1000, TEXT("a curve in the match is what Unreal's own is, at every time"));
		Check(Shown->Now.EditorCurveData == Drawn[5].EditorCurveData && !Shown->Now.ExternalCurve, TEXT("a curve the match set is that curve on the Actor"));
		Check(Shown->Drawn[48].ExternalCurve == Recoil && Shown->Path == Path && Shown->Curve && Shown->Curve->FloatCurve == Part->FloatCurve, TEXT("and so are an asset, and one that is part of another object"));
		Check(Shown->Tints[2].ExternalCurve == Glows[1] && Shown->Tints[1].ColorCurves[2] == Tints[1].ColorCurves[2] && Shown->Glows.Num() == 5 && Shown->Glows[4] && Shown->Glows[4]->AdjustHue == 90
			&& Shown->Glows[4]->FloatCurves[1] == Lamp->FloatCurves[1], TEXT("and a color's, with what adjusts them"));

		const auto Send = [&](const UCurveFloat* Of, const FRuntimeFloatCurve& And, float Time)
		{
			Shown->SendCommand<&ARamp::Use>(Of, And, Time);
			Until(Match, Match->GetTick() + 8);
		};
		Send(Unsaid, Drawn[48], 0.4f);
		const float Want = Unsaid->GetFloatValue(0.4f) + Recoil->GetFloatValue(0.4f);
		Check(FMath::IsNearlyEqual(Shown->Sent, Want, 1e-3f) && Shown->Now.ExternalCurve == Recoil, *FString::Printf(TEXT("a player sends curves, one the level has none of: %g for %g"), Shown->Sent, Want));
		Send(Shown->Curve, Drawn[6], 0.4f);
		Check(FMath::IsNearlyEqual(Shown->Sent, Part->GetFloatValue(0.4f) + Drawn[6].GetRichCurveConst()->Eval(0.4f), 1e-3f), TEXT("and what the match showed it"));
		Send(Recoil, Held(Roll(Dice, 3, false)), 0.4f);
		Check(FMath::IsNearlyEqual(Shown->Sent, Recoil->GetFloatValue(0.4f), 1e-3f), TEXT("one drawn since the build is sent as none, which the Output Log says"));
		Match->Stop();

		Recoil->FloatCurve = Roll(Dice, 5, false);
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a changed curve builds again"));
		Until(Match, 8);
		Send(Recoil, FRuntimeFloatCurve(), 0.7f);
		Check(FMath::IsNearlyEqual(Shown->Sent, Recoil->GetFloatValue(0.7f), 1e-3f), TEXT("and the match has what changed"));
		Match->Stop();
		Shown->Destroy();
	}

	void Asked(UPurrMatch* Match, UWorld* World)
	{
		const FEdGraphPinType Real = FDrawing::Type(S::PC_Real);
		FFlowDrawing On(TEXT("BP_Bender"), ASimulatedActor::StaticClass());
		On.Variable(TEXT("Curve"), FDrawing::Type(S::PC_Object, UCurveFloat::StaticClass()));
		On.Variable(TEXT("Else"), FDrawing::Type(S::PC_Object, UCurveFloat::StaticClass()));
		On.Variable(TEXT("Path"), FDrawing::Type(S::PC_Object, UCurveVector::StaticClass()));
		On.Variable(TEXT("Neon"), FDrawing::Type(S::PC_Object, UCurveLinearColor::StaticClass()));
		On.Variable(TEXT("Lit"), FDrawing::Type(S::PC_Struct, TBaseStructure<FLinearColor>::Get()));
		On.Variable(TEXT("Raw"), FDrawing::Type(S::PC_Struct, TBaseStructure<FLinearColor>::Get()));
		On.Variable(TEXT("Drawn"), FDrawing::Type(S::PC_Struct, FRuntimeFloatCurve::StaticStruct()));
		On.Variable(TEXT("Place"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
		for (const TCHAR* Name : { TEXT("Value"), TEXT("Chosen"), TEXT("Rises"), TEXT("From"), TEXT("Ends") }) On.Variable(Name, Real);
		On.Compile();
		const auto Ask = [&On](UClass* Of, const TCHAR* Function, const TCHAR* Variable, const TCHAR* Pin, const TCHAR* Time = nullptr)
		{
			UEdGraphNode* Node = On.Call(Of, Function);
			if (Variable) On.Wire(On.Get(Variable), Variable, Node, Pin);
			if (Time) On.Say(Node, TEXT("InTime"), Time);
			return CastChecked<UK2Node_CallFunction>(Node)->IsNodePure() ? Node : On.Do(Node);
		};
		On.From(On.Event(TEXT("OnSpawned")));
		On.Keep(TEXT("Value"), Ask(UCurveFloat::StaticClass(), TEXT("GetFloatValue"), TEXT("Curve"), TEXT("self"), TEXT("0.3")));
		On.Keep(TEXT("Place"), Ask(UCurveVector::StaticClass(), TEXT("GetVectorValue"), TEXT("Path"), TEXT("self"), TEXT("0.6")));
		On.Keep(TEXT("Lit"), Ask(UCurveLinearColor::StaticClass(), TEXT("GetLinearColorValue"), TEXT("Neon"), TEXT("self"), TEXT("0.6")));
		On.Keep(TEXT("Raw"), Ask(UCurveLinearColor::StaticClass(), TEXT("GetUnadjustedLinearColorValue"), TEXT("Neon"), TEXT("self"), TEXT("0.6")));
		UEdGraphNode* Rises = Ask(UKismetMathLibrary::StaticClass(), TEXT("GetRuntimeFloatCurveValue"), TEXT("Drawn"), TEXT("Curve"), TEXT("0.2"));
		On.Keep(TEXT("Rises"), Rises);
		UEdGraphNode* Lasts = Ask(UCurveBase::StaticClass(), TEXT("GetTimeRange"), TEXT("Curve"), TEXT("self"));
		On.Wire(Lasts, TEXT("MinTime"), On.Do(On.Set(TEXT("From"))), TEXT("From"));
		On.Wire(Lasts, TEXT("MaxTime"), On.Do(On.Set(TEXT("Ends"))), TEXT("Ends"));
		GetDefault<S>()->TrySetDefaultObject(*On.Pin(On.Do(On.Set(TEXT("Else"))), TEXT("Else"), EGPD_Input), LoadObject<UObject>(nullptr, TEXT("/Game/Curves/Unsaid.Unsaid")));
		On.Keep(TEXT("Chosen"), Ask(UCurveFloat::StaticClass(), TEXT("GetFloatValue"), TEXT("Else"), TEXT("self"), TEXT("0.5")));
		ASimulatedActor* Bender = World->SpawnActor<ASimulatedActor>(On.Compile());
		FRandomStream Dice(21);
		UCurveFloat *Recoil = LoadObject<UCurveFloat>(nullptr, TEXT("/Game/Curves/Recoil.Recoil")), *Unsaid = LoadObject<UCurveFloat>(nullptr, TEXT("/Game/Curves/Unsaid.Unsaid"));
		UCurveVector* Path = LoadObject<UCurveVector>(nullptr, TEXT("/Game/Curves/Path.Path"));
		UCurveLinearColor* Neon = LoadObject<UCurveLinearColor>(nullptr, TEXT("/Game/Curves/Neon.Neon"));
		const FRuntimeFloatCurve Drawn = Held(Roll(Dice, 4, false));
		const auto Fill = [Bender](const TCHAR* Name, const auto& Value)
		{
			*Bender->GetClass()->FindPropertyByName(Name)->ContainerPtrToValuePtr<std::decay_t<decltype(Value)>>(Bender) = Value;
		};
		Fill(TEXT("Curve"), TObjectPtr<UCurveFloat>(Recoil));
		Fill(TEXT("Path"), TObjectPtr<UCurveVector>(Path));
		Fill(TEXT("Neon"), TObjectPtr<UCurveLinearColor>(Neon));
		Fill(TEXT("Drawn"), Drawn);
		const bool bBuilt = FPurrBuild::Build(World);
		for (const UEdGraphNode* Node : On.Graph->Nodes)
		{
			if (Node->bHasCompilerMessage)
			{
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %s"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Node->ErrorMsg);
			}
		}
		Check(bBuilt && Match->Start(FString()), TEXT("a graph that asks curves builds"));
		Until(Match, 6);
		const auto Same = [Bender](const TCHAR* Name, double Want)
		{
			const double Is = Read<double>(Bender, Name);
			Check(FMath::IsNearlyEqual(Is, Want, 1e-3), *FString::Printf(TEXT("a graph's %s is %g, and Unreal's %g"), Name, Is, Want));
		};
		float First = 0, Last = 0;
		Recoil->GetTimeRange(First, Last);
		Same(TEXT("Value"), Recoil->GetFloatValue(0.3f));
		Same(TEXT("Chosen"), Unsaid->GetFloatValue(0.5f));
		Same(TEXT("Rises"), Drawn.GetRichCurveConst()->Eval(0.2f));
		Same(TEXT("From"), First);
		Same(TEXT("Ends"), Last);
		Check(Read<FVector>(Bender, TEXT("Place")).Equals(Path->GetVectorValue(0.6f), 1e-3), TEXT("and a curve of vectors gives a place"));
		Check(Read<FLinearColor>(Bender, TEXT("Lit")).Equals(Neon->GetLinearColorValue(0.6f), 1e-4f) && Read<FLinearColor>(Bender, TEXT("Raw")).Equals(Neon->GetUnadjustedLinearColorValue(0.6f), 1e-4f), TEXT("and one of colors a color, adjusted and as it's drawn"));
		Match->Stop();
		Bender->Destroy();
	}
}

void CheckCurves(UPurrMatch* Match, UWorld* World)
{
	Bent(Match, World);
	Asked(Match, World);
}
