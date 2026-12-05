#include "EnginePCH.h"
#include "Game/EscapeHUD.h"
#include "Components/ScriptComponent.h"
#include "Game/Survivor/SurvivorPlayerController.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Game/ItemTable.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/Survivor/InventoryComponent.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/SurvivorHealthComponent.h"
#include "Game/Survivor/WeaponComponent.h"
#include "Game/World/PickupActor.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "GameFramework/PlayerController.h"
#include "Math/MathUtility.h"
#include "Network/LanProtocol.h"
#include "Network/ReplicationManager.h"
#include "UI/Image.h"
#include "UI/TextBlock.h"
#include "UI/UserWidget.h"

#include <array>
#include <cmath>
#include <format>

namespace
{
	constexpr int32 TeamCardCount = 3;
	constexpr int32 SlotCount = static_cast<int32>(ESlot::Count);
	constexpr float DesignHalfHeight = 540.0f;
	constexpr float CrosshairMinGap = 6.0f;
	constexpr float CrosshairBarLength = 14.0f;
	constexpr float HitMarkerTime = 0.15f;
	constexpr float RespawnVignetteIntensity = 0.65f;
	constexpr float AimVignetteIntensity = 1.2f;   // 정조준: 스코프처럼 가장자리를 강하게 어둡게 한다

	constexpr auto HealthFill = "Content/UI/HUD/Gauges/Fill_Green.png";
	constexpr auto DangerFill = "Content/UI/HUD/Gauges/Fill_Red.png";

	template <typename T>
	T* FindChild(const UPanelWidget& Panel, const FString& Name)
	{
		return Cast<T>(Panel.FindWidget(Name));
	}

	void SetShown(UWidget& Widget, bool bShown)
	{
		Widget.Visibility = static_cast<int32>(bShown ? EUIVisibility::HitTestInvisible : EUIVisibility::Collapsed);
	}

	void SetText(const UPanelWidget& Panel, const FString& Name, const FString& Text)
	{
		if (UTextBlock* Label = FindChild<UTextBlock>(Panel, Name))
			Label->SetText(Text);
	}

	int32 Round(float Value)
	{
		return static_cast<int32>(std::lround(Value));
	}

	std::string_view GetItemIcon(EItemId Id)
	{
		switch (Id)
		{
		case EItemId::Pistol:       return "Content/UI/HUD/Icons/P220.png";
		case EItemId::SMG:          return "Content/UI/HUD/Icons/Uzi.png";
		case EItemId::AssaultRifle: return "Content/UI/HUD/Icons/M16.png";
		case EItemId::Shotgun:      return "Content/UI/HUD/Icons/SPAS.png";
		case EItemId::Sniper:       return "Content/UI/HUD/Icons/MilitarySniper.png";
		case EItemId::Axe:          return "Content/UI/HUD/Icons/FireAxe.png";
		case EItemId::Katana:       return "Content/UI/HUD/Icons/Katana.png";
		case EItemId::Machete:      return "Content/UI/HUD/Icons/Machete.png";
		case EItemId::Medkit:       return "Content/UI/HUD/Icons/FirstAidKit.png";
		case EItemId::Pills:        return "Content/UI/HUD/Icons/PainPills.png";
		case EItemId::Adrenaline:   return "Content/UI/HUD/Icons/Adrenaline.png";
		default:                   return {};
		}
	}

	void UpdateItemIcon(const UPanelWidget& Panel, const FString& Name, EItemId Id)
	{
		if (UImage* Icon = FindChild<UImage>(Panel, Name))
		{
			const std::string_view Path = GetItemIcon(Id);
			SetShown(*Icon, !Path.empty());
			if (!Path.empty()) Icon->SetTexturePath(Path);
		}
	}

	void UpdateHealth(UPanelWidget& Card, const ASurvivorCharacter* Survivor)
	{
		const USurvivorHealthComponent* Health = Survivor ? Survivor->GetHealth() : nullptr;
		SetShown(Card, Health != nullptr);
		if (!Health) return;

		float Permanent = 0.0f;
		float Total = 0.0f;
		bool bDanger = false;
		FString Value;

		if (Health->IsDead())
		{
			Value = "사망";
		}
		else if (Health->IsDowned())
		{
			const float Maximum = GameTuning::DownedMaxHealth;
			Permanent = Maximum > 0.0f ? Health->GetDownedHealth() / Maximum : 0.0f;
			Total = Permanent;
			bDanger = true;
			Value = std::format("빈사 {}", Round(Health->GetDownedHealth()));
		}
		else
		{
			const float Maximum = Health->GetMaxHealth();
			const float TotalHealth = Health->GetTotalHealth();
			Permanent = Maximum > 0.0f ? Health->GetHealth() / Maximum : 0.0f;
			Total = Maximum > 0.0f ? TotalHealth / Maximum : 0.0f;
			bDanger = TotalHealth < GameTuning::LowHealthThreshold;
			Value = std::format("{}", Round(TotalHealth));
		}

		SetText(Card, "HealthValue", Value);
		if (UImage* Fill = FindChild<UImage>(Card, "HealthFill"))
		{
			Fill->SetTexturePath(bDanger ? DangerFill : HealthFill);
			Fill->SetHorizontalFill(0.0f, Permanent);
		}

		// 임시 체력은 실제 체력 끝에서 이어서 표시한다.
		if (UImage* Fill = FindChild<UImage>(Card, "TemporaryFill"))
		{
			Fill->SetHorizontalFill(Permanent, Total);
			SetShown(*Fill, Total > Permanent);
		}
	}

	void UpdateTeam(const UPanelWidget& Root, const ASurvivorCharacter& Local)
	{
		std::array<const ASurvivorCharacter*, TeamCardCount> Teammates{};
		int32 Count = 0;
		if (const UWorld* World = Local.GetWorld())
		{
			for (const ULevel* Level : World->GetLevels())
			{
				for (AActor* Actor : Level->GetActors())
				{
					const auto* Teammate = Cast<ASurvivorCharacter>(Actor);
					if (!Teammate || Teammate == &Local || World->IsPendingDestroy(Teammate)) continue;

					const bool bPlayer = World->IsNetClient()
						? Teammate->IsReplicatedClientActor() && Teammate->GetNetOwnerPlayerId() != LanInvalidPlayerId
						: Teammate->GetController() != nullptr;
					if (!bPlayer) continue;

					Teammates[Count++] = Teammate;
					if (Count == TeamCardCount) break;
				}
				if (Count == TeamCardCount) break;
			}
		}

		for (int32 Index = 0; Index < TeamCardCount; ++Index)
		{
			UPanelWidget* Card = FindChild<UPanelWidget>(Root, std::format("Teammate{}", Index + 1));
			if (!Card) continue;

			const ASurvivorCharacter* Teammate = Teammates[Index];
			UpdateHealth(*Card, Teammate);
			if (!Teammate) continue;

			const UInventoryComponent* Inventory = Teammate->GetInventory();
			for (int32 Slot = 0; Slot < SlotCount; ++Slot)
			{
				const EItemId Id = Inventory ? Inventory->GetSlot(static_cast<ESlot>(Slot)).Id : EItemId::None;
				UpdateItemIcon(*Card, std::format("Item{}", Slot + 1), Id);
			}
		}
	}

	void UpdateInventory(const UPanelWidget& Root, const ASurvivorCharacter& Survivor)
	{
		const UInventoryComponent* Inventory = Survivor.GetInventory();
		const UWeaponComponent* Weapon = Survivor.GetWeapon();
		const FInventorySlot* DownedPistol = Weapon ? Weapon->GetDownedPistol() : nullptr;
		ESlot Current = Inventory ? Inventory->GetCurrentSlot() : ESlot::None;
		if (DownedPistol) Current = ESlot::Secondary;

		if (const auto* Quickbar = FindChild<UPanelWidget>(Root, "Quickbar"))
		{
			for (int32 Index = 0; Index < SlotCount; ++Index)
			{
				const auto* Cell = FindChild<UPanelWidget>(*Quickbar, std::format("Slot{}", Index + 1));
				if (!Cell) continue;

				const ESlot Slot = static_cast<ESlot>(Index);
				const FInventorySlot* Item = Inventory ? &Inventory->GetSlot(Slot) : nullptr;
				if (DownedPistol && Current == Slot) Item = DownedPistol;
				UpdateItemIcon(*Cell, "ItemIcon", Item ? Item->Id : EItemId::None);

				if (UImage* Normal = FindChild<UImage>(*Cell, "Normal"))
					SetShown(*Normal, Slot != Current);
				if (UImage* Selected = FindChild<UImage>(*Cell, "Selected"))
					SetShown(*Selected, Slot == Current);
			}
		}

		auto* Ammo = FindChild<UPanelWidget>(Root, "Ammo");
		if (!Ammo) return;

		const FInventorySlot* Held = DownedPistol;
		if (!Held && Inventory && Current != ESlot::None) Held = &Inventory->GetSlot(Current);
		SetShown(*Ammo, Held && !Held->IsEmpty());
		if (!Ammo->IsVisible()) return;

		const FItemDef& Def = GetItemDef(Held->Id);
		UpdateItemIcon(*Ammo, "HeldIcon", Held->Id);
		SetText(*Ammo, "HeldItem", Def.Name);

		const bool bGun = Def.IsGun();
		SetText(*Ammo, "Clip", bGun ? std::format("{}", Held->Clip) : "");
		SetText(*Ammo, "Reserve", bGun ? (Def.HasInfiniteReserve() ? "무한" : std::format("{}", Held->Reserve)) : "");
		if (UImage* Divider = FindChild<UImage>(*Ammo, "AmmoDivider"))
			SetShown(*Divider, bGun);

		FString Status;
		if (Weapon && Weapon->IsReloading())
			Status = "재장전 중";
		else if (Weapon && Weapon->IsAiming())
			Status = "조준 중";
		SetText(*Ammo, "WeaponStatus", Status);
	}

	void UpdateInteraction(const UPanelWidget& Root, const UInteractionComponent* Interaction)
	{
		auto* Panel = FindChild<UPanelWidget>(Root, "Interaction");
		if (!Panel) return;

		const bool bInProgress = Interaction && Interaction->IsBusy();
		SetShown(*Panel, bInProgress);
		if (!bInProgress) return;

		const float Progress = Interaction->GetProgress();
		SetText(*Panel, "InteractionLabel", Interaction->GetText());
		SetText(*Panel, "InteractionPercent", std::format("{}%", Round(Progress * 100.0f)));
		if (UImage* Fill = FindChild<UImage>(*Panel, "InteractionFill"))
			Fill->SetHorizontalFill(0.0f, Progress);
	}

	void UpdateRespawnCountdown(const UPanelWidget& Root, float TimeLeft)
	{
		auto* Panel = FindChild<UPanelWidget>(Root, "Respawn");
		if (!Panel) return;

		SetShown(*Panel, TimeLeft > 0.0f);
		if (!Panel->IsVisible()) return;

		const int32 Seconds = static_cast<int32>(std::ceil(TimeLeft));
		const FString Text = std::format("{}초 뒤에 부활", Seconds);
		SetText(*Panel, "RespawnShadow", Text);
		SetText(*Panel, "RespawnCountdown", Text);
	}

	// 총의 탄퍼짐 반각을 세로 FOV 기준 화면 거리로 바꾼다.
	void UpdateCrosshair(const UPanelWidget& Root, const ASurvivorCharacter& Survivor, bool bDead)
	{
		UWeaponComponent* Weapon = Survivor.GetWeapon();
		const float Spread = Weapon ? Weapon->GetCurrentSpreadDeg() : -1.0f;
		const bool bGun = !bDead && Spread >= 0.0f;   // 정조준 중에도 보인다 (간격은 줌된 FOV 기준)

		float Gap = CrosshairMinGap;
		if (bGun)
		{
			const UCameraComponent* Camera = Survivor.GetCamera();
			const float Fov = Camera ? Camera->GetFieldOfView() : 60.0f;
			const float HalfFovTan = std::tan(FMath::DegreesToRadians(Fov) * 0.5f);
			if (HalfFovTan > 0.0f)
				Gap = std::max(Gap, std::tan(FMath::DegreesToRadians(Spread)) / HalfFovTan * DesignHalfHeight);
		}
		const float Offset = Gap + CrosshairBarLength * 0.5f;
		const float Positions[4][2] = { { 0.0f, -Offset }, { 0.0f, Offset }, { -Offset, 0.0f }, { Offset, 0.0f } };
		const char* BarNames[] = { "CrossT", "CrossB", "CrossL", "CrossR" };

		const bool bHit = Weapon && Weapon->GetLastHitAge() < HitMarkerTime;
		const FLinearColor Color = bHit ? FLinearColor(1.0f, 0.2f, 0.2f, 1.0f) : FLinearColor(1.0f, 1.0f, 1.0f, 0.9f);

		for (int32 Index = 0; Index < 4; ++Index)
		{
			if (UImage* Bar = FindChild<UImage>(Root, BarNames[Index]))
			{
				SetShown(*Bar, bGun);
				Bar->Offsets.X = Positions[Index][0];
				Bar->Offsets.Y = Positions[Index][1];
				Bar->ColorAndOpacity = Color;
			}
		}
		if (UImage* Dot = FindChild<UImage>(Root, "CrossDot"))
		{
			SetShown(*Dot, !bDead);
			Dot->ColorAndOpacity = Color;
		}
	}

	void UpdateAimInfo(const UPanelWidget& Root, const ASurvivorCharacter& Survivor, bool bDead)
	{
		auto* Panel = FindChild<UPanelWidget>(Root, "AimInfo");
		if (!Panel) return;
		if (bDead)
		{
			SetShown(*Panel, false);
			return;
		}
		if (Survivor.GetLifeState() == ELifeState::Downed)
		{
			const bool bCanSelfRevive = Survivor.CanSelfRevive();
			SetText(*Panel, "PickupLabel", bCanSelfRevive ? "[E] 자가 소생" : "");
			SetShown(*Panel, bCanSelfRevive);
			return;
		}

		const UWorld* World = Survivor.GetWorld();
		const APickupActor* Pickup = nullptr;
		if (World && World->IsNetClient())
		{
			if (const FReplicationManager* Replication = World->GetReplicationManager())
				Pickup = Cast<APickupActor>(Replication->FindActorByNetId(Survivor.GetNetworkAimPickupId()));
		}
		else
		{
			Pickup = Cast<APickupActor>(Survivor.TraceInteractTarget(GameTuning::InteractTraceDistance));
		}

		FString Text;
		if (Pickup && !Pickup->IsTakenBy(&Survivor))
		{
			switch (Pickup->Type)
			{
			case EPickupType::Item:
				if (!Pickup->Item.IsEmpty())
				{
					const FItemDef& Def = GetItemDef(Pickup->Item.Id);
					Text = Def.Name;
					if (Def.IsGun())
					{
						Text += Def.HasInfiniteReserve() ? std::format("  {} / 무한", Pickup->Item.Clip)
							: std::format("  {} / {}", Pickup->Item.Clip, Pickup->Item.Reserve);
					}
					if (Pickup->bInfinite) Text += "  (무한)";
				}
				break;
			case EPickupType::Ammo:
				Text = "탄약 더미";
				break;
			case EPickupType::Augment:
				if (Survivor.CanStartAugmentOffer()) Text = "[E] 증강 선택";
				break;
			}
		}
		SetText(*Panel, "PickupLabel", Text);
		SetShown(*Panel, !Text.empty());
	}

	void UpdateHUDState(const UPanelWidget& Root, const ASurvivorCharacter& Survivor)
	{
		FString State = Survivor.IsCrouching() ? "앉음" : "";
		if (AZombieActor::bDebugFreezeAI) State += State.empty() ? "[F6] 좀비 정지 중" : "   [F6] 좀비 정지 중";
		SetText(Root, "HUDState", State);
	}
}

AEscapeHUD::AEscapeHUD()
{
	PrimaryActorTick.bCanEverTick = true;
	WidgetAssetPath = "UI/EscapeHUD.widget";
	AugmentUI = CreateDefaultSubobject<UScriptComponent>("AugmentUI");
	AugmentUI->SetScriptPath("Content/PowerUpSystem/PowerUpSystem.lua");
}

void AEscapeHUD::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// LAN 클라이언트는 HUD만 직접 틱하고 컴포넌트의 자동 틱은 해제한다.
	if (GetWorld() && GetWorld()->IsNetClient()) AugmentUI->TickComponent(DeltaTime);

	UUserWidget* Widget = GetWidget();
	UPanelWidget* Root = Widget ? Widget->GetRootWidget() : nullptr;
	if (!Root)
	{
		SetHudVignette(0.0f);
		return;
	}

	const APlayerController* PC = GetOwningPlayerController();
	const auto* Survivor = PC ? Cast<ASurvivorCharacter>(PC->GetPawn()) : nullptr;
	const bool bDead = Survivor && Survivor->GetLifeState() == ELifeState::Dead;
	const float RespawnTime = bDead ? Survivor->GetRespawnTimeLeft() : 0.0f;
	const UWeaponComponent* AimWeapon = Survivor ? Survivor->GetWeapon() : nullptr;
	const bool bAimingScope = !bDead && AimWeapon && AimWeapon->IsAiming();
	SetHudVignette(bAimingScope ? AimVignetteIntensity : (RespawnTime > 0.0f ? RespawnVignetteIntensity : 0.0f));

	SetShown(*Root, Survivor != nullptr);
	if (!Survivor) return;

	if (UPanelWidget* Health = FindChild<UPanelWidget>(*Root, "LocalHealth"))
		UpdateHealth(*Health, Survivor);
	UpdateTeam(*Root, *Survivor);
	UpdateInventory(*Root, *Survivor);
	UpdateInteraction(*Root, Survivor->GetInteraction());
	UpdateRespawnCountdown(*Root, RespawnTime);
	UpdateCrosshair(*Root, *Survivor, bDead);
	UpdateAimInfo(*Root, *Survivor, bDead);
	UpdateHUDState(*Root, *Survivor);
}

void AEscapeHUD::EndPlay()
{
	if (auto* Controller = Cast<ASurvivorPlayerController>(GetOwningPlayerController()))
		Controller->SetAugmentMenuOpen(false);
	SetHudVignette(0.0f);
	Super::EndPlay();
}

void AEscapeHUD::SetHudVignette(float Intensity)
{
	if (Intensity <= 0.0f && !VignetteBeforeHud.has_value()) return;

	// 월드를 닫을 때 LAN 로컬 컨트롤러가 HUD보다 먼저 정리될 수 있다.
	const UWorld* World = GetWorld();
	const APlayerController* PC = GetOwningPlayerController();
	APlayerCameraManager* Camera = PC && World && World->GetPlayerController() == PC
		? PC->GetCameraManager() : nullptr;
	if (Intensity > 0.0f)
	{
		if (!Camera) return;
		// 처음 켤 때만 원래 값을 기억한다 (부활 대기 → 정조준처럼 세기만 바뀔 때는 그대로 둔다)
		if (!VignetteBeforeHud.has_value()) VignetteBeforeHud = Camera->VignetteIntensity;
		Camera->VignetteIntensity = std::max(*VignetteBeforeHud, Intensity);
	}
	else
	{
		if (Camera) Camera->VignetteIntensity = *VignetteBeforeHud;
		VignetteBeforeHud.reset();
	}
}
