#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "KitchenKnifeComponent.generated.h"

/*
이 컴포넌트가 붙은 물건은 칼로 취급한다.
칼을 든 채 도마 위 재료를 바라보고 E를 누르면 재료가 손질된다.
*/
UCLASS(ClassGroup = (Food), meta = (BlueprintSpawnableComponent))
class THELASTCHECKIN_API UKitchenKnifeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UKitchenKnifeComponent();

	// Interactor가 손에 든 칼 (없으면 nullptr)
	static UKitchenKnifeComponent* FindHeldBy(const AActor* Interactor);
};
