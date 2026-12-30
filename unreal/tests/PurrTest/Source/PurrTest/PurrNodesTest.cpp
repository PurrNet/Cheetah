// Every math node a simulated graph may have, each run in the match and held to what Unreal's own function gives, or sets, for the same
// values. A form added to PurrGraphForms.cpp is checked here with nothing more to write

#include "Engine/World.h"
#include "Misc/EngineVersionComparison.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrGraphForms.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"

namespace
{
	// What a node is given, by what it takes, for each of the runs: the first of its doubles, the second... The third's are 0
	constexpr int32 Most = 5, Runs = 3;
	const double Reals[Runs][Most] = { { 0.5, 0.75, 2.5, -1.5, 4 }, { -0.25, 3, 7.5, 0.9, 1 } };
	const int64 Wholes[Runs][Most] = { { 7, 3, 2, 5, 1 }, { 60, 4, 5, 90, 2 } };
	const FVector Vectors[Runs][Most] = { { FVector(1, -2, 3), FVector(4, 5, 6), FVector(0, 1, 0), FVector(3, 3, 3), FVector(1, 0, 1) }, { FVector(-30, 20, 10), FVector(0, 0, 2), FVector(5, 1, -7), FVector(9, 9, 9), FVector(0, 3, 0) }, { FVector(0), FVector(0), FVector(0), FVector(0), FVector(0) } };
	const FRotator Turns[Runs][Most] = { { FRotator(10, 20, 30), FRotator(-40, 50, 5), FRotator(0, 90, 0), FRotator(0), FRotator(0) }, { FRotator(-60, 170, -20), FRotator(5, -170, 80), FRotator(0, 10, 0), FRotator(0), FRotator(0) }, { FRotator(0), FRotator(0), FRotator(0), FRotator(0), FRotator(0) } };

	/** `Kind` of it, as a variable's: a pin's by reference is one by value there, and its 32 bits 64. */
	FEdGraphPinType AsVariable(FEdGraphPinType Kind)
	{
		Kind.bIsReference = Kind.bIsConst = false;
		if (Kind.PinCategory == S::PC_Real)
		{
			Kind.PinSubCategory = S::PC_Double;
		}
		return Kind;
	}

	/** The `Nth` value of a `Property` in a run, or false for what has none here. */
	bool Give(const FProperty* Property, void* To, int32 Run, int32 Nth)
	{
		if (const FArrayProperty* List = CastField<FArrayProperty>(Property))
		{
			FScriptArrayHelper Items(List, To);
			Items.Resize(4);
			for (int32 k = 0; k < 4; k++)
			{
				if (!Give(List->Inner, Items.GetRawPtr(k), Run, k)) return false;
			}
			return true;
		}
		if (const FBoolProperty* Bool = CastField<FBoolProperty>(Property)) Bool->SetPropertyValue(To, (Run + Nth) % 2 == 0);
		else if (const FNumericProperty* Number = CastField<FNumericProperty>(Property))
		{
			Number->IsFloatingPoint() ? Number->SetFloatingPointPropertyValue(To, Reals[Run][Nth]) : Number->SetIntPropertyValue(To, Wholes[Run][Nth]);
		}
		else if (const FStrProperty* Text = CastField<FStrProperty>(Property)) Text->SetPropertyValue(To, Nth ? TEXT("other") : TEXT("one"));
		else if (const FStructProperty* Struct = CastField<FStructProperty>(Property))
		{
			const UScriptStruct* Is = Struct->Struct;
			const FVector V = Vectors[Run][Nth];
			if (Is == TBaseStructure<FVector>::Get()) *static_cast<FVector*>(To) = V;
			else if (Is == TBaseStructure<FVector2D>::Get()) *static_cast<FVector2D*>(To) = FVector2D(V.X, V.Y);
			else if (Is == TBaseStructure<FVector4>::Get()) *static_cast<FVector4*>(To) = FVector4(V, Reals[Run][Nth]);
			else if (Is == TBaseStructure<FRotator>::Get()) *static_cast<FRotator*>(To) = Turns[Run][Nth];
			else if (Is == TBaseStructure<FQuat>::Get()) *static_cast<FQuat*>(To) = Turns[Run][Nth].Quaternion();
			else if (Is == TBaseStructure<FTransform>::Get()) *static_cast<FTransform*>(To) = FTransform(Turns[Run][Nth], V, FVector(1 + Nth, 2, 0.5));
			else if (Is == TBaseStructure<FIntPoint>::Get()) *static_cast<FIntPoint*>(To) = FIntPoint(Wholes[Run][Nth], Wholes[Run][(Nth + 1) % Most]);
			else if (Is == TBaseStructure<FIntVector>::Get()) *static_cast<FIntVector*>(To) = FIntVector(Wholes[Run][Nth], Wholes[Run][(Nth + 1) % Most], Wholes[Run][(Nth + 2) % Most]);
			else return false;
		}
		else return false;
		return true;
	}

	bool Near(double Got, double Want)
	{
		// Where Unreal has no answer the match may have one: 0 for the length of no vector, where Unreal's tolerance is 0
		return !FMath::IsFinite(Want) || FMath::Abs(Got - Want) <= 0.002 * FMath::Max(1.0, FMath::Abs(Want));
	}

	/** Whether what the match has is what Unreal gave, to the digits of the match's numbers. */
	bool Same(const FProperty* Got, const void* A, const FProperty* Want, const void* B)
	{
		if (const FBoolProperty* Bool = CastField<FBoolProperty>(Want)) return Bool->GetPropertyValue(B) == CastFieldChecked<FBoolProperty>(Got)->GetPropertyValue(A);
		if (const FNumericProperty* Number = CastField<FNumericProperty>(Want))
		{
			const FNumericProperty* Its = CastFieldChecked<FNumericProperty>(Got);
			return Number->IsFloatingPoint() ? Near(Its->GetFloatingPointPropertyValue(A), Number->GetFloatingPointPropertyValue(B)) : Its->GetSignedIntPropertyValue(A) == Number->GetSignedIntPropertyValue(B);
		}
		const FStructProperty* Struct = CastField<FStructProperty>(Want);
		if (!Struct) return Want->Identical(A, B);
		if (Struct->Struct == TBaseStructure<FRotator>::Get()) return static_cast<const FRotator*>(A)->Equals(*static_cast<const FRotator*>(B), 0.02);
		if (Struct->Struct == TBaseStructure<FQuat>::Get()) // Either of the two that are one turn, and a machine shows a turn: one of length 1
		{
			const FQuat Is = static_cast<const FQuat*>(A)->GetNormalized(), Its = static_cast<const FQuat*>(B)->GetNormalized();
			return Is.Equals(Its, 0.002) || FQuat(-Is.X, -Is.Y, -Is.Z, -Is.W).Equals(Its, 0.002);
		}
		for (TFieldIterator<FProperty> It(Struct->Struct); It; ++It)
		{
			if (!Same(*It, It->ContainerPtrToValuePtr<void>(A), *It, It->ContainerPtrToValuePtr<void>(B))) return false;
		}
		return true;
	}

	/** What a function changes: a variable's, by reference. */
	bool Changes(const FProperty* Param)
	{
		return Param->HasAllPropertyFlags(CPF_OutParm | CPF_ReferenceParm) && !Param->HasAnyPropertyFlags(CPF_ConstParm);
	}

	FString Written(const FProperty* Property, const void* Value)
	{
		FString Text;
		Property->ExportTextItem_Direct(Text, Value, nullptr, nullptr, PPF_None);
		return Text;
	}
}

void CheckNodes(UPurrMatch* Match, UWorld* World)
{
	struct FAsked
	{
		const UFunction* Function;
		TArray<TPair<FName, FName>> Gives; // The output, and the variable that keeps it
		TMap<FName, FName> Changes; // What it's given by reference, and the variable it changes
	};
	static const TSet<FName> Broken = { TEXT("BreakVector"), TEXT("BreakVector2D"), TEXT("BreakVector4"), TEXT("BreakRotator"), TEXT("BreakTransform"), TEXT("BreakQuat") };
#if UE_VERSION_OLDER_THAN(5, 7, 0)
	// The match gives what Unreal does since 5.7: a saturation past 1 is 1, and a range from its end to its start wraps to its end
	static const TSet<FName> Since = { TEXT("HSVToRGB"), TEXT("Wrap") };
#else
	static const TSet<FName> Since;
#endif
	FDrawing Sheet(TEXT("BP_Nodes"), ASimulatedActor::StaticClass());
	TMap<FString, TArray<FName>> Has; // The variables that hold a type's values, by its name
	TMap<FName, int32> Order;
	TArray<FAsked> Asked;
	for (TFieldIterator<UFunction> It(UKismetMathLibrary::StaticClass(), EFieldIterationFlags::None); It; ++It)
	{
		const FName Name = It->GetFName();
		if (Since.Contains(Name) || !It->HasAnyFunctionFlags(FUNC_BlueprintPure | FUNC_BlueprintCallable) || It->HasMetaData(TEXT("DeprecatedFunction")) || !(Purr::LibraryForm(Name) || Purr::OperatorOf(Name.ToString()) || Broken.Contains(Name) || Name.ToString().Contains(TEXT("OfIntArray")) || Name.ToString().Contains(TEXT("OfFloatArray")) || Name.ToString().Contains(TEXT("OfByteArray"))))
		{
			continue;
		}
		FAsked One = { *It };
		TMap<FString, int32> Used;
		bool bCan = true;
		for (TFieldIterator<FProperty> Param(*It); Param && bCan; ++Param)
		{
			FEdGraphPinType Kind;
			GetDefault<S>()->ConvertPropertyToPinType(*Param, Kind);
			Kind = AsVariable(Kind);
			if (Param->HasAnyPropertyFlags(CPF_OutParm) && !Param->HasAnyPropertyFlags(CPF_ConstParm | CPF_ReferenceParm))
			{
				const FName Kept(*FString::Printf(TEXT("Out%d_%d"), Asked.Num(), One.Gives.Num()));
				FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, Kept, Kind);
				One.Gives.Emplace(Param->GetFName(), Kept);
				continue;
			}
			if (Kind.PinCategory == S::PC_Byte && Kind.PinSubCategoryObject.IsValid())
			{
				continue; // An enum, at what its pin starts with
			}
			const FString Type = UEdGraphSchema_K2::TypeToText(Kind).ToString();
			TArray<FName>& Values = Has.FindOrAdd(Type);
			const int32 Nth = Used.FindOrAdd(Type)++;
			FEdGraphPinType Whole = Kind;
			Whole.ContainerType = EPinContainerType::None;
			void* Room = FMemory::Malloc(FMath::Max(Param->GetSize(), 16), 16);
			Param->InitializeValue(Room);
			bCan = Nth < Most && Give(*Param, Room, 0, Nth);
			Param->DestroyValue(Room);
			FMemory::Free(Room);
			if (bCan && Values.Num() <= Nth)
			{
				const FName Kept(*FString::Printf(TEXT("In%d"), Order.Num()));
				FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, Kept, Kind);
				Order.Add(Kept, Nth);
				Values.Add(Kept);
			}
			if (bCan && Changes(*Param))
			{
				const FName Kept(*FString::Printf(TEXT("Out%d_%d"), Asked.Num(), One.Gives.Num()));
				FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, Kept, Kind);
				One.Gives.Emplace(Param->GetFName(), Kept);
				One.Changes.Add(Param->GetFName(), Kept);
			}
		}
		if (!bCan || One.Gives.IsEmpty())
		{
			continue;
		}
		Asked.Add(One);
	}
	Sheet.Compile();
	UEdGraphNode* Before = Sheet.Event(TEXT("SimulatedTick"));
	for (const FAsked& One : Asked)
	{
		UEdGraphNode* Node = Sheet.Call(UKismetMathLibrary::StaticClass(), One.Function->GetFName());
		TMap<FString, int32> Used;
		for (TFieldIterator<FProperty> Param(One.Function); Param; ++Param)
		{
			FEdGraphPinType Kind;
			GetDefault<S>()->ConvertPropertyToPinType(*Param, Kind);
			Kind = AsVariable(Kind);
			if ((Param->HasAnyPropertyFlags(CPF_OutParm) && !Param->HasAnyPropertyFlags(CPF_ConstParm | CPF_ReferenceParm)) || (Kind.PinCategory == S::PC_Byte && Kind.PinSubCategoryObject.IsValid()))
			{
				continue;
			}
			const FString Type = UEdGraphSchema_K2::TypeToText(Kind).ToString();
			const FName From = Has[Type][Used.FindOrAdd(Type)++];
			const FName* Kept = One.Changes.Find(Param->GetFName());
			if (Kept) // Its own, set first to what it's given
			{
				UEdGraphNode* First = Sheet.Set(*Kept);
				Sheet.Wire(Sheet.Get(From), *From.ToString(), First, *Kept->ToString());
				Sheet.Then(Before, First);
				Before = First;
			}
			Sheet.Wire(Sheet.Get(Kept ? *Kept : From), *(Kept ? *Kept : From).ToString(), Node, *Param->GetName());
		}
		if (!One.Function->HasAnyFunctionFlags(FUNC_BlueprintPure))
		{
			Sheet.Then(Before, Node);
			Before = Node;
		}
		for (const TPair<FName, FName>& Out : One.Gives)
		{
			if (One.Changes.Contains(Out.Key)) continue;
			UEdGraphNode* Keep = Sheet.Set(Out.Value);
			Sheet.Wire(Node, *Out.Key.ToString(), Keep, *Out.Value.ToString());
			Sheet.Then(Before, Keep);
			Before = Keep;
		}
	}
	ASimulatedActor* Drawn = World->SpawnActor<ASimulatedActor>(Sheet.Compile());
	int32 Off = 0, Held = 0;
	for (int32 Run = 0; Run < Runs; Run++)
	{
		for (const TPair<FName, int32>& In : Order)
		{
			const FProperty* Property = Drawn->GetClass()->FindPropertyByName(In.Key);
			Give(Property, Property->ContainerPtrToValuePtr<void>(Drawn), Run, In.Value);
		}
		Check(FPurrBuild::Build(World) && Match->Start(FString()), *FString::Printf(TEXT("a graph of all %d math nodes builds"), Asked.Num()));
		for (const UEdGraphNode* Node : Sheet.Graph->Nodes)
		{
			if (Node->bHasCompilerMessage)
			{
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %s"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Node->ErrorMsg);
			}
		}
		for (int32 Frame = 0; Frame < 60 && Match->GetTick() < 5; Frame++)
		{
			Match->Advance(1 / 60.0f);
		}
		for (const FAsked& One : Asked)
		{
			TArray<uint8, TAlignedHeapAllocator<16>> Room;
			Room.SetNumZeroed(One.Function->ParmsSize);
			TMap<FString, int32> Used;
			for (TFieldIterator<FProperty> Param(One.Function); Param; ++Param)
			{
				Param->InitializeValue_InContainer(Room.GetData());
				FEdGraphPinType Kind;
				GetDefault<S>()->ConvertPropertyToPinType(*Param, Kind);
				Kind = AsVariable(Kind);
				const bool bGives = Param->HasAnyPropertyFlags(CPF_OutParm) && !Param->HasAnyPropertyFlags(CPF_ConstParm | CPF_ReferenceParm);
				const FString Said = One.Function->GetMetaData(*(TEXT("CPP_Default_") + Param->GetName()));
				if (Kind.PinCategory == S::PC_Byte && Kind.PinSubCategoryObject.IsValid())
				{
					if (!Said.IsEmpty()) Param->ImportText_InContainer(*Said, Room.GetData(), nullptr, PPF_None);
				}
				else if (!bGives)
				{
					Give(*Param, Param->ContainerPtrToValuePtr<void>(Room.GetData()), Run, Used.FindOrAdd(UEdGraphSchema_K2::TypeToText(Kind).ToString())++);
				}
			}
			UKismetMathLibrary::StaticClass()->GetDefaultObject()->ProcessEvent(const_cast<UFunction*>(One.Function), Room.GetData());
			for (const TPair<FName, FName>& Out : One.Gives)
			{
				const FProperty* Got = Drawn->GetClass()->FindPropertyByName(Out.Value), *Want = One.Function->FindPropertyByName(Out.Key);
				const void* A = Got->ContainerPtrToValuePtr<void>(Drawn), *B = Want->ContainerPtrToValuePtr<void>(Room.GetData());
				Held++;
				if (!Same(Got, A, Want, B) && Off++ < 60)
				{
					UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s's %s is %s, and Unreal's %s"), *One.Function->GetName(), *Out.Key.ToString(), *Written(Got, A), *Written(Want, B));
				}
			}
			for (TFieldIterator<FProperty> Param(One.Function); Param; ++Param)
			{
				Param->DestroyValue_InContainer(Room.GetData());
			}
		}
		Match->Stop();
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d math nodes, %d answers held to Unreal's, %d otherwise"), Asked.Num(), Held, Off);
	Check(Off == 0 && Asked.Num() > 300, TEXT("every math node a simulated graph may have gives what Unreal's own does"));
	Drawn->Destroy();
}
