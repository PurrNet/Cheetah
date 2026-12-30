#pragma once

// Blueprints for the scenes of this game, drawn node by node with a few words for it

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "K2Node_CallParentFunction.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_GetArrayItem.h"
#include "PurrDrawing.h"
#include "Scene.h"

namespace Against
{
	/** What goes into a pin: a value written out, or a pin of another node. */
	struct FFrom
	{
		UEdGraphNode* Node = nullptr;
		FString Pin;
		FFrom(const TCHAR* Value) : Pin(Value) {}
		FFrom(const FString& Value) : Pin(Value) {}
		FFrom(int32 Value) : Pin(FString::FromInt(Value)) {}
		FFrom(UEdGraphNode* Of, const TCHAR* Its = TEXT("ReturnValue")) : Node(Of), Pin(Its) {}
	};
	using FPins = std::initializer_list<TPair<const TCHAR*, FFrom>>;

	struct FDraw : FFlowDrawing
	{
		TArray<FString> Kept; // Names of pins, which FFlowDrawing keeps a pointer to

		FDraw(const TCHAR* Name, UClass* Of = ASimulatedActor::StaticClass()) : FFlowDrawing(Name, Of) { Kept.Reserve(1000); }

		static FEdGraphPinType Int() { return Type(S::PC_Int); }
		static FEdGraphPinType Real() { return Type(S::PC_Real); }
		static FEdGraphPinType Bool() { return Type(S::PC_Boolean); }
		static FEdGraphPinType Text() { return Type(S::PC_String); }
		static FEdGraphPinType Byte() { return Type(S::PC_Byte); }
		static FEdGraphPinType Vector() { return Type(S::PC_Struct, TBaseStructure<FVector>::Get()); }
		static FEdGraphPinType ArrayOf(FEdGraphPinType Is) { Is.ContainerType = EPinContainerType::Array; return Is; }

		/** Variables, "Count Sum=5", all of a type. */
		void Has(const FEdGraphPinType& Is, const FString& Names)
		{
			TArray<FString> All;
			Names.ParseIntoArrayWS(All);
			for (const FString& One : All)
			{
				FString Name = One, Value;
				One.Split(TEXT("="), &Name, &Value);
				Variable(*Name, Is);
				if (!Value.IsEmpty()) Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, *Name)].DefaultValue = Value;
			}
		}
		/** Its variables are there to be named by nodes, and its event graph runs each tick, from Ticks = Ticks + 1. */
		void Begin()
		{
			Compile();
			From(Event(TEXT("SimulatedTick")));
			Grow(TEXT("Ticks"));
		}

		FFrom Var(const TCHAR* Name) { return FFrom(Get(Name), Name); }
		void Give(UEdGraphNode* To, const TCHAR* In, const FFrom& What)
		{
			if (What.Node) Wire(What.Node, *What.Pin, To, In);
			else Say(To, In, *What.Pin);
		}
		void Give(UEdGraphNode* To, FPins Pins) { for (const auto& [Name, What] : Pins) Give(To, Name, What); }
		/** A node that works something out. */
		UEdGraphNode* Is(const TCHAR* Function, FPins Pins, UClass* Of = UKismetMathLibrary::StaticClass())
		{
			UEdGraphNode* Node = Call(Of, Function);
			Give(Node, Pins);
			return Node;
		}
		/** A node that does something, after the last. */
		UEdGraphNode* Does(const TCHAR* Function, FPins Pins, UClass* Of = UKismetSystemLibrary::StaticClass()) { return Do(Is(Function, Pins, Of)); }
		UEdGraphNode* Put(const TCHAR* Name, const FFrom& What)
		{
			UEdGraphNode* Node = Do(Set(Name));
			Give(Node, Name, What);
			return Node;
		}
		/** Name = Name * 10 + What, so what came in which order shows. */
		void Append(const TCHAR* Name, const FFrom& What, int32 By = 10) { Put(Name, Is(TEXT("Add_IntInt"), { { TEXT("A"), FFrom(Is(TEXT("Multiply_IntInt"), { { TEXT("A"), Var(Name) }, { TEXT("B"), By } })) }, { TEXT("B"), What } })); }

		/** The exec pins of a node by their order: a macro's have names the editor doesn't show. */
		const TCHAR* Exec(UEdGraphNode* Node, EEdGraphPinDirection Way, int32 Which)
		{
			for (const UEdGraphPin* Pin : Node->Pins)
				if (Pin->Direction == Way && Pin->PinType.PinCategory == S::PC_Exec && Which-- == 0) return *Kept.Add_GetRef(Pin->PinName.ToString());
			Fail(FString::Printf(TEXT("%s has too few exec pins"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString()));
			return TEXT("");
		}
		/** On to a node by its nth way in, and out of it by the nth way out. */
		UEdGraphNode* Into(UEdGraphNode* Node, int32 In = 0, int32 Way = 0)
		{
			Then(Last, Node, Out, Exec(Node, EGPD_Input, In));
			OutOf(Node, Way);
			return Node;
		}
		void OutOf(UEdGraphNode* Node, int32 Way) { From(Node, Exec(Node, EGPD_Output, Way)); }
		UEdGraphNode* If(const FFrom& What)
		{
			UEdGraphNode* Node = Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
			Give(Node, TEXT("Condition"), What);
			Do(Node);
			return Node;
		}
		/** What's drawn next is for one tick alone. Back() goes on for each. */
		void At(int32 Tick)
		{
			UEdGraphNode* Both = Do(Add<UK2Node_ExecutionSequence>([](UK2Node_ExecutionSequence*) {}));
			Before = Both;
			From(Both, TEXT("then_0"));
			If(Is(TEXT("EqualEqual_IntInt"), { { TEXT("A"), Var(TEXT("Ticks")) }, { TEXT("B"), Tick } }));
		}
		void Back() { From(Before, TEXT("then_1")); }

		/** A function's graph, whose nodes are drawn next. Its inputs and outputs, and which of the first are by reference. */
		UK2Node_FunctionEntry* Begins = nullptr;
		UK2Node_FunctionResult* Ends = nullptr;
		UEdGraph* Events = nullptr;
		void Function(const TCHAR* Name, std::initializer_list<TPair<const TCHAR*, FEdGraphPinType>> Takes, std::initializer_list<TPair<const TCHAR*, FEdGraphPinType>> Gives, bool bPure = false)
		{
			Events = Graph;
			Graph = FBlueprintEditorUtils::CreateNewGraph(Blueprint, Name, UEdGraph::StaticClass(), S::StaticClass());
			FBlueprintEditorUtils::AddFunctionGraph<UFunction>(Blueprint, Graph, true, nullptr);
			TArray<UK2Node_FunctionEntry*> Entry;
			Graph->GetNodesOfClass(Entry);
			Begins = Entry[0];
			if (bPure) Begins->AddExtraFlags(FUNC_BlueprintPure);
			for (const auto& [Pin, Type] : Takes) Begins->CreateUserDefinedPin(Pin, Type, EGPD_Output);
			Ends = Add<UK2Node_FunctionResult>([](UK2Node_FunctionResult*) {});
			for (const auto& [Pin, Type] : Gives) Ends->CreateUserDefinedPin(Pin, Type, EGPD_Input);
			From(Begins);
		}
		/** It returns, and the event graph is drawn again. */
		void Returns(FPins Pins)
		{
			Give(Ends, Pins);
			Then(Last, Ends, Out);
			Graph = Events;
			Compile();
		}
		/** ...or one of its parent's to override, as the editor's Override menu makes it: it starts with its Parent node. */
		UEdGraphNode* Override(const TCHAR* Name)
		{
			Events = Graph;
			Graph = FBlueprintEditorUtils::CreateNewGraph(Blueprint, Name, UEdGraph::StaticClass(), S::StaticClass());
			FBlueprintEditorUtils::AddFunctionGraph<UClass>(Blueprint, Graph, false, Blueprint->ParentClass);
			TArray<UK2Node_FunctionResult*> Result;
			TArray<UK2Node_CallParentFunction*> Parent;
			Graph->GetNodesOfClass(Result);
			Graph->GetNodesOfClass(Parent);
			if (Result.IsEmpty() || Parent.IsEmpty())
			{
				Fail(FString::Printf(TEXT("%s has no graph to override"), Name));
				return nullptr;
			}
			Ends = Result[0];
			Ends->FindPinChecked(S::PN_Execute)->BreakAllPinLinks();
			From(Parent[0]);
			return Parent[0];
		}
		/** What the parent does at an event that this Blueprint has one of its own for. */
		UEdGraphNode* Parent(const TCHAR* Name)
		{
			const UFunction* Its = Blueprint->ParentClass->FindFunctionByName(Name);
			return Do(Add<UK2Node_CallParentFunction>([Its](UK2Node_CallParentFunction* Node) { Node->SetFromFunction(Its); }));
		}
		/** A component of its Components tab, the first of which is its root. Of: the one it's under. */
		template <typename T>
		USCS_Node* Part(const TCHAR* Name, USCS_Node* Of, TFunctionRef<void(T*)> Set)
		{
			USCS_Node* Node = Blueprint->SimpleConstructionScript->CreateNode(T::StaticClass(), Name);
			Set(CastChecked<T>(Node->ComponentTemplate));
			Of ? Of->AddChildNode(Node) : Blueprint->SimpleConstructionScript->AddNode(Node);
			return Node;
		}
		UEdGraphNode* Own(const TCHAR* Name, FPins Pins) // A call of one of its own functions
		{
			UEdGraphNode* Node = Add<UK2Node_CallFunction>([Name](UK2Node_CallFunction* Is) { Is->FunctionReference.SetSelfMember(Name); });
			Give(Node, Pins);
			return Node;
		}

	private:
		UEdGraphNode* Before = nullptr;
	};

	/** A Blueprint that is drawn once, however often the scene that has it is made. */
	inline UClass* Blueprint(const FString& Name, UClass* Of, TFunctionRef<void(FDraw&)> Draw)
	{
		static TMap<FString, UClass*> Had;
		if (UClass** Is = Had.Find(Name)) return *Is;
		FDraw It(*(TEXT("BP_") + Name.Replace(TEXT("/"), TEXT("_"))), Of);
		Draw(It);
		UClass* Is = It.Compile();
		Drawn(It.Blueprint);
		Is->AddToRoot();
		It.Blueprint->AddToRoot();
		return Had.Add(Name, Is);
	}

	/** What an Actor has in a variable of its Blueprint's, set as its Details do, or the class's own Actor for a class's default. */
	template <typename T>
	void SetIn(AActor* Of, const TCHAR* Name, const T& Value)
	{
		const FProperty* Its = Of->GetClass()->FindPropertyByName(Name);
		if (!Its || Its->GetSize() != sizeof(T)) return Fail(FString::Printf(TEXT("%s has no such %s"), *Of->GetName(), Name));
		*Its->ContainerPtrToValuePtr<T>(Of) = Value;
	}

	/** A scene of one Actor of a Blueprint. */
	inline void Drawn(const FString& Name, double Seconds, const FString& Says, const FString& Of, TFunction<void(FDraw&)> Draw)
	{
		Scene(Name, Seconds, Says, [=]
		{
			UClass* Is = Blueprint(Name, ASimulatedActor::StaticClass(), [&Draw](FDraw& It)
			{
				It.Has(FDraw::Int(), TEXT("Ticks"));
				Draw(It);
			});
			Watch(TEXT("it"), PutOf(Is, FTransform::Identity), Of);
			Allow(TEXT("number"), 0.05);
			Allow(TEXT("place"), 0.05);
		});
	}
}
