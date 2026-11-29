#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/Interaction/Interactable.h"
#include "CerealDispenserActor.generated.h"

class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCerealDispenserFilled);

/*
시리얼 박스(UCerealBoxComponent)를 든 채 E를 누르면 통 안의 시리얼이 나타난다.
*/
UCLASS()
class THELASTCHECKIN_API ACerealDispenserActor : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	ACerealDispenserActor();

	UFUNCTION(BlueprintPure, Category = "Food|Cereal")
	bool IsFilled() const
	{
		return bFilled;
	}

	// 상태를 직접 바꿀 때 사용 (테스트, 다음 날 초기화 등)
	UFUNCTION(BlueprintCallable, Category = "Food|Cereal")
	void SetFilled(bool bNewFilled);

	UPROPERTY(BlueprintAssignable, Category = "Food|Cereal")
	FOnCerealDispenserFilled OnCerealFilled;

	/*
	Interactable
	*/
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual bool CanInteractWhileCarrying_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(AActor* Interactor) const override;
	virtual void Interact_Implementation(AActor* Interactor) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	// 디스펜서 본체 (충돌·상호작용 대상)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> DispenserMesh;

	// 통 안에 담긴 시리얼. 채우기 전에는 숨겨져 있다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> CerealFillMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food|Cereal")
	FText FillPrompt = NSLOCTEXT("Food", "FillCereal", "시리얼 채우기");

	// 레벨에 배치할 때 처음부터 채워 둘지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cereal")
	bool bStartFilled = false;

private:
	// 박스 메시가 있으면 그 메시로, 없으면 BP 기본 메시·머티리얼로 되돌린다.
	void ApplyFillMesh(UStaticMesh* BoxFillMesh);

	// BP에 지정된 기본 시리얼 메시와 머티리얼 오버라이드 (BeginPlay에서 저장)
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> DefaultFillMesh;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> DefaultFillMaterials;

	bool bFilled = false;
};
