#pragma once

#include "CoreMinimal.h"
#include "FoodService/Items/FoodPlateActor.h"
#include "CerealBowlActor.generated.h"

class UStaticMeshComponent;

/*
시리얼을 담는 그릇. 접시처럼 음식 슬롯을 쓰고, 우유를 부으면 우유 표면 메시가 보인다.
*/
UCLASS()
class THELASTCHECKIN_API ACerealBowlActor : public AFoodPlateActor
{
	GENERATED_BODY()

public:
	ACerealBowlActor();

	UFUNCTION(BlueprintPure, Category = "Food|Cereal")
	bool HasMilk() const
	{
		return bHasMilk;
	}

	// 우유를 붓는다. 이미 부었거나 시리얼이 담겨 있지 않으면 false.
	UFUNCTION(BlueprintCallable, Category = "Food|Cereal")
	bool PourMilk();

protected:
	virtual void BeginPlay() override;

	// 우유를 부었을 때 보일 표면. 기본은 숨김.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> MilkMesh;

private:
	bool bHasMilk = false;
};
