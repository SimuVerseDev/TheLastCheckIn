#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Systems/Day/Desktop/DesktopSurfaceWidget.h"
#include "Systems/Day/Rooms/RoomActor.h"
#include "Blueprint/WidgetTree.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCheckInRoomListTest, "TheLastCheckIn.Desktop.CheckInRoomList",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCheckInRoomListTest::RunTest(const FString&)
{
	auto Class = LoadClass<UDesktopSurfaceWidget>(nullptr,
		TEXT("/Game/Systems/Day/CheckIn/HUD/CheckIn/WBP_CheckInSidebar.WBP_CheckInSidebar_C"));
	if (!TestNotNull(TEXT("Check-in sidebar asset loads"), Class)) return false;
	const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	if (!TestNotNull(TEXT("Test world created"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Sidebar = CreateWidget<UDesktopSurfaceWidget>(World, Class);
	if (!TestNotNull(TEXT("Sidebar created"), Sidebar)) return false;
	TestEqual(TEXT("Sidebar uses check-in layout"), Sidebar->LayoutMode, 2);
	auto* Grid = Cast<UUniformGridPanel>(Sidebar->GetWidgetFromName(TEXT("RoomGrid")));
	if (!TestNotNull(TEXT("Authored room grid exists"), Grid)) return false;

	auto* Number = FindFProperty<FIntProperty>(ARoomActor::StaticClass(), TEXT("RoomNumber"));
	auto* Unlocked = FindFProperty<FBoolProperty>(ARoomActor::StaticClass(), TEXT("bUnlocked"));
	auto* State = FindFProperty<FEnumProperty>(ARoomActor::StaticClass(), TEXT("RoomState"));
	if (!Number || !Unlocked || !State) return false;
	auto SetState = [State](ARoomActor* Room, ERoomState Value)
	{
		State->GetUnderlyingProperty()->SetIntPropertyValue(
			State->ContainerPtrToValuePtr<void>(Room), static_cast<int64>(Value));
	};
	auto SpawnRoom = [&](int32 RoomNumber, bool bUnlocked, ERoomState RoomState)
	{
		auto* Room = World->SpawnActor<ARoomActor>();
		Number->SetPropertyValue_InContainer(Room, RoomNumber);
		Unlocked->SetPropertyValue_InContainer(Room, bUnlocked);
		SetState(Room, RoomState);
		return Room;
	};
	SpawnRoom(201, true, ERoomState::Assigned);
	auto* LockedRoom = SpawnRoom(202, false, ERoomState::Available);
	auto* AvailableRoom = SpawnRoom(203, true, ERoomState::Available);
	SpawnRoom(204, true, ERoomState::Available);

	auto CheckOrder = [&](const TArray<int32>& Expected)
	{
		Sidebar->RefreshData();
		TMap<int32, int32> VisiblePositions;
		for (UWidget* Card : Grid->GetAllChildren())
		{
			if (Card->GetVisibility() == ESlateVisibility::Collapsed) continue;
			const auto* CardNumber = FindFProperty<FIntProperty>(Card->GetClass(), TEXT("RoomNumber"));
			const auto* Slot = Cast<UUniformGridSlot>(Card->Slot);
			if (!CardNumber || !Slot) continue;
			VisiblePositions.Add(Slot->GetRow() * 2 + Slot->GetColumn(), CardNumber->GetPropertyValue_InContainer(Card));
		}
		TestEqual(TEXT("Only unlocked, existing rooms occupy the grid"), VisiblePositions.Num(), Expected.Num());
		for (int32 Index = 0; Index < Expected.Num(); ++Index)
		{
			const int32* Actual = VisiblePositions.Find(Index);
			TestTrue(TEXT("No gaps in visible grid positions"), Actual != nullptr);
			if (Actual) TestEqual(TEXT("Available rooms first, then room number"), *Actual, Expected[Index]);
		}
	};
	CheckOrder({203, 204, 201});
	LockedRoom->UnlockRoom();
	CheckOrder({202, 203, 204, 201});
	SetState(AvailableRoom, ERoomState::Occupied);
	CheckOrder({202, 204, 201, 203});
	Unlocked->SetPropertyValue_InContainer(LockedRoom, false);
	CheckOrder({204, 201, 203});
	return true;
}
#endif
