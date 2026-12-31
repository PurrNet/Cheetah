#include "CoreMinimal.h"
#include "Simulated.h"

// Ten functions, each written within the one before, are too many to write where the loop stands
UCLASS()
class AStep0 : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<int32> Eggs;
	virtual TArray<int32>& Held() { return Eggs; }
};

UCLASS()
class AStep1 : public AStep0
{
	GENERATED_BODY()
public:
	virtual TArray<int32>& Held() override { return Super::Held(); }
};

UCLASS()
class AStep2 : public AStep1
{
	GENERATED_BODY()
public:
	virtual TArray<int32>& Held() override { return Super::Held(); }
};

UCLASS()
class AStep3 : public AStep2
{
	GENERATED_BODY()
public:
	virtual TArray<int32>& Held() override { return Super::Held(); }
};

UCLASS()
class AStep4 : public AStep3
{
	GENERATED_BODY()
public:
	virtual TArray<int32>& Held() override { return Super::Held(); }
};

UCLASS()
class AStep5 : public AStep4
{
	GENERATED_BODY()
public:
	virtual TArray<int32>& Held() override { return Super::Held(); }
};

UCLASS()
class AStep6 : public AStep5
{
	GENERATED_BODY()
public:
	virtual TArray<int32>& Held() override { return Super::Held(); }
};

UCLASS()
class AStep7 : public AStep6
{
	GENERATED_BODY()
public:
	virtual TArray<int32>& Held() override { return Super::Held(); }
};

UCLASS()
class AStep8 : public AStep7
{
	GENERATED_BODY()
public:
	virtual TArray<int32>& Held() override { return Super::Held(); }
};

UCLASS()
class AStep9 : public AStep8
{
	GENERATED_BODY()
public:
	virtual TArray<int32>& Held() override { return Super::Held(); }
};

UCLASS()
class AOnSteps : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() AStep9* Other = nullptr;
	SIMULATE() void Go()
	{
		if (Other) for (int32& Egg : Other->Held()) Egg += 1;
	}
};
