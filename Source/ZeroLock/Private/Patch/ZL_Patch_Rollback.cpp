// Copyright Preetham Mukundan (C) 2026


#include "Patch/ZL_Patch_Rollback.h"

#include "Animation/ZL_DeadlockAnimSet.h"
#include "Components/SplineComponent.h"
#include "Curves/CurveFloat.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GAS/Tasks/ZL_WaitDelay_Task.h"
#include "Components/SkeletalMeshComponent.h"
#include "Net/UnrealNetwork.h"
#include "GAS/BaseCharAbilitySystemComponent.h"
#include "GAS/BaseCharAttributeSet.h"
#include "GAS/ZL_GameplayTags.h"
#include "Mover/ZeroMoverComponent.h"
#include "Patch/ZL_PatchDebug.h"
#include "TimerManager.h"
#include "ZeroLock/ZeroLockCharacter.h"

AZL_Patch_RollbackEcho::AZL_Patch_RollbackEcho()
{
	// Server-spawned and seen by everyone (the base class replicates it, always relevant).
}

void AZL_Patch_RollbackEcho::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AZL_Patch_RollbackEcho, RewindTime);
	DOREPLIFETIME(AZL_Patch_RollbackEcho, SampleInterval);
}

void AZL_Patch_RollbackEcho::SetRewind(float InRewindTime, float InSampleInterval)
{
	if (RewindTime != InRewindTime || SampleInterval != InSampleInterval)
	{
		RewindTime = InRewindTime;
		SampleInterval = InSampleInterval;
	}
}

UZL_Patch_Rollback* AZL_Patch_RollbackEcho::FindRollback()
{
	// Only the owner and the server have the ability instance (and its history).
	if (Rollback.IsValid() || !Hero || (!Hero->HasAuthority() && !Hero->IsLocallyControlled()))
	{
		return Rollback.Get();
	}
	if (UBaseCharAbilitySystemComponent* ASC = Hero->GetMyAbilitySystemComp())
	{
		for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
		{
			for (UGameplayAbility* Instance : Spec.GetAbilityInstances())
			{
				if (UZL_Patch_Rollback* Found = Cast<UZL_Patch_Rollback>(Instance))
				{
					Rollback = Found;
					return Found;
				}
			}
		}
	}
	return nullptr;
}

bool AZL_Patch_RollbackEcho::GetTarget(float DeltaSeconds, FTransform& OutTransform)
{
	if (const UZL_Patch_Rollback* Ability = FindRollback())
	{
		History.Reset();
		return Ability->GetRewindTarget(OutTransform);
	}

	// Everyone else: record the replicated Patch ourselves, the same way the ability does.
	if (Hero->bIsDead)
	{
		History.Reset();
		return false;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (History.Num() == 0 || Now - History.Last().Time >= FMath::Max(SampleInterval, 0.02f))
	{
		FSample& Sample = History.AddDefaulted_GetRef();
		Sample.Time = Now;
		Sample.Transform = FTransform(FRotator(0.0f, Hero->GetActorRotation().Yaw, 0.0f), Hero->GetActorLocation());
		int32 Drop = 0;
		while (Drop < History.Num() && Now - History[Drop].Time > RewindTime + 1.0)
		{
			++Drop;
		}
		if (Drop > 0)
		{
			History.RemoveAt(0, Drop, EAllowShrinking::No);
		}
	}
	// The newest sample at or before RewindTime ago, else the oldest one.
	for (int32 Index = History.Num() - 1; Index >= 0; --Index)
	{
		if (History[Index].Time <= Now - RewindTime || Index == 0)
		{
			OutTransform = History[Index].Transform;
			return true;
		}
	}
	return false;
}

bool AZL_Patch_RollbackEcho::GetCopyTransform(float DeltaSeconds, FTransform& OutTransform)
{
	if (!IsValid(Hero))
	{
		if (HasAuthority())
		{
			Destroy();
		}
		return false;
	}
	FTransform Target;
	const bool bHasTarget = GetTarget(DeltaSeconds, Target);
	const UBaseCharAbilitySystemComponent* ASC = Hero->GetMyAbilitySystemComp();
	const bool bOnCooldown = !ASC || ASC->HasMatchingGameplayTag(ZerolockGameplayTagsForBinding::TAG_COOLDOWN_PATCH_ROLLBACK);
	// Others don't see it while they can't see Patch (stealth): it would give him away.
	const bool bHiddenFromViewer = !Hero->IsLocallyControlled() && Hero->GetMesh() && !Hero->GetMesh()->IsVisible();
	const bool bShow = bHasTarget && !Hero->bIsDead && !bOnCooldown && !bHiddenFromViewer;

	StepAccumulator += DeltaSeconds;
	const float Step = 1.0f / FMath::Max(StepRate, 1.0f);
	if (StepAccumulator >= Step)
	{
		StepAccumulator = FMath::Fmod(StepAccumulator, Step);
		Jitter = FMath::FRand() < JitterChance
			? FVector(FMath::FRandRange(-1.0f, 1.0f), FMath::FRandRange(-1.0f, 1.0f), 0.0f).GetSafeNormal() * JitterDistance
			: FVector::ZeroVector;
		bBlink = FMath::FRand() < BlinkChance;
	}
	SetActorHiddenInGame(!bShow || bBlink);
	if (!bShow)
	{
		return false;
	}
	Target.AddToTranslation(Jitter);
	OutTransform = Target;
	return true;
}

UZL_Patch_Rollback::UZL_Patch_Rollback()
{
	EchoClass = AZL_Patch_RollbackEcho::StaticClass();
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	bIsMovementAbility = true;
	// Like Recall: once started it can't be interrupted (he's Untouchable on the way, so nothing lands anyway).
	bCancelOnStun = false;
	// Rooted: the Mover ignores his own movement and only takes the per-frame teleports along the path.
	ActivationOwnedTags.AddTag(ZerolockGameplayTagsForBinding::TAG_MOVEMENT_ROOTED);
	ActivationOwnedTags.AddTag(ZerolockGameplayTagsForBinding::TAG_UNTOUCHABLE);
	AbilityInputID = EGASAbilityInputID::Ability_1;
	Slot = EGameplayAbilitySlot::AbilitySlot2;
	CooldownTags.AddTag(ZerolockGameplayTagsForBinding::TAG_COOLDOWN_PATCH_ROLLBACK);
	CooldownDuration = 20.0f;
	AbilityName = TEXT("Rollback");
	AbilityDescription = TEXT("Restore a save: rewind along your path to where you were 3 s ago, untouchable on the way, and get back the health you lost since then (up to 200).");
}

void UZL_Patch_Rollback::OnAvatarSet(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec)
{
	Super::OnAvatarSet(ActorInfo, Spec);
	History.Reset();
	AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	if (!Avatar || !Avatar->GetWorld())
	{
		return;
	}
	// Only the machines that run the ability need the history: the owner (teleport) and the server (heal).
	// Not bound to this object: UGameplayAbility::EndAbility calls ClearAllTimersForObject(this), which killed the
	// recording after the first cast (every later cast went back to the same frozen spot and the echo vanished).
	// OnRemoveAbility clears it by handle.
	TWeakObjectPtr<UZL_Patch_Rollback> WeakThis(this);
	Avatar->GetWorldTimerManager().SetTimer(RecordTimer, FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (UZL_Patch_Rollback* Self = WeakThis.Get())
		{
			Self->Record();
		}
	}), FMath::Max(SampleInterval, 0.02f), true);
}

void UZL_Patch_Rollback::OnRemoveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec)
{
	if (AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr)
	{
		Avatar->GetWorldTimerManager().ClearTimer(RecordTimer);
	}
	AZL_Patch_RollbackEcho* OldEcho = Echo.Get();
	if (OldEcho && OldEcho->HasAuthority())
	{
		OldEcho->Destroy();
	}
	Echo.Reset();
	History.Reset();
	Super::OnRemoveAbility(ActorInfo, Spec);
}

void UZL_Patch_Rollback::Record()
{
	const AZeroLockCharacter* Hero = Cast<AZeroLockCharacter>(GetAvatarActorFromActorInfo());
	if (!Hero || (!Hero->HasAuthority() && !Hero->IsLocallyControlled()))
	{
		return;
	}
	if (Hero->HasAuthority())
	{
		SpawnEcho(const_cast<AZeroLockCharacter*>(Hero));
		if (AZL_Patch_RollbackEcho* CurrentEcho = Echo.Get())
		{
			CurrentEcho->SetRewind(RewindTime.GetValueAtLevel(GetAbilityLevel()), SampleInterval);
		}
	}
	if (Hero->bIsDead)
	{
		History.Reset();
		return;
	}

	FSample Sample;
	Sample.Time = GetWorld()->GetTimeSeconds();
	Sample.Location = Hero->GetActorLocation();
	Sample.Rotation = Hero->GetActorRotation();
	if (const UBaseCharAbilitySystemComponent* ASC = Hero->GetMyAbilitySystemComp())
	{
		Sample.Health = ASC->GetNumericAttribute(UBaseCharAttributeSet::GetCurrentHealthAttribute());
	}
	History.Add(Sample);

	// Keep a little more than the rewind window (the level can raise it).
	const double Keep = RewindTime.GetValueAtLevel(GetAbilityLevel()) + 1.0;
	int32 Drop = 0;
	while (Drop < History.Num() && Sample.Time - History[Drop].Time > Keep)
	{
		++Drop;
	}
	if (Drop > 0)
	{
		History.RemoveAt(0, Drop, EAllowShrinking::No);
	}
}

void UZL_Patch_Rollback::SpawnEcho(AZeroLockCharacter* Hero)
{
	// Server only: one replicated echo per Patch, seen by every player (each machine places it itself).
	if (Echo.IsValid() || !EchoClass)
	{
		return;
	}
	const FTransform SpawnTransform = Hero->GetActorTransform();
	AZL_Patch_RollbackEcho* NewEcho = GetWorld()->SpawnActorDeferred<AZL_Patch_RollbackEcho>(EchoClass, SpawnTransform, Hero, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (NewEcho)
	{
		NewEcho->SetHero(Hero);
		NewEcho->SetRewind(RewindTime.GetValueAtLevel(GetAbilityLevel()), SampleInterval);
		NewEcho->SetActorHiddenInGame(true);
		NewEcho->FinishSpawning(SpawnTransform);
		Echo = NewEcho;
	}
}

bool UZL_Patch_Rollback::GetRewindTarget(FTransform& OutTransform) const
{
	const UWorld* World = GetWorld();
	const FSample* Sample = World ? FindSample(World->GetTimeSeconds() - RewindTime.GetValueAtLevel(GetAbilityLevel())) : nullptr;
	if (!Sample)
	{
		return false;
	}
	OutTransform = FTransform(FRotator(0.0f, Sample->Rotation.Yaw, 0.0f), Sample->Location);
	return true;
}

int32 UZL_Patch_Rollback::FindSampleIndex(double Time) const
{
	// The newest sample at or before Time, else the oldest one.
	for (int32 Index = History.Num() - 1; Index >= 0; --Index)
	{
		if (History[Index].Time <= Time)
		{
			return Index;
		}
	}
	return History.Num() > 0 ? 0 : INDEX_NONE;
}

const UZL_Patch_Rollback::FSample* UZL_Patch_Rollback::FindSample(double Time) const
{
	const int32 Index = FindSampleIndex(Time);
	return History.IsValidIndex(Index) ? &History[Index] : nullptr;
}

void UZL_Patch_Rollback::BuildRecallPath(const FVector& From, int32 StopIndex)
{
	if (!RecallPath)
	{
		// Never registered: pure path math in world space (identity transform). FX can read it through GetRecallPath.
		RecallPath = NewObject<USplineComponent>(this, NAME_None, RF_Transient);
	}
	RecallPath->ClearSplinePoints(false);
	RecallPath->AddSplinePoint(From, ESplineCoordinateSpace::World, false);

	FVector Last = From;
	for (int32 Index = History.Num() - 1; Index >= StopIndex && Index >= 0; --Index)
	{
		const FVector Point = History[Index].Location;
		const double Dist = FVector::Dist(Last, Point);
		if (Dist > MaxSampleGap)
		{
			break;
		}
		// Always keep the arrival sample, even if it's close to the previous point.
		if (Dist < MinPointSpacing && Index != StopIndex)
		{
			continue;
		}
		RecallPath->AddSplinePoint(Point, ESplineCoordinateSpace::World, false);
		Last = Point;
	}
	// Clamped curves don't overshoot corners (no swinging through the wall you walked around).
	for (int32 Point = 0; Point < RecallPath->GetNumberOfSplinePoints(); ++Point)
	{
		RecallPath->SetSplinePointType(Point, ESplinePointType::CurveClamped, false);
	}
	RecallPath->UpdateSpline();
}

void UZL_Patch_Rollback::OnRecallProgress(float Progress)
{
	AZeroLockCharacter* Hero = Cast<AZeroLockCharacter>(GetAvatarActorFromActorInfo());
	if (!Hero || !RecallPath || !IsLocallyControlled())
	{
		return;
	}
	const float Alpha = RecallEase ? FMath::Clamp(RecallEase->GetFloatValue(Progress), 0.0f, 1.0f) : Progress;
	const FVector Target = RecallPath->GetLocationAtDistanceAlongSpline(Alpha * RecallPath->GetSplineLength(), ESplineCoordinateSpace::World);
	if (UZeroMoverComponent* MoverComp = Hero->GetZeroMoverComponent())
	{
		MoverComp->RequestSafeTeleport(Target);
	}
}

void UZL_Patch_Rollback::OnRecallFinished()
{
	AZeroLockCharacter* Hero = Cast<AZeroLockCharacter>(GetAvatarActorFromActorInfo());
	UBaseCharAbilitySystemComponent* ASC = Hero ? Hero->GetMyAbilitySystemComp() : nullptr;
	if (Hero && RecallPath && RecallPath->GetNumberOfSplinePoints() > 0)
	{
		const int32 LastPoint = RecallPath->GetNumberOfSplinePoints() - 1;
		const FVector End = RecallPath->GetLocationAtSplinePoint(LastPoint, ESplineCoordinateSpace::World);
		const FVector Before = RecallPath->GetLocationAtSplinePoint(FMath::Max(LastPoint - 1, 0), ESplineCoordinateSpace::World);
		ZLKitCue::Play(ASC, ArriveCue, End, (End - Before).GetSafeNormal2D().Rotation());
	}

	if (ASC && HasAuthority(&CurrentActivationInfo))
	{
		const float Now = ASC->GetNumericAttribute(UBaseCharAttributeSet::GetCurrentHealthAttribute());
		const float Heal = FMath::Min(RecallHealth - Now, MaxHeal.GetValueAtLevel(GetAbilityLevel()));
		ZLPatchDebug::Msg(Hero, FString::Printf(TEXT("Rollback arrived, health %.0f -> %.0f: heal %.0f"), Now, RecallHealth, FMath::Max(Heal, 0.0f)), FColor::Yellow, bDrawDebug);
		if (Heal > 0.0f)
		{
			ASC->ApplyHeal(ASC, Heal);
		}
	}

	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UZL_Patch_Rollback::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	bRecalling = false;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UZL_Patch_Rollback::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	AZeroLockCharacter* Hero = Cast<AZeroLockCharacter>(GetAvatarActorFromActorInfo());
	const int32 SampleIndex = FindSampleIndex(GetWorld()->GetTimeSeconds() - RewindTime.GetValueAtLevel(GetAbilityLevel()));
	const FSample* Sample = History.IsValidIndex(SampleIndex) ? &History[SampleIndex] : nullptr;
	if (!Hero || !Sample || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		ZLPatchDebug::Msg(Hero, FString::Printf(TEXT("Rollback FAILED: %s"), !Hero ? TEXT("no hero") : !Sample ? TEXT("no recorded history on this machine")
			: TEXT("commit failed (cooldown/cost)")), FColor::Red);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UZL_DeadlockAnimSet::PlayAbilityMontage(this, CastMontage, CastMontageKey);
	UBaseCharAbilitySystemComponent* ASC = Hero->GetMyAbilitySystemComp();
	const FVector From = Hero->GetActorLocation();
	RecallHealth = Sample->Health;
	BuildRecallPath(From, SampleIndex);
	bRecalling = true;

	const int32 NumPoints = RecallPath->GetNumberOfSplinePoints();
	const FVector FirstStep = RecallPath->GetLocationAtSplinePoint(FMath::Min(1, NumPoints - 1), ESplineCoordinateSpace::World);
	ZLKitCue::Play(ASC, DepartCue, From, (FirstStep - From).GetSafeNormal2D().Rotation());
	// Predicted on the owner, everyone else plays it when it arrives; each machine streams the blocks after its own view of Patch.
	ZLKitCue::Play(ASC, TravelCue, From, (FirstStep - From).GetSafeNormal2D().Rotation(), RecallDuration);

	// The spline itself (green) over the raw samples (yellow).
	for (int32 Index = 1; Index < History.Num(); ++Index)
	{
		ZLPatchDebug::Line(GetWorld(), History[Index - 1].Location, History[Index].Location, FColor::Yellow, bDrawDebug);
	}
	const float Length = RecallPath->GetSplineLength();
	FVector Prev = From;
	for (float Dist = 25.0f; Dist < Length + 25.0f; Dist += 25.0f)
	{
		const FVector Point = RecallPath->GetLocationAtDistanceAlongSpline(FMath::Min(Dist, Length), ESplineCoordinateSpace::World);
		ZLPatchDebug::Line(GetWorld(), Prev, Point, FColor::Green, bDrawDebug);
		Prev = Point;
	}
	ZLPatchDebug::Sphere(GetWorld(), Prev, 50.0f, FColor::Yellow, bDrawDebug);
	ZLPatchDebug::Msg(Hero, FString::Printf(TEXT("Rollback %.1fs: %.0f cm path (%.0f cm straight), %d points, %.2fs trip"),
		GetWorld()->GetTimeSeconds() - Sample->Time, Length, FVector::Dist(From, Prev), NumPoints, RecallDuration), FColor::Yellow, bDrawDebug);

	// Travel: every frame the owner latches a teleport to the next spot (Mover input, so predicted; the server ignores
	// its own requests for a remote player and takes the client's). Rooted + Untouchable come from ActivationOwnedTags.
	// The history keeps recording, so a later cast rewinds through this trip too.
	UZL_WaitDelay_Task* Travel = UZL_WaitDelay_Task::WaitDealyWithProgressBar(this, RecallDuration);
	Travel->OnProgress.AddDynamic(this, &UZL_Patch_Rollback::OnRecallProgress);
	Travel->OnFinished.AddDynamic(this, &UZL_Patch_Rollback::OnRecallFinished);
	Travel->ReadyForActivation();
}
