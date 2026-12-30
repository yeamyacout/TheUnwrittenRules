#include "Gameplay/Combat/UWMeleeTraceComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

// 动画通知早于子组件变换更新，手持武器需要用当前手部插槽重算世界变换。
FTransform UUWMeleeTraceComponent::WeaponTransform(const USkeletalMeshComponent* Mesh) const
{
	if (Weapon->GetAttachParent() == Mesh)
	{
		return Weapon->GetRelativeTransform() * Mesh->GetSocketTransform(Weapon->GetAttachSocketName());
	}
	return Weapon->GetComponentTransform();
}

// 从标签获取武器或直接使用角色骨骼，缺少配置时不产生虚假命中。
void UUWMeleeTraceComponent::BeginTrace(USkeletalMeshComponent* Mesh)
{
	EndTrace();
	auto* Source = WeaponComponentTag.IsNone() ? Mesh
		: Cast<UMeshComponent>(GetOwner()->FindComponentByTag(UMeshComponent::StaticClass(), WeaponComponentTag));
	if (!IsValid(Source) || TraceSockets.IsEmpty() || !HitEventTag.IsValid() || TraceRadius <= 0.f)
	{
		return;
	}
	Weapon = Source;
	const FTransform Transform = WeaponTransform(Mesh);
	for (const FName Socket : TraceSockets)
	{
		if (!Source->DoesSocketExist(Socket))
		{
			UE_LOG(LogTemp, Warning, TEXT("Melee socket %s missing on %s"), *Socket.ToString(), *Source->GetPathName());
			EndTrace();
			return;
		}
		PreviousPositions.Add(Transform.TransformPosition(Source->GetSocketTransform(Socket, RTS_Component).GetLocation()));
	}
}

// 同次挥击每个角色只报告一次，同帧接触的角色放在同一批次供能力裁决。
void UUWMeleeTraceComponent::TraceFrame(USkeletalMeshComponent* Mesh)
{
	if (!Weapon.IsValid() || PreviousPositions.Num() != TraceSockets.Num())
	{
		return;
	}
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	const FTransform Transform = WeaponTransform(Mesh);
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(TraceRadius);
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(MeleeTrace), false, Owner);
	FCollisionObjectQueryParams Objects(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	TArray<FHitResult> Hits;
	TArray<AActor*> Contacts;
	for (int32 Index = 0; Index < TraceSockets.Num(); ++Index)
	{
		const FVector Current = Transform.TransformPosition(Weapon->GetSocketTransform(TraceSockets[Index], RTS_Component).GetLocation());
		World->SweepMultiByObjectType(Hits, PreviousPositions[Index], Current, FQuat::Identity,
			Objects, Sphere, Query);
		PreviousPositions[Index] = Current;
		for (const FHitResult& Hit : Hits)
		{
			AActor* Target = Hit.GetActor();
			if (!IsValid(Target) || !Target->IsA<APawn>() || HitActors.Contains(Target)
				|| !Hit.GetComponent() || Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block)
			{
				continue;
			}
			// 防止武器穿过墙或关上的门后，在另一侧继续造成命中。
			FCollisionQueryParams Occlusion = Query;
			Occlusion.AddIgnoredActor(Target);
			if (World->LineTraceTestByChannel(Owner->GetActorLocation(), Target->GetActorLocation(), ECC_Visibility, Occlusion))
			{
				continue;
			}
			HitActors.Add(Target);
			Contacts.Add(Target);
		}
	}
	if (!Contacts.IsEmpty())
	{
		FGameplayEventData Event;
		Event.EventTag = HitEventTag;
		Event.Instigator = Owner;
		Event.Target = Contacts[0];
		Event.TargetData = UAbilitySystemBlueprintLibrary::AbilityTargetDataFromActorArray(Contacts, false);
		UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(Owner, HitEventTag, Event);
	}
}

// 结束或中断时释放本次攻击引用，下一次挥击可以重新命中。
void UUWMeleeTraceComponent::EndTrace()
{
	Weapon.Reset();
	PreviousPositions.Reset();
	HitActors.Reset();
}
