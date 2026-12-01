#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/Interaction/Interactable.h"
#include "FoodDisposalActor.generated.h"

class UStaticMeshComponent;
class UBoxComponent;
class UHKCarryComponent;
class AHKPhysicsPickupActor;

// 음식과 서빙용 접시를 폐기하는 시설.
UCLASS()
class THELASTCHECKIN_API AFoodDisposalActor
	: public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	AFoodDisposalActor();

	virtual bool CanInteract_Implementation(AActor* Interactor) const override;

	virtual bool CanInteractWhileCarrying_Implementation(AActor* Interactor) const override;

	virtual FText GetInteractPrompt_Implementation(AActor* Interactor) const override;

	virtual void Interact_Implementation(AActor* Interactor) override;

protected:
	// 외형 메시는 자식 BP에서 지정한다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> DisposalMesh;

	// 폐기함을 바라보는지 판정하는 영역.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> InteractionBox;

private:
	// 플레이어가 들고 있는 물건 중 폐기 가능한 대상을 찾는다.
	AHKPhysicsPickupActor* FindHeldItem(AActor* Interactor, UHKCarryComponent*& OutCarry) const;

	// 운반 해제와 폐기 과정에서 중복 실행을 막는다.
	bool bDisposing = false;
};