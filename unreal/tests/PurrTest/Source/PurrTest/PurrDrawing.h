#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimBlueprintGeneratedClass.h"
#include "Animation/AnimInstance.h"
#include "Animation/Skeleton.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "K2Node_Event.h"
#include "K2Node_CallArrayFunction.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetArrayLibrary.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/StructureEditorUtils.h"
#include "Simulated.h"
#include "StructUtils/UserDefinedStruct.h"
#include "UserDefinedStructure/UserDefinedStructEditorData.h"

using S = UEdGraphSchema_K2;

/** What the plugin says while there's one. */
struct FListens : FOutputDevice
{
	FString Said;
	FListens() { GLog->AddOutputDevice(this); }
	virtual ~FListens() override { GLog->RemoveOutputDevice(this); }
	virtual bool CanBeUsedOnAnyThread() const override { return true; }
	virtual bool CanBeUsedOnMultipleThreads() const override { return true; } // What purr says comes from the thread that runs it, and else only at the next flush
	virtual void Serialize(const TCHAR* Line, ELogVerbosity::Type, const FName& Category) override
	{
		if (Category != TEXT("LogPurr")) return;
		const FScopeLock One(&Lock);
		Said += FString(Line) + TEXT("\n");
	}

private:
	FCriticalSection Lock;
};

/** A Blueprint drawn node by node, as the editor would. */
struct FDrawing
{
	UBlueprint* Blueprint;
	UEdGraph* Graph;

	FDrawing(const TCHAR* Name, UClass* Of, EBlueprintType Kind = BPTYPE_Normal)
	{
		Blueprint = FKismetEditorUtilities::CreateBlueprint(Of, CreatePackage(*(FString(TEXT("/Temp/")) + Name)), Name, Kind, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		Graph = FBlueprintEditorUtils::FindEventGraph(Blueprint);
	}

	/** An Animation Blueprint's: Graph is its AnimGraph at first. */
	FDrawing(const TCHAR* Name, USkeleton* Of)
	{
		UAnimBlueprint* Made = CastChecked<UAnimBlueprint>(FKismetEditorUtilities::CreateBlueprint(UAnimInstance::StaticClass(), CreatePackage(*(FString(TEXT("/Temp/")) + Name)), Name, BPTYPE_Normal, UAnimBlueprint::StaticClass(),
			UAnimBlueprintGeneratedClass::StaticClass()));
		Made->TargetSkeleton = Of;
		Blueprint = Made;
		const TObjectPtr<UEdGraph>* Its = Made->FunctionGraphs.FindByPredicate([](const UEdGraph* One) { return One->GetFName() == UEdGraphSchema_K2::GN_AnimGraph; });
		check(Its);
		Graph = *Its;
	}

	static FEdGraphPinType Type(FName Kind, UObject* Of = nullptr, EPinContainerType In = EPinContainerType::None)
	{
		return FEdGraphPinType(Kind, Kind == S::PC_Real ? S::PC_Double : FName(), Of, In, false, FEdGraphTerminalType());
	}

	template <typename T>
	T* Add(TFunctionRef<void(T*)> Set)
	{
		T* Node = NewObject<T>(Graph);
		Set(Node);
		Node->CreateNewGuid();
		Graph->AddNode(Node);
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UEdGraphNode* Event(FName Name)
	{
		int32 Y = 0;
		return FKismetEditorUtilities::AddDefaultEventNode(Blueprint, Graph, Name, ASimulatedActor::StaticClass(), Y);
	}

	UEdGraphNode* Call(UClass* Of, FName Name)
	{
		const UFunction* Function = Of->FindFunctionByName(Name);
		check(Function);
		return Add<UK2Node_CallFunction>([Function](UK2Node_CallFunction* Node) { Node->SetFromFunction(Function); });
	}

	UEdGraphNode* Array(FName Name)
	{
		return Add<UK2Node_CallArrayFunction>([Name](UK2Node_CallArrayFunction* Node) { Node->SetFromFunction(UKismetArrayLibrary::StaticClass()->FindFunctionByName(Name)); });
	}

	UEdGraphNode* Get(FName Name)
	{
		return Add<UK2Node_VariableGet>([Name](UK2Node_VariableGet* Node) { Node->VariableReference.SetSelfMember(Name); });
	}

	UEdGraphNode* Set(FName Name, UClass* Of = nullptr)
	{
		return Add<UK2Node_VariableSet>([Name, Of](UK2Node_VariableSet* Node) { Of ? Node->VariableReference.SetExternalMember(Name, Of) : Node->VariableReference.SetSelfMember(Name); });
	}

	UEdGraphNode* Macro(const TCHAR* Name)
	{
		UBlueprint* Macros = LoadObject<UBlueprint>(nullptr, TEXT("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros"));
		const TObjectPtr<UEdGraph>* Found = Macros->MacroGraphs.FindByPredicate([Name](const UEdGraph* One) { return One->GetName() == Name; });
		check(Found);
		return Add<UK2Node_MacroInstance>([Found](UK2Node_MacroInstance* Node) { Node->SetMacroGraph(*Found); });
	}

	static UEdGraphPin* Pin(UEdGraphNode* Node, const TCHAR* Name, EEdGraphPinDirection Way)
	{
		UEdGraphPin* Found = Node->FindPin(FName(Name), Way);
		if (!Found)
		{
			FString Has;
			for (const UEdGraphPin* One : Node->Pins)
			{
				Has += One->Direction == Way ? TEXT(" ") + One->PinName.ToString() : FString();
			}
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST FAIL no pin %s of %s, which has%s"), Name, *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Has);
		}
		return Found;
	}

	void Wire(UEdGraphNode* From, const TCHAR* Out, UEdGraphNode* To, const TCHAR* In)
	{
		UEdGraphPin* A = Pin(From, Out, EGPD_Output);
		UEdGraphPin* B = Pin(To, In, EGPD_Input);
		if (!A || !B || !From->GetSchema()->TryCreateConnection(A, B))
		{
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST FAIL %s doesn't go to %s"), Out, In);
		}
	}

	void Then(UEdGraphNode* From, UEdGraphNode* To, const TCHAR* Out = TEXT("then"), const TCHAR* In = TEXT("execute"))
	{
		Wire(From, Out, To, In);
	}

	static void Say(UEdGraphNode* Node, const TCHAR* Name, const TCHAR* Value)
	{
		if (UEdGraphPin* On = Pin(Node, Name, EGPD_Input))
		{
			GetDefault<S>()->TrySetDefaultValue(*On, Value);
		}
	}

	static void Choose(UEdGraphNode* Node, const TCHAR* Name, UClass* Class)
	{
		GetDefault<S>()->TrySetDefaultObject(*Pin(Node, Name, EGPD_Input), Class);
	}

	UClass* Compile()
	{
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection);
		if (Blueprint->Status == BS_Error)
		{
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST FAIL %s doesn't compile"), *Blueprint->GetName());
			for (const UEdGraphNode* Node : Graph->Nodes)
			{
				if (Node->bHasCompilerMessage)
				{
					UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %s"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Node->ErrorMsg);
				}
			}
		}
		return Blueprint->GeneratedClass;
	}
};

/** A Blueprint drawn an event at a time: what's wired after Do is what's drawn next. */
struct FFlowDrawing : FDrawing
{
	UEdGraphNode* Last = nullptr;
	const TCHAR* Out = TEXT("then");

	FFlowDrawing(const TCHAR* Name, UClass* Of) : FDrawing(Name, Of) {}

	void From(UEdGraphNode* Node, const TCHAR* Pin = TEXT("then"))
	{
		Last = Node;
		Out = Pin;
	}

	UEdGraphNode* Do(UEdGraphNode* Node)
	{
		Then(Last, Node, Out);
		From(Node);
		return Node;
	}

	UEdGraphNode* Do(const TCHAR* Name)
	{
		return Do(Call(UKismetSystemLibrary::StaticClass(), Name));
	}

	void Variable(const TCHAR* Name, const FEdGraphPinType& Is)
	{
		FBlueprintEditorUtils::AddMemberVariable(Blueprint, Name, Is);
	}

	void Grow(const TCHAR* Name) // Name = Name + 1
	{
		UEdGraphNode* Plus = Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Wire(Get(Name), Name, Plus, TEXT("A"));
		Say(Plus, TEXT("B"), TEXT("1"));
		Wire(Plus, TEXT("ReturnValue"), Do(Set(Name)), Name);
	}

	void Keep(const TCHAR* Name, UEdGraphNode* Gives)
	{
		Wire(Gives, TEXT("ReturnValue"), Do(Set(Name)), Name);
	}

	UEdGraphNode* EventTick() // Drawn once: a new Actor Blueprint may have a disabled one already
	{
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			const UK2Node_Event* Event = Cast<UK2Node_Event>(Node);
			if (Event && Event->GetFunctionName() == TEXT("ReceiveTick"))
			{
				Node->SetEnabledState(ENodeEnabledState::Enabled);
				return Node;
			}
		}
		int32 Y = 0;
		return FKismetEditorUtilities::AddDefaultEventNode(Blueprint, Graph, TEXT("ReceiveTick"), AActor::StaticClass(), Y);
	}

	UK2Node_CustomEvent* Custom(const TCHAR* Name)
	{
		UK2Node_CustomEvent* Node = Add<UK2Node_CustomEvent>([Name](UK2Node_CustomEvent* Is) { Is->CustomFunctionName = Name; });
		From(Node);
		return Node;
	}

	// What's drawn next is done in that tick, and then what's drawn by the pin it gives in each
	UEdGraphNode* When(const TCHAR* Ticks, int32 Is)
	{
		UEdGraphNode* Same = Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_IntInt"));
		Wire(Get(Ticks), Ticks, Same, TEXT("A"));
		Say(Same, TEXT("B"), *FString::FromInt(Is));
		UEdGraphNode* If = Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
		Wire(Same, TEXT("ReturnValue"), If, TEXT("Condition"));
		return Do(If);
	}
};

/** What an object has in a variable. */
template <typename T>
T Read(const UObject* Actor, const TCHAR* Name)
{
	const FProperty* Property = Actor->GetClass()->FindPropertyByName(Name);
	check(Property && Property->GetSize() == sizeof(T));
	return *Property->ContainerPtrToValuePtr<T>(Actor);
}

/** A structure made in the editor, a member at a time. */
struct FMemberDrawn
{
	const TCHAR* Name;
	FEdGraphPinType Is;
	const TCHAR* Starts = nullptr;
};

inline UUserDefinedStruct* DrawStruct(const TCHAR* Name, TConstArrayView<FMemberDrawn> Has)
{
	UUserDefinedStruct* Struct = FStructureEditorUtils::CreateUserDefinedStruct(CreatePackage(*(FString(TEXT("/Temp/")) + Name)), Name, RF_Public | RF_Standalone);
	const FGuid First = FStructureEditorUtils::GetVarDesc(Struct)[0].VarGuid; // The bool one is made with
	for (const FMemberDrawn& One : Has)
	{
		FStructureEditorUtils::AddVariable(Struct, One.Is);
		const FGuid Its = FStructureEditorUtils::GetVarDesc(Struct).Last().VarGuid;
		FStructureEditorUtils::RenameVariable(Struct, Its, One.Name);
		if (One.Starts && !FStructureEditorUtils::ChangeVariableDefaultValue(Struct, Its, One.Starts))
		{
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST FAIL %s of %s doesn't start as %s"), One.Name, Name, One.Starts);
		}
	}
	FStructureEditorUtils::RemoveVariable(Struct, First);
	return Struct;
}

/** The name Unreal keeps a member by, which its pins have: Damage_5_0123... */
inline FString KeptName(const UScriptStruct* Struct, const TCHAR* Name)
{
	for (TFieldIterator<FProperty> It(Struct); It; ++It)
	{
		if (Struct->GetAuthoredNameForField(*It) == Name) return It->GetName();
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST FAIL %s has no %s"), *Struct->GetName(), Name);
	return Name;
}
