#include "EnginePCH.h"
#include "Game/EscapeHUD.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "Game/ItemTable.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/SurvivorHealthComponent.h"
#include "Game/Survivor/InventoryComponent.h"
#include "Game/Survivor/WeaponComponent.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/World/PickupActor.h"
#include "GameFramework/PlayerController.h"
#include "UI/Image.h"
#include "UI/TextBlock.h"
#include "Camera/CameraComponent.h"
#include "Math/MathUtility.h"
#include "Engine/World.h"
#include "Network/ReplicationManager.h"
#include "UI/UserWidget.h"
#include <cmath>
#include <format>

namespace
{
	const char* StateName(ELifeState State)
	{
		switch (State)
		{
		case ELifeState::Alive:  return "생존";
		case ELifeState::Downed: return "빈사";
		case ELifeState::Dead:   return "사망";
		}
		return "";
	}

	int32 Round(float Value) { return static_cast<int32>(std::lround(Value)); }

	constexpr float DesignHalfHeight = 540.0f;      // 위젯 디자인 높이 1080의 절반
	constexpr float CrosshairMinGap = 6.0f;         // 디자인 px
	constexpr float CrosshairBarLength = 14.0f;
	constexpr float HitMarkerTime = 0.15f;          // 맞힌 뒤 빨간색 유지 (s)
}

AEscapeHUD::AEscapeHUD()
{
	PrimaryActorTick.bCanEverTick = true;
	WidgetAssetPath = "UI/DebugHUD.widget";
}

void AEscapeHUD::SetLine(int32 Index, const FString& Text)
{
	UUserWidget* Widget = GetWidget();
	if (!Widget) return;
	if (UTextBlock* Line = Widget->GetWidget<UTextBlock>(std::format("Line{}", Index)))
		Line->SetText(Text);
}

void AEscapeHUD::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	APlayerController* PC = GetOwningPlayerController();
	ASurvivorCharacter* Survivor = PC ? Cast<ASurvivorCharacter>(PC->GetPawn()) : nullptr;
	if (!Survivor)
	{
		for (int32 i = 0; i < LineCount; ++i) SetLine(i, "");
		return;
	}

	// 0: 체력
	if (USurvivorHealthComponent* Health = Survivor->GetHealth())
	{
		if (Health->IsDead())
			SetLine(0, std::format("[{}] 부활까지 {}초", StateName(Health->GetState()),
				static_cast<int32>(std::ceil(Survivor->GetRespawnTimeLeft()))));
		else if (Health->IsDowned())
			SetLine(0, std::format("[{}] 빈사 체력 {}", StateName(Health->GetState()), Round(Health->GetDownedHealth())));
		else
			SetLine(0, std::format("[{}] 체력 {} + 임시 {}", StateName(Health->GetState()),
				Round(Health->GetHealth()), Round(Health->GetTempHealth())));
	}

	// 1: 들고 있는 것 / 2: 슬롯 목록
	if (UInventoryComponent* Inventory = Survivor->GetInventory())
	{
		const ESlot Current = Inventory->GetCurrentSlot();
		FString Held = "-";
		if (Current != ESlot::None)
		{
			const UWeaponComponent* Weapon = Survivor->GetWeapon();
			const FInventorySlot* Pistol = Weapon ? Weapon->GetDownedPistol() : nullptr;
			const FInventorySlot& Slot = Pistol ? *Pistol : Inventory->GetSlot(Current);
			const FItemDef& Def = GetItemDef(Slot.Id);
			if (Def.IsGun())
				Held = Def.HasInfiniteReserve()
					? std::format("{}  {} / 무한", Def.Name, Slot.Clip)
					: std::format("{}  {} / {}", Def.Name, Slot.Clip, Slot.Reserve);
			else
				Held = Def.Name;
		}
		if (Inventory->IsSwitching()) Held += "  (교체 중)";
		if (UWeaponComponent* Weapon = Survivor->GetWeapon())
		{
			if (Weapon->IsReloading()) Held += std::format("  재장전 {}%", Round(Weapon->GetReloadProgress() * 100.0f));
			if (Weapon->IsAiming()) Held += "  (조준)";
		}
		SetLine(1, Held);

		FString Slots;
		for (int32 i = 0; i < static_cast<int32>(ESlot::Count); ++i)
		{
			const ESlot SlotIndex = static_cast<ESlot>(i);
			const FInventorySlot& Slot = Inventory->GetSlot(SlotIndex);
			const char* Name = Slot.Id == EItemId::None ? "-" : GetItemDef(Slot.Id).Name;
			Slots += SlotIndex == Current ? std::format("[{}:{}] ", i + 1, Name) : std::format(" {}:{}  ", i + 1, Name);
		}
		SetLine(2, Slots);
	}

	// 3: 상호작용 진행
	UInteractionComponent* Interaction = Survivor->GetInteraction();
	if (Interaction && Interaction->IsBusy())
		SetLine(3, std::format("{} {}%", Interaction->GetText(), Round(Interaction->GetProgress() * 100.0f)));
	else
		SetLine(3, "");

	// 4: 자세
	{
		// 앉기 상태 + 디버그 상태 (F6 좀비 정지)
		FString State = Survivor->IsCrouching() ? "앉음" : "";
		if (AZombieActor::bDebugFreezeAI) State += State.empty() ? "[F6] 좀비 정지 중" : "   [F6] 좀비 정지 중";
		SetLine(4, State);
	}
	UpdateCrosshair(Survivor);
	UpdateAimInfo(Survivor);

	// 5: 마지막 명중 (2초간)
	UWeaponComponent* Weapon = Survivor->GetWeapon();
	if (Weapon && Weapon->GetLastHitAge() < 2.0f)
		SetLine(5, std::format("명중: {}", Weapon->GetLastHitText()));
	else
		SetLine(5, "");
}

void AEscapeHUD::UpdateCrosshair(ASurvivorCharacter* Survivor)
{
	UUserWidget* Widget = GetWidget();
	if (!Widget) return;
	UImage* Bars[4] = {
		Widget->GetWidget<UImage>("CrossT"), Widget->GetWidget<UImage>("CrossB"),
		Widget->GetWidget<UImage>("CrossL"), Widget->GetWidget<UImage>("CrossR") };
	UImage* Dot = Widget->GetWidget<UImage>("CrossDot");

	UWeaponComponent* Weapon = Survivor->GetWeapon();
	const float Spread = Weapon ? Weapon->GetCurrentSpreadDeg() : -1.0f;
	const bool bGun = Spread >= 0.0f && !Weapon->IsAiming();

	// 탄퍼짐 반각이 화면에서 차지하는 거리 (세로 FOV 기준)
	float Gap = CrosshairMinGap;
	if (bGun)
	{
		const UCameraComponent* Camera = Survivor->GetCamera();
		const float Fov = Camera ? Camera->GetFieldOfView() : 60.0f;
		const float HalfFovTan = std::tan(FMath::DegreesToRadians(Fov) * 0.5f);
		if (HalfFovTan > 0.0f)
			Gap = std::max(CrosshairMinGap, std::tan(FMath::DegreesToRadians(Spread)) / HalfFovTan * DesignHalfHeight);
	}
	const float Offset = Gap + CrosshairBarLength * 0.5f;
	const float Positions[4][2] = { { 0.0f, -Offset }, { 0.0f, Offset }, { -Offset, 0.0f }, { Offset, 0.0f } };

	const bool bHit = Weapon && Weapon->GetLastHitAge() < HitMarkerTime;
	const FLinearColor Color = bHit ? FLinearColor(1.0f, 0.2f, 0.2f, 1.0f) : FLinearColor(1.0f, 1.0f, 1.0f, 0.9f);
	const int32 Shown = static_cast<int32>(EUIVisibility::HitTestInvisible);
	const int32 Hidden = static_cast<int32>(EUIVisibility::Collapsed);

	for (int32 i = 0; i < 4; ++i)
	{
		if (!Bars[i]) continue;
		Bars[i]->Visibility = bGun ? Shown : Hidden;
		Bars[i]->Offsets.X = Positions[i][0];
		Bars[i]->Offsets.Y = Positions[i][1];
		Bars[i]->ColorAndOpacity = Color;
	}
	if (Dot)
	{
		Dot->Visibility = (Weapon && Weapon->IsAiming()) ? Hidden : Shown;
		Dot->ColorAndOpacity = Color;
	}
}

void AEscapeHUD::UpdateAimInfo(ASurvivorCharacter* Survivor)
{
	UUserWidget* Widget = GetWidget();
	if (!Widget) return;
	UTextBlock* AimInfo = Widget->GetWidget<UTextBlock>("AimInfo");
	if (!AimInfo) return;

	// 조준점이 닿는 픽업의 이름과 탄약을 조준점 바로 아래에 띄운다 (애셋이 붙기 전까지 박스만 보여서)
	FString Text;
	const UWorld* World = Survivor->GetWorld();
	const APickupActor* Pickup = World && World->IsNetClient()
		? Cast<APickupActor>(World->GetReplicationManager()->FindActorByNetId(Survivor->GetNetworkAimPickupId()))
		: Cast<APickupActor>(Survivor->TraceInteractTarget(GameTuning::InteractTraceDistance));
	if (Pickup && !Pickup->IsTakenBy(Survivor))
	{
		switch (Pickup->Type)
		{
		case EPickupType::Item:
			if (!Pickup->Item.IsEmpty())
			{
				const FItemDef& Def = GetItemDef(Pickup->Item.Id);
				if (!Def.IsGun())
					Text = Def.Name;
				else if (Def.HasInfiniteReserve())
					Text = std::format("{}  {} / 무한", Def.Name, Pickup->Item.Clip);
				else
					Text = std::format("{}  {} / {}", Def.Name, Pickup->Item.Clip, Pickup->Item.Reserve);
				if (Pickup->bInfinite) Text += "  (무한)";
			}
			break;
		case EPickupType::Ammo:
			Text = "탄약 더미";
			break;
		case EPickupType::Augment:
			Text = "증강";
			break;
		}
	}
	AimInfo->SetText(Text);
}
