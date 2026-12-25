// Colors in the match (compiler/unreal/tests/colors): what C++ keeps, sends, takes in a command and shows, and what a
// Blueprint's nodes make of them beside what Unreal's own functions do

#include "Engine/World.h"
#include "K2Node_MatchViewCall.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "colors/Painter.h"

void CheckColors(UPurrMatch* Match, UWorld* World)
{
	using M = UKismetMathLibrary;
	using T = UKismetStringLibrary;
	const FEdGraphPinType Color = FDrawing::Type(S::PC_Struct, TBaseStructure<FLinearColor>::Get()), Bytes = FDrawing::Type(S::PC_Struct, TBaseStructure<FColor>::Get()), Text = FDrawing::Type(S::PC_String);
	const FLinearColor A(0.2f, 0.7f, 0.4f, 0.9f), B(0.6f, 0.1f, 0.5f, 0.3f);
	const TCHAR* const SaysA = TEXT("(R=0.2,G=0.7,B=0.4,A=0.9)"), *const SaysB = TEXT("(R=0.6,G=0.1,B=0.5,A=0.3)"), *const Gives = TEXT("ReturnValue");
	auto Said = [](const FLinearColor& Is) { return T::Conv_ColorToString(Is); };
	auto Byted = [](const FColor& Is) { return T::Conv_ColorToString(M::Conv_ColorToLinearColor(Is)); };
	auto Number = [](double Is) { return T::Conv_DoubleToString(Is); };
	auto Sure = [](bool bIt) { return T::Conv_BoolToString(bIt); };
	float H = 0, Its = 0, V = 0, Alpha = 0;
	M::RGBToHSV(A, H, Its, V, Alpha);
	const struct
	{
		const TCHAR* Node;
		TArray<TPair<const TCHAR*, FString>> Takes;
		FString Want;
		const TCHAR* Out = TEXT("ReturnValue");
	} Nodes[] = {
		{ TEXT("MakeColor"), { { TEXT("R"), TEXT("0.25") }, { TEXT("G"), TEXT("0.5") }, { TEXT("B"), TEXT("1") } }, Said(M::MakeColor(0.25f, 0.5f, 1)) },
		{ TEXT("LinearColor_Yellow"), {}, Said(FLinearColor::Yellow) },
		{ TEXT("BreakColor"), { { TEXT("InColor"), SaysA } }, Number(0.7f), TEXT("G") },
		{ TEXT("RGBToHSV"), { { TEXT("InColor"), SaysA } }, Number(H), TEXT("H") },
		{ TEXT("RGBToHSV_Vector"), { { TEXT("RGB"), SaysA } }, Said(M::RGBLinearToHSV(A)), TEXT("HSV") },
		{ TEXT("RGBLinearToHSV"), { { TEXT("RGB"), SaysB } }, Said(M::RGBLinearToHSV(B)) },
		{ TEXT("HSVToRGB"), { { TEXT("H"), TEXT("200") }, { TEXT("S"), TEXT("0.5") }, { TEXT("V"), TEXT("0.75") } }, Said(M::HSVToRGB(200, 0.5f, 0.75f)) },
		{ TEXT("LinearColorLerp"), { { TEXT("A"), SaysA }, { TEXT("B"), SaysB }, { TEXT("Alpha"), TEXT("0.25") } }, Said(M::LinearColorLerp(A, B, 0.25f)) },
		{ TEXT("LinearColorLerpUsingHSV"), { { TEXT("A"), SaysA }, { TEXT("B"), SaysB }, { TEXT("Alpha"), TEXT("0.25") } }, Said(M::LinearColorLerpUsingHSV(A, B, 0.25f)) },
		{ TEXT("CInterpTo"), { { TEXT("Current"), SaysA }, { TEXT("Target"), SaysB }, { TEXT("DeltaTime"), TEXT("0.1") }, { TEXT("InterpSpeed"), TEXT("3") } }, Said(M::CInterpTo(A, B, 0.1f, 3)) },
		{ TEXT("Add_LinearColorLinearColor"), { { TEXT("A"), SaysA }, { TEXT("B"), SaysB } }, Said(A + B) },
		{ TEXT("Subtract_LinearColorLinearColor"), { { TEXT("A"), SaysA }, { TEXT("B"), SaysB } }, Said(A - B) },
		{ TEXT("Multiply_LinearColorLinearColor"), { { TEXT("A"), SaysA }, { TEXT("B"), SaysB } }, Said(A * B) },
		{ TEXT("Divide_LinearColorLinearColor"), { { TEXT("A"), SaysA }, { TEXT("B"), SaysB } }, Said(A / B) },
		{ TEXT("Multiply_LinearColorFloat"), { { TEXT("A"), SaysA }, { TEXT("B"), TEXT("0.5") } }, Said(A * 0.5f) },
		{ TEXT("EqualEqual_LinearColorLinearColor"), { { TEXT("A"), SaysA }, { TEXT("B"), SaysA } }, Sure(true) },
		{ TEXT("NotEqual_LinearColorLinearColor"), { { TEXT("A"), SaysA }, { TEXT("B"), SaysA } }, Sure(false) },
		{ TEXT("LinearColor_IsNearEqual"), { { TEXT("A"), SaysA }, { TEXT("B"), SaysB }, { TEXT("Tolerance"), TEXT("0.7") } }, Sure(M::LinearColor_IsNearEqual(A, B, 0.7f)) },
		{ TEXT("LinearColor_Desaturated"), { { TEXT("InColor"), SaysA }, { TEXT("InDesaturation"), TEXT("0.5") } }, Said(A.Desaturate(0.5f)) },
		{ TEXT("LinearColor_Distance"), { { TEXT("C1"), SaysA }, { TEXT("C2"), SaysB } }, Number(FLinearColor::Dist(A, B)) },
		{ TEXT("LinearColor_ToNewOpacity"), { { TEXT("InColor"), SaysA }, { TEXT("InOpacity"), TEXT("0.5") } }, Said(A.CopyWithNewOpacity(0.5f)) },
		{ TEXT("LinearColor_GetLuminance"), { { TEXT("InColor"), SaysA } }, Number(A.GetLuminance()) },
		{ TEXT("LinearColor_GetMax"), { { TEXT("InColor"), SaysA } }, Number(A.GetMax()) },
		{ TEXT("LinearColor_GetMin"), { { TEXT("InColor"), SaysA } }, Number(A.GetMin()) },
		{ TEXT("LinearColor_Quantize"), { { TEXT("InColor"), SaysA } }, Byted(A.QuantizeFloor()) },
		{ TEXT("LinearColor_QuantizeRound"), { { TEXT("InColor"), SaysA } }, Byted(A.QuantizeRound()) },
		{ TEXT("Conv_LinearColorToColor"), { { TEXT("InLinearColor"), SaysA } }, Byted(A.ToFColor(true)) },
		{ TEXT("Conv_ColorToLinearColor"), { { TEXT("InColor"), TEXT("(B=10,G=200,R=30,A=255)") } }, Said(FLinearColor(FColor(30, 200, 10))) },
		{ TEXT("Conv_LinearColorToVector"), { { TEXT("InLinearColor"), SaysA } }, T::Conv_VectorToString(M::Conv_LinearColorToVector(A)) },
		{ TEXT("Conv_VectorToLinearColor"), { { TEXT("InVec"), TEXT("1,0.5,0.25") } }, Said(FLinearColor(FVector(1, 0.5, 0.25))) },
		{ TEXT("ToHex_LinearColor"), { { TEXT("InColor"), SaysA } }, M::ToHex_LinearColor(A) },
		{ TEXT("SelectColor"), { { TEXT("A"), SaysA }, { TEXT("B"), SaysB }, { TEXT("bPickA"), TEXT("false") } }, Said(B) },
	};
	FFlowDrawing Sheet(TEXT("BP_Palette"), ASimulatedActor::StaticClass());
	for (int32 k = 0; k < UE_ARRAY_COUNT(Nodes); k++) Sheet.Variable(*FString::Printf(TEXT("T%d"), k), Text);
	for (const TCHAR* One : { TEXT("Paint"), TEXT("Shown") }) Sheet.Variable(One, Color);
	Sheet.Variable(TEXT("Edge"), Bytes);
	Sheet.Variable(TEXT("ShownEdge"), Bytes);
	for (const TCHAR* One : { TEXT("Shown"), TEXT("ShownEdge") }) Sheet.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Sheet.Blueprint, One)].PropertyFlags |= CPF_Transient; // This machine's
	Sheet.Variable(TEXT("Glows"), FDrawing::Type(S::PC_Int));
	Sheet.Compile();
	// What a view call is handed
	UK2Node_CustomEvent* Glow = Sheet.Custom(TEXT("Glow"));
	Glow->CreateUserDefinedPin(TEXT("With"), Color, EGPD_Output);
	Glow->CreateUserDefinedPin(TEXT("Rim"), Bytes, EGPD_Output);
	Sheet.Do(Sheet.Add<UK2Node_MatchViewCall>([](UK2Node_MatchViewCall*) {}));
	Sheet.Wire(Glow, TEXT("With"), Sheet.Do(Sheet.Set(TEXT("Shown"))), TEXT("Shown"));
	Sheet.Wire(Glow, TEXT("Rim"), Sheet.Do(Sheet.Set(TEXT("ShownEdge"))), TEXT("ShownEdge"));
	Sheet.Compile();
	Sheet.From(Sheet.Event(TEXT("SimulatedTick")));
	for (int32 k = 0; k < UE_ARRAY_COUNT(Nodes); k++)
	{
		UEdGraphNode* Node = Sheet.Call(M::StaticClass(), Nodes[k].Node);
		for (const TPair<const TCHAR*, FString>& Given : Nodes[k].Takes) Sheet.Say(Node, Given.Key, *Given.Value);
		const TCHAR* Out = Nodes[k].Out;
		const FEdGraphPinType Is = FDrawing::Pin(Node, Out, EGPD_Output)->PinType;
		if (Is.PinSubCategoryObject == TBaseStructure<FColor>::Get())
		{
			UEdGraphNode* Linear = Sheet.Call(M::StaticClass(), TEXT("Conv_ColorToLinearColor"));
			Sheet.Wire(Node, Out, Linear, TEXT("InColor"));
			Node = Linear;
			Out = Gives;
		}
		const bool bColor = Is.PinSubCategoryObject == TBaseStructure<FLinearColor>::Get() || Is.PinSubCategoryObject == TBaseStructure<FColor>::Get();
		const TPair<const TCHAR*, const TCHAR*> Through = bColor ? TPair<const TCHAR*, const TCHAR*>(TEXT("Conv_ColorToString"), TEXT("InColor")) : Is.PinSubCategoryObject == TBaseStructure<FVector>::Get()
			? TPair<const TCHAR*, const TCHAR*>(TEXT("Conv_VectorToString"), TEXT("InVec")) : Is.PinCategory == S::PC_Boolean ? TPair<const TCHAR*, const TCHAR*>(TEXT("Conv_BoolToString"), TEXT("InBool"))
			: TPair<const TCHAR*, const TCHAR*>(TEXT("Conv_DoubleToString"), TEXT("InDouble"));
		if (Is.PinCategory != S::PC_String)
		{
			UEdGraphNode* Made = Sheet.Call(T::StaticClass(), Through.Key);
			Sheet.Wire(Node, Out, Made, Through.Value);
			Node = Made;
			Out = Gives;
		}
		const FString Kept = FString::Printf(TEXT("T%d"), k);
		Sheet.Wire(Node, Out, Sheet.Do(Sheet.Set(*Kept)), *Kept);
	}
	// A variable a node changes, one with its pin split, and a struct's own node
	UEdGraphNode* Hue = Sheet.Call(M::StaticClass(), TEXT("LinearColor_SetFromHSV"));
	Sheet.Wire(Sheet.Get(TEXT("Paint")), TEXT("Paint"), Hue, TEXT("InOutColor"));
	Sheet.Say(Hue, TEXT("H"), TEXT("90"));
	Sheet.Say(Hue, TEXT("S"), TEXT("0.5"));
	Sheet.Say(Hue, TEXT("V"), TEXT("0.8"));
	Sheet.Do(Hue);
	Sheet.Say(Sheet.Do(Sheet.Set(TEXT("Edge"))), TEXT("Edge"), TEXT("(B=1,G=2,R=3,A=4)"));
	UEdGraphNode* None = Sheet.Call(M::StaticClass(), TEXT("EqualEqual_IntInt"));
	Sheet.Wire(Sheet.Get(TEXT("Glows")), TEXT("Glows"), None, TEXT("A"));
	UEdGraphNode* First = Sheet.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	Sheet.Wire(None, Gives, First, TEXT("Condition"));
	Sheet.Do(First);
	UEdGraphNode* Glows = Sheet.Add<UK2Node_CallFunction>([](UK2Node_CallFunction* Node) { Node->FunctionReference.SetSelfMember(TEXT("Glow")); });
	Sheet.Wire(Sheet.Get(TEXT("Paint")), TEXT("Paint"), Glows, TEXT("With"));
	GetDefault<S>()->SplitPin(FDrawing::Pin(Glows, TEXT("Rim"), EGPD_Input));
	Sheet.Say(Glows, TEXT("Rim_R"), TEXT("9"));
	Sheet.Say(Glows, TEXT("Rim_A"), TEXT("200"));
	Sheet.Do(Glows);
	Sheet.Grow(TEXT("Glows"));
	ASimulatedActor* Drawn = World->SpawnActor<ASimulatedActor>(Sheet.Compile());

	APainter* One = World->SpawnActor<APainter>();
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with colors in its code and graphs builds"));
	auto Go = [Match](int32 Ticks)
	{
		const int64 To = Match->GetTick() + Ticks;
		for (int32 Frame = 0; Frame < 200 && Match->GetTick() < To; Frame++) Match->Advance(1 / 60.0f);
	};
	Go(6);
	APainter* Own = NewObject<APainter>();
	Own->Work();
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      a wall is %s, a door %s and %s flashed with %s"), *One->Wall.ToString(), *One->Door.ToString(), *One->Flashed.ToString(), *One->FlashedEdge.ToString());
	Check(One->Wall == Own->Wall && One->Door == Own->Door && One->Pots == Own->Pots && One->Tins == Own->Tins && One->Coat.Trim == Own->Coat.Trim, TEXT("colors kept in fields, lists and structs are shown in Unreal"));
	Check(One->Coat.Base == APainter::House, TEXT("one an event carries is kept"));
	Check(One->Flashed == APainter::House && One->FlashedEdge == FColor::Emerald, TEXT("a view call is handed its colors"));
	const TArray<FColor> All = { FColor::Purple, FColor(1, 2, 3, 4) };
	const FTransform At(FRotator(0, 90, 0), FVector(1, 2, 3), FVector(2));
	One->SendCommand<&APainter::Paint>(A, FColor::Cyan, All, At);
	Go(20);
	Check(One->Wall == A && One->Door == FColor::Cyan && One->Tins == All && One->Hung.Equals(At, 0.001), TEXT("and a command takes them, in a list too, and a transform"));
	int32 Off = 0;
	for (int32 k = 0; k < UE_ARRAY_COUNT(Nodes); k++)
	{
		const FString Got = Read<FString>(Drawn, *FString::Printf(TEXT("T%d"), k));
		if (Got != Nodes[k].Want && Off++ < 40) UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s is '%s', and Unreal's '%s'"), Nodes[k].Node, *Got, *Nodes[k].Want);
	}
	Check(Off == 0, TEXT("a Blueprint's color nodes do in the match what they do in Unreal"));
	const FLinearColor Paint = Read<FLinearColor>(Drawn, TEXT("Paint")), Shown = Read<FLinearColor>(Drawn, TEXT("Shown"));
	const FColor Rim = Read<FColor>(Drawn, TEXT("ShownEdge"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      painted %s, shown %s with %s"), *Paint.ToString(), *Shown.ToString(), *Rim.ToString());
	Check(Paint == M::HSVToRGB(90, 0.5f, 0.8f) && Read<FColor>(Drawn, TEXT("Edge")) == FColor(3, 2, 1, 4), TEXT("a node changes the color it's wired to, and a pin's own is kept"));
	Check(Shown == Paint && Rim == FColor(9, 0, 0, 200), TEXT("and a graph's view call is handed colors"));
	Match->Stop();
	One->Destroy();
	Drawn->Destroy();
}
