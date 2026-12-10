#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/Interaction/Interactable.h"
#include "HKPhysicsPickupActor.generated.h"

class UStaticMeshComponent;
UCLASS()
class THELASTCHECKIN_API AHKPhysicsPickupActor : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	AHKPhysicsPickupActor();

	UFUNCTION(BlueprintPure, Category="Housekeeping|Pickup")
	bool IsCarried() const
	{
		return Carrier.IsValid();
	}
	
	/*
	잡을 때 기울기 무시하고 똑바로 세움
	*/
	bool ShouldStayUprightWhileCarried() const
	{
		return bUprightWhileCarried;
	}

	UFUNCTION(BlueprintPure, Category="Housekeeping|Pickup")
	bool CanBePickedUp() const;

	FText GetPickupPrompt() const
	{
		return PickupPrompt;
	}

	UStaticMeshComponent* GetMesh() const
	{
		return Mesh;
	}

	virtual void NotifyPickedUp(AActor* InCarrier);
	virtual void NotifyReleased(bool bThrown);

	/*
	Interactable
	*/
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual bool CanUse_Implementation(AActor* Interactor) const override;
	virtual FText GetUsePrompt_Implementation(AActor* Interactor) const override;
	virtual bool Use_Implementation(AActor* Interactor) override;

protected:

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Housekeeping|Pickup")
	FText PickupPrompt;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Housekeeping|Pickup")
	bool bCanBePickedUp = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Housekeeping|Pickup")
	bool bRestUntilPickedUp = false;

	/*
	bRestUntilPickedUp일 때, 내려놓거나 던진 뒤 멈추면 다시 물리를 끈다.
	다른 물건을 들고 부딪혀도 밀리지 않게 하기 위함.
	*/
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Housekeeping|Pickup|Rest", meta=(EditCondition="bRestUntilPickedUp"))
	bool bRestAgainAfterRelease = true;

	// 이 속도보다 느리면 멈춘 것으로 본다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Housekeeping|Pickup|Rest", meta=(EditCondition="bRestUntilPickedUp", ClampMin=0, Units="cm/s"))
	float RestLinearSpeed = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Housekeeping|Pickup|Rest", meta=(EditCondition="bRestUntilPickedUp", ClampMin=0, Units="deg/s"))
	float RestAngularSpeed = 15.0f;

	// 이 시간 동안 계속 멈춰 있어야 물리를 끈다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Housekeeping|Pickup|Rest", meta=(EditCondition="bRestUntilPickedUp", ClampMin=0.05, Units="s"))
	float RestDelay = 0.3f;


	/*
	C++에서 호출하고 BP에서 구현
	*/
	UFUNCTION(BlueprintImplementableEvent, Category="Housekeeping|Pickup", meta=(DisplayName="On Picked Up"))
	void BP_OnPickedUp(AActor* InCarrier);

	UFUNCTION(BlueprintImplementableEvent, Category="Housekeeping|Pickup", meta=(DisplayName="On Released"))
	void BP_OnReleased(bool bThrown);
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Housekeeping|Pickup")
	bool bUprightWhileCarried = false;

private:
	void StartRestCheck();
	void StopRestCheck();
	void TickRestCheck();

	TWeakObjectPtr<AActor> Carrier;

	FTimerHandle RestCheckTimer;
	float RestElapsed = 0.0f;
};
