#pragma once
#include "CoreMinimal.h"
#include "Systems/Day/Housekeeping/Core/Dirt/HKDirtComponent.h"
#include "HKBedMakeEvaluator.generated.h"
class AHKBlanketActor;
class UBoxComponent;

UCLASS(ClassGroup=(Housekeeping), meta=(BlueprintSpawnableComponent))
class THELASTCHECKIN_API UHKBedMakeEvaluator : public UHKDirtComponent
{
	GENERATED_BODY()

public:
	UHKBedMakeEvaluator();

	virtual void ApplyDirt(FRandomStream& Random) override;
	
	virtual void ClearDirt() override;

	/*
	평가요소
	*/
	UFUNCTION(BlueprintPure, Category="Housekeeping|Dirt|Bed")
	float GetCoverRatio() const
	{
		return LastCoverRatio;
	}

	UFUNCTION(BlueprintPure, Category="Housekeeping|Dirt|Bed")
	float GetFlatness() const
	{
		return LastFlatness;
	}
	
protected:
	virtual void BeginPlay() override;
	virtual float EvaluateDirt() const override;

	UPROPERTY(EditAnywhere, Category="Housekeeping|Dirt|Bed")
	TObjectPtr<AHKBlanketActor> Blanket;
	
	UPROPERTY(EditAnywhere, Category="Housekeeping|Dirt|Bed")
	FName BedTopTag = TEXT("BedTop");
	
	UPROPERTY(EditAnywhere, Category="Housekeeping|Dirt|Bed", meta=(ClampMin=0, Units="cm"))
	float AutoFindRadius = 400.0f;
	
	UPROPERTY(EditAnywhere, Category="Housekeeping|Dirt|Bed", meta=(ClampMin=1, ClampMax=32))
	int32 CoverGridX = 6;
	
	UPROPERTY(EditAnywhere, Category="Housekeeping|Dirt|Bed", meta=(ClampMin=1, ClampMax=32))
	int32 CoverGridY = 8;

	UPROPERTY(EditAnywhere, Category="Housekeeping|Dirt|Bed", meta=(ClampMin=0, ClampMax=1))
	float CoverWeight = 0.7f;
	
	UPROPERTY(EditAnywhere, Category="Housekeeping|Dirt|Bed", meta=(ClampMin=1, Units="cm"))
	float MaxHeightDeviation = 6.0f;
	
	UPROPERTY(EditAnywhere, Category="Housekeeping|Dirt|Bed", meta=(ClampMin=1))
	int32 MinParticlesPerCell = 3;
	
	UPROPERTY(EditAnywhere, Category="Housekeeping|Dirt|Scatter", meta=(ClampMin=0, Units="cm"))
	float ScatterOffset = 50.0f;
	
	UPROPERTY(EditAnywhere, Category="Housekeeping|Dirt|MakeBed")
	bool bAutoMakeBed = true;

	UPROPERTY(EditAnywhere, Category="Housekeeping|Dirt|MakeBed", meta=(ClampMin=0, ClampMax=1))
	float SpreadRatio = 0.85f;
	
	UPROPERTY(EditAnywhere, Category="Housekeeping|Dirt|MakeBed", meta=(Units="deg"))
	float MadeBlanketYaw = 90.0f;
	
	UPROPERTY(EditAnywhere, Category="Housekeeping|Dirt|MakeBed", meta=(ClampMin=0.05, Units="s"))
	float MakeBedDuration = 0.4f;
	
	UPROPERTY(EditAnywhere, Category="HouseKeeping|Dirt|MakeBed", meta=(ClampMin=0.05, Units="s"))
	float MadeCheckInterval = 0.25f;

private:
	UPROPERTY(Transient)
	TObjectPtr<UBoxComponent> BedArea;
	
	void CheckBedMade();
	bool IsSpreadOnBed() const;
	FTimerHandle MadeCheckTimer;
	
	// DEBUG
	mutable float LastCoverRatio = 0.0f;
	mutable float LastFlatness = 0.0f;
};