#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/Interaction/Interactable.h"
#include "CerealDispenserActor.generated.h"

class AFoodPlateActor;
class UCerealBoxComponent;
class UFoodDefinition;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCerealDispenserFilled);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCerealDispenserServed, int32, RemainingServings);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCerealDispenserEmptied);

/*
시리얼 박스(UCerealBoxComponent)를 든 채 E를 누르면 박스의 인분만큼 채워진다.
빈 접시를 든 채 E를 누르면 시리얼 음식 한 개가 접시에 담기고 남은 양이 줄어든다.
담긴 접시는 기존 뷔페 흐름(트레이에 옮기기 → 손님이 가져감)을 그대로 따른다.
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
		return RemainingServings > 0;
	}

	UFUNCTION(BlueprintPure, Category = "Food|Cereal")
	int32 GetRemainingServings() const
	{
		return RemainingServings;
	}

	UFUNCTION(BlueprintPure, Category = "Food|Cereal")
	UFoodDefinition* GetCurrentFood() const
	{
		return CurrentFood.Get();
	}

	// 상태를 직접 바꿀 때 사용 (테스트, 다음 날 초기화 등). 채울 때는 StartCerealFood를 StartServings만큼 채운다.
	UFUNCTION(BlueprintCallable, Category = "Food|Cereal")
	void SetFilled(bool bNewFilled);

	UPROPERTY(BlueprintAssignable, Category = "Food|Cereal")
	FOnCerealDispenserFilled OnCerealFilled;

	UPROPERTY(BlueprintAssignable, Category = "Food|Cereal")
	FOnCerealDispenserServed OnCerealServed;

	UPROPERTY(BlueprintAssignable, Category = "Food|Cereal")
	FOnCerealDispenserEmptied OnCerealEmptied;

	/*
	Interact : E키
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

	// 통 안에 담긴 시리얼. 비어 있을 때는 숨겨져 있다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> CerealFillMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food|Cereal")
	FText FillPrompt = NSLOCTEXT("Food", "FillCereal", "시리얼 채우기");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Food|Cereal")
	FText ServePrompt = NSLOCTEXT("Food", "ServeCereal", "시리얼 담기");

	// 레벨에 배치할 때 처음부터 채워 둘지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cereal")
	bool bStartFilled = false;

	// 처음부터 채워 두거나 SetFilled(true)로 채울 때 쓰는 음식과 인분
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cereal")
	TObjectPtr<UFoodDefinition> StartCerealFood;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Food|Cereal", meta = (ClampMin = "1"))
	int32 StartServings = 6;

private:
	// 박스로 채울 수 있는지 (비어 있고, 박스에 조리 없이 먹을 수 있는 음식이 지정돼 있어야 한다)
	bool CanFillFrom(const UCerealBoxComponent* Box) const;

	// 손에 든 접시에 담을 수 있는지
	bool CanServeTo(const AFoodPlateActor* Plate) const;

	void Fill(UFoodDefinition* Food, int32 Servings, UStaticMesh* BoxFillMesh);
	void ServeTo(AFoodPlateActor* Plate);
	void Empty();

	// 박스 메시가 있으면 그 메시로, 없으면 BP 기본 메시·머티리얼로 되돌린다.
	void ApplyFillMesh(UStaticMesh* BoxFillMesh);

	// Interactor가 손에 든 접시 (없으면 nullptr)
	static AFoodPlateActor* FindHeldPlate(const AActor* Interactor);

	static bool IsServableFood(const UFoodDefinition* Food);

	// BP에 지정된 기본 시리얼 메시와 머티리얼 오버라이드 (BeginPlay에서 저장)
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> DefaultFillMesh;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> DefaultFillMaterials;

	UPROPERTY(Transient)
	TObjectPtr<UFoodDefinition> CurrentFood;

	int32 RemainingServings = 0;

	bool bServing = false;
};
