#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "ChaseDoll.generated.h"

UENUM(BlueprintType)
enum class EChaseDollState : uint8
{
	Idle,
	Chasing,
	Caught
};

UCLASS()
class THELASTCHECKIN_API AChaseDoll : public ACharacter
{
	GENERATED_BODY()
	
public:
	AChaseDoll();
	virtual void Tick(float DeltaTime) override;
	
	UFUNCTION(BlueprintCallable, Category = "ChaseDoll")
	void StartChase();
	
	UFUNCTION(BlueprintCallable, Category = "ChaseDoll")
	bool IsSeenByPlayer() const
	{
		return bSeen;
	}
	
	UFUNCTION(BlueprintImplementableEvent, Category = "ChaseDoll")
	void OnSeenChanged(bool bNowSeen);
	UFUNCTION(BlueprintImplementableEvent, Category = "ChaseDoll")
	void OnCaughtPlayer();
	
protected:
	virtual void BeginPlay() override;
	
	UPROPERTY(EditAnywhere, Category = "ChaseDoll", meta = (ClampMin = "0.1"))
	float SpeedMultiplier = 1.3f;

	UPROPERTY(EditAnywhere, Category = "ChaseDoll", meta = (Units = "cm"))
	float CatchDistance = 90.f;
	
	UPROPERTY(EditAnywhere, Category = "ChaseDoll")
	bool bChaseOnBeginPlay = false;
	
	/*
	머리 / 몸통 / 발. 하나라도 보이면 true
	*/
	UPROPERTY(EditAnywhere, Category = "ChaseDoll|Look", meta = (MakeEditWidget))
	TArray<FVector> LookPoints = 
	{
		FVector(0, 0, 60), FVector::ZeroVector, FVector(0, 0, -60)
	};

private:
	bool CheckSeen() const;
	void SetSeen(bool bNewSeen);
	void Catch();

	EChaseDollState State = EChaseDollState::Idle;
	bool bSeen = false;
};