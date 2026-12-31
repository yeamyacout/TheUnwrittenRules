#include "Gameplay/Interaction/UWDoor.h"

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Gameplay/Interaction/UWDoorDefinition.h"
#include "Gameplay/Interaction/UWPhysicsInteractable.h"
#include "Gameplay/Interaction/UWPhysicsItemDefinition.h"
#include "Gameplay/Noise/UWNoiseLibrary.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace
{
	// 预判与实际推进共用门轴的局部旋转和门板偏移。
	void GetPanelPose(const AUWDoor& Door, float Angle, FVector& Center, FQuat& Rotation)
	{
		Rotation = Door.GetActorQuat() * FRotator(0., Door.bReverseSwing ? -Angle : Angle, 0.).Quaternion();
		Center = Door.GetActorLocation() + Rotation.RotateVector(Door.Panel->GetRelativeLocation() * Door.GetActorScale3D());
	}

	// 只检查下一小段空间，物品的位置和角速度均由 Chaos 积分。
	struct FDoorContact
	{
		TArray<AUWPhysicsInteractable*, TInlineAllocator<4>> Items;
		int32 DirectCount = 0;
		bool bWaitingForLanding = false;
		FVector Direction;
		FVector Center;
		FQuat Rotation;
		float Resistance = 0.f;
		float SpeedLimit = MAX_flt;

		// 合并同一物品的多个碰撞体，任何固定障碍或力量不足都会阻止整组启动。
		bool Collect(const AUWDoor& Door, const TArray<FOverlapResult>& Hits, float Strength)
		{
			for (const auto& Hit : Hits)
			{
				if (!Hit.bBlockingHit) continue;
				auto* Item = Cast<AUWPhysicsInteractable>(Hit.GetActor());
				if (!Item || Strength <= 0.f) return false;
				if (Items.Contains(Item)) continue;
				const auto State = Item->GetDoorPushState(Door);
				if (State == AUWPhysicsInteractable::EDoorPushState::Blocked) return false;
				bWaitingForLanding |= State == AUWPhysicsInteractable::EDoorPushState::Waiting;
				Resistance += Item->Definition->PushResistance;
				if (Resistance > Strength) return false;
				SpeedLimit = FMath::Min(SpeedLimit, Item->Definition->MaxPushSpeed);
				Items.Add(Item);
			}
			return true;
		}

		// 先找门直接碰到的物品，再沿受力方向检查相邻家具、角色和墙面。
		bool Probe(const AUWDoor& Door, float Next, float Strength)
		{
			const float Sign = Door.bReverseSwing ? -1.f : 1.f;
			GetPanelPose(Door, Next, Center, Rotation);
			TArray<FOverlapResult> Hits;
			FCollisionQueryParams PanelQuery(SCENE_QUERY_STAT(DoorSweep), false, &Door);
			PanelQuery.bIgnoreTouches = true;
			if (!Door.GetWorld()->OverlapMultiByChannel(Hits, Center, Rotation, ECC_WorldDynamic,
				FCollisionShape::MakeBox(Door.Panel->GetScaledBoxExtent()), PanelQuery)) return true;
			if (!Collect(Door, Hits, Strength)) return false;
			DirectCount = Items.Num();
			Direction = Rotation.GetAxisY() * (Next > Door.Angle ? Sign : -Sign);

			// 预留一小段碰撞余量，使相邻的固定物品在发生刚体接触前一起唤醒。
			FComponentQueryParams Query(SCENE_QUERY_STAT(DoorPushChain));
			// 只排除施力的活动门板，固定门框仍会卡住家具。
			Query.AddIgnoredComponent(Door.Panel.Get());
			Query.bIgnoreTouches = true;
			for (int32 Index = 0; Index < Items.Num(); ++Index)
			{
				const auto* Mesh = Items[Index]->Mesh.Get();
				const FVector Target = Mesh->GetComponentLocation() + Direction * 2.5 + FVector::UpVector;
				Hits.Reset();
				Mesh->ComponentOverlapMulti(Hits, Door.GetWorld(), Target, Mesh->GetComponentQuat(), ECC_PhysicsBody, Query);
				if (!Collect(Door, Hits, Strength)) return false;
			}
			return true;
		}

		// 用门板形状找迎力面，保留偏心力臂，在宽接触面上分摊边缘产生的过大力矩。
		FVector ContactPoint(const AUWDoor& Door, AUWPhysicsInteractable& Item, float TargetSpeed) const
		{
			auto* Mesh = Item.Mesh.Get();
			const FVector COM = Mesh->GetCenterOfMass();
			FHitResult Hit;
			const FVector Axis = Rotation.GetAxisX();
			const FVector Extent = Door.Panel->GetScaledBoxExtent();
			const double Along = FMath::Clamp((COM - Center).Dot(Axis), -Extent.X, Extent.X);
			FVector Point = Center + Axis * Along;
			if (Mesh->SweepComponent(Hit, Center - Direction * 6., Center, Rotation, FCollisionShape::MakeBox(Extent))
				&& Hit.IsValidBlockingHit())
			{
				Point = FMath::Lerp(Point, Hit.ImpactPoint, .25);
			}
			// 门板竖直覆盖整件家具，低位合力使椅腿能滑动；薄面物品快推时提高作用点。
			const FBox Body = Mesh->GetBodyInstance()->GetBodyBounds();
			const bool bHigh = Item.Definition->TipSpeed > 0.f && TargetSpeed > Item.Definition->TipSpeed;
			Point.Z = FMath::Lerp(Body.Min.Z, Body.Max.Z, bHigh ? .75 : .25);
			return Point;
		}

		// 唤醒整组，但只对门板直接接触的刚体施力，后续物品通过真实碰撞传力。
		void Push(AUWDoor& Door, APawn* Pusher, float Strength, float AngularSpeed, float DeltaSeconds) const
		{
			float Mass = 0.f;
			for (auto* Item : Items)
			{
				Item->BeginDoorPush(Door, Pusher);
				Mass += Item->Mesh->GetMass();
			}
			const float Rate = 1.f - .55f * Resistance / Strength;
			for (int32 I = 0; I < DirectCount; ++I)
			{
				auto& Item = *Items[I];
				auto* Mesh = Item.Mesh.Get();
				const float Radius = FMath::Clamp(float((Mesh->GetCenterOfMass() - Door.GetActorLocation()).Dot(Rotation.GetAxisX())),
					10.f, Door.GetDoorWidth());
				const float Goal = FMath::Min(SpeedLimit, FMath::DegreesToRadians(AngularSpeed) * Radius * 1.5f) * Rate;
				const FVector Point = ContactPoint(Door, Item, Goal);
				const float Error = Goal - Mesh->GetPhysicsLinearVelocity().Dot(Direction);
				if (Error <= 0.f) continue;

				// 预留克服静摩擦的起步力，并按帧长限制单次加速，避免低帧率时把轻物体打飞。
				const float Accel = FMath::Min(550.f + Error * 6.f, Error / DeltaSeconds);
				const float Load = FMath::Min(Mass / DirectCount, 1.6f * Mesh->GetMass());
				Mesh->AddForceAtLocation(Direction * (Load * Accel), Point);
			}
		}
	};
}

// 寻路预判只读下一步碰撞，不唤醒物品、不播放声音。
bool AUWDoor::CanPushOpen(float Strength) const
{
	FDoorContact Contact;
	return Contact.Probe(*this, Angle + 1.f, Strength);
}

// 门轴只转到已经让出的空间，遇到家具后每个物理帧最多施力一次。
void AUWDoor::AdvancePanel(float DeltaSeconds)
{
	const float Goal = bOpening ? Definition->OpenAngle : 0.f;
	const float End = FMath::FInterpConstantTo(Angle, Goal, DeltaSeconds, Speed);
	float Safe = Angle;
	bool bBlocked = false;
	AUWPhysicsInteractable* Loudest = nullptr;
	float SlideSpeed = 0.f;
	while (Safe != End)
	{
		const float Next = FMath::Clamp(End, Safe - 1.f, Safe + 1.f);
		FDoorContact Contact;
		if (!Contact.Probe(*this, Next, PushStrength))
		{
			bBlocked = true;
			break;
		}
		if (Contact.Items.IsEmpty())
		{
			Safe = Next;
			continue;
		}
		// 暂时停在物品前，每帧复查整组。等待有上限，避免无眼在门口无限等待。
		if (Contact.bWaitingForLanding)
		{
			LandingWait += DeltaSeconds;
			if (LandingWait >= 1.25f)
			{
				bBlocked = true;
				RetryPushAfter = GetWorld()->GetTimeSeconds() + 1.;
			}
			break;
		}
		// 保留物品实际让出的不足一度的间隙，慢推时也能逐帧跟进。
		float Limit = Next;
		for (int32 I = 0; I < 3; ++I)
		{
			const float Mid = (Limit + Safe) * .5f;
			FVector Center;
			FQuat Rotation;
			GetPanelPose(*this, Mid, Center, Rotation);
			if (GetWorld()->OverlapBlockingTestByChannel(Center, Rotation, ECC_WorldDynamic,
				FCollisionShape::MakeBox(Panel->GetScaledBoxExtent()), FCollisionQueryParams(SCENE_QUERY_STAT(DoorGap), false, this)))
				Limit = Mid;
			else Safe = Mid;
		}
		// 受力仍无进展时中止，让无眼可以选择绕行。
		StalledTime = Safe == Angle ? StalledTime + DeltaSeconds : 0.f;
		if (StalledTime >= .65f)
		{
			bBlocked = true;
			RetryPushAfter = GetWorld()->GetTimeSeconds() + 1.;
			break;
		}
		Contact.Push(*this, OperatorPawn.Get(), PushStrength, Speed, DeltaSeconds);
		for (auto* Item : Contact.Items)
		{
			const float Actual = Item->Mesh->GetPhysicsLinearVelocity().Size2D();
			if (Actual > 3.f && (!Loudest || Item->Definition->ScrapeLoudness > Loudest->Definition->ScrapeLoudness))
			{
				Loudest = Item;
				SlideSpeed = Actual;
			}
		}
		break;
	}
	if (Safe != Angle)
	{
		StalledTime = 0.f;
		ApplyAngle(Safe);
	}
	if (Loudest) UpdateScrape(*Loudest, SlideSpeed);
	else if (GetWorld()->GetTimeSeconds() - LastSlide > .08) StopScrape();

	if (bBlocked || Angle == Goal)
	{
		if (bBlocked || (!bOpening && !bHeld))
		{
			Emit(Definition->Impact, UWGameplayTags::Noise::Door::Impact, FMath::Clamp(Speed / Definition->FastSpeed, .15f, 1.f));
		}
		StopMotion();
	}
}

// 同一组只播放主导材质的摩擦声。声音跟随物品，推门者身份仅用于过滤自己的听觉。
void AUWDoor::UpdateScrape(AUWPhysicsInteractable& Item, float SlideSpeed)
{
	const auto* Data = Item.Definition.Get();
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Point = Item.GetActorLocation();
	const float Strength = FMath::GetMappedRangeValueClamped(FVector2f(0.f, 100.f), FVector2f(.55f, 1.f), SlideSpeed);
	if (ScrapingItem.Get() != &Item)
	{
		StopScrape();
		ScrapingItem = &Item;
		if (Data->ScrapeSound && GetNetMode() != NM_DedicatedServer)
		{
			ScrapeAudio = UGameplayStatics::SpawnSoundAttached(Data->ScrapeSound, Item.Mesh, NAME_None,
				FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, 1.f, 1.f, 0.f, Data->Attenuation);
			if (ScrapeAudio.IsValid()) ScrapeAudio->FadeIn(.035f);
		}
	}
	LastSlide = Now;
	if (Now < NextScrapeNoise) return;
	NextScrapeNoise = Now + .45;
	if (ScrapeAudio.IsValid())
	{
		ScrapeAudio->SetVolumeMultiplier(Data->ScrapeVolume * Strength * UUWNoiseLibrary::ListenerTransmission(&Item, Point));
		ScrapeAudio->SetPitchMultiplier(.85f + .15f * Strength);
	}
	UUWNoiseLibrary::ReportGameplayNoise(OperatorPawn.Get(), Point, UWGameplayTags::Noise::Interaction::Scrape,
		Data->ScrapeLoudness * Strength, Data->ScrapeRange * Strength);
}

// 松手、卡住或失去接触后，释放循环音和本轮广播状态。
void AUWDoor::StopScrape()
{
	if (ScrapeAudio.IsValid()) ScrapeAudio->FadeOut(.09f, 0.f);
	ScrapeAudio.Reset();
	ScrapingItem.Reset();
	NextScrapeNoise = 0.;
}
