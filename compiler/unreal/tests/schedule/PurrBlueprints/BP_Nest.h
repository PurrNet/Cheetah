// Generated from the Blueprint /Game/Yard/BP_Nest.BP_Nest by the Cheetah plugin. Do not edit: edit the Blueprint.
UCLASS() class ABP_Nest_C : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Eggs;
	UPROPERTY() ABP_Nest_C* Next;
	SIMULATE() void Lay()
	{
		if (Next)
		{
			Next->Eggs += 1;
		}
	}
};
