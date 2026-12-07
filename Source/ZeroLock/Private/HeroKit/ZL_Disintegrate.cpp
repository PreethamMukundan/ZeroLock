// Copyright Preetham Mukundan (C) 2026


#include "HeroKit/ZL_Disintegrate.h"

#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "UObject/ConstructorHelpers.h"
#include "ZeroLock/ZeroLockCharacter.h"

namespace
{
	UInstancedStaticMeshComponent* MakePool(AActor* Owner, UStaticMesh* Shape, UMaterialInterface* Material, USceneComponent* Parent = nullptr)
	{
		UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Owner);
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCastShadow(false);
		Component->bReceivesDecals = false;
		Component->SetStaticMesh(Shape);
		if (Material)
		{
			for (int32 Slot = 0; Slot < FMath::Max(Shape->GetStaticMaterials().Num(), 1); ++Slot)
			{
				Component->SetMaterial(Slot, Material);
			}
		}
		Component->SetupAttachment(Parent ? Parent : Owner->GetRootComponent());
		Component->RegisterComponent();
		return Component;
	}

	float Smooth(float Alpha)
	{
		return FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(Alpha, 0.0f, 1.0f));
	}

	USkeletalMeshComponent* FindBodyMesh(AActor* Target)
	{
		if (const AZeroLockCharacter* Hero = Cast<AZeroLockCharacter>(Target))
		{
			return Hero->GetMesh();
		}
		return Target ? Target->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	}
}

AZL_Disintegrate::AZL_Disintegrate()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the hero moved (and his mesh was smoothed) this frame.
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = false;
	SetCanBeDamaged(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);
	DefaultShape = Cube.Object;
}

void AZL_Disintegrate::Init(AActor* InTarget, const FZL_DisintegrateSettings& InSettings, float InDuration)
{
	Target = InTarget;
	TargetMesh = FindBodyMesh(InTarget);
	Settings = InSettings;
	Duration = FMath::Max(InDuration, Settings.BreakTime + Settings.RecombineTime + 0.05f);
}

void AZL_Disintegrate::BeginPlay()
{
	Super::BeginPlay();

	USkeletalMeshComponent* Mesh = TargetMesh.Get();
	if (!Target.IsValid() || !Mesh || Mesh->GetNumBones() < 2)
	{
		Destroy();
		return;
	}
	SetLifeSpan(Duration + 1.0f);
	StartTime = GetWorld()->GetTimeSeconds();
	CentreOffset = Mesh->GetComponentTransform().InverseTransformPosition(Target->GetActorLocation());

	TArray<UStaticMesh*> Shapes;
	for (UStaticMesh* Shape : Settings.Shapes)
	{
		if (Shape)
		{
			Shapes.Add(Shape);
		}
	}
	if (Shapes.Num() == 0 && DefaultShape)
	{
		Shapes.Add(DefaultShape);
	}
	if (Shapes.Num() == 0)
	{
		Destroy();
		return;
	}
	for (UStaticMesh* Shape : Shapes)
	{
		Pools.Add(MakePool(this, Shape, Settings.Material));
		Pools.Add(MakePool(this, Shape, Settings.SecondMaterial ? Settings.SecondMaterial.Get() : Settings.Material.Get()));
	}

	// Bones spread over the body: skip ones within a few cm of a bone already taken (fingers and face would clump).
	TArray<int32> Bones;
	TArray<FVector> Taken;
	const float MinSpacing = FMath::Max(Settings.BodySpread * 0.6f, 4.0f);
	for (int32 Bone = 1; Bone < Mesh->GetNumBones(); ++Bone)
	{
		const FVector Location = Mesh->GetBoneTransform(Bone).GetLocation();
		bool bClose = false;
		for (const FVector& Other : Taken)
		{
			if (FVector::DistSquared(Location, Other) < FMath::Square(MinSpacing))
			{
				bClose = true;
				break;
			}
		}
		if (!bClose)
		{
			Bones.Add(Bone);
			Taken.Add(Location);
		}
	}
	if (Bones.Num() == 0)
	{
		Bones.Add(1);
	}

	const FVector Centre = GetBodyCentre();
	const float BreakSpread = Settings.BreakTime * 0.5f;
	const float RecombineSpread = Settings.RecombineTime * 0.4f;
	Blocks.SetNum(Settings.Count);
	for (FBlock& Block : Blocks)
	{
		Block.Bone = Bones[FMath::RandRange(0, Bones.Num() - 1)];
		Block.BoneOffset = FMath::VRand() * FMath::FRandRange(0.0f, Settings.BodySpread);
		Block.Size = FMath::FRandRange(Settings.BlockSizeMin, FMath::Max(Settings.BlockSizeMin, Settings.BlockSizeMax));
		// Front blocks lead, back blocks trail: more blocks near the head of the stream.
		Block.Delay = Settings.TrailLag * FMath::Square(FMath::FRand());
		Block.Angle = FMath::FRandRange(0.0f, 360.0f);
		Block.Radius = Settings.StreamRadius * FMath::Sqrt(FMath::FRand());
		Block.Height = FMath::FRandRange(-0.6f, 0.6f) * Settings.StreamRadius;
		Block.BreakStart = FMath::FRandRange(0.0f, BreakSpread);
		Block.RecombineStart = Duration - Settings.RecombineTime + FMath::FRandRange(0.0f, RecombineSpread);
		Block.Pool = FMath::RandRange(0, Shapes.Num() - 1) * 2 + (FMath::FRand() < Settings.SecondShare ? 1 : 0);
		Block.Rotation = FMath::VRand().ToOrientationQuat();
		Block.SpinAxis = FMath::VRand();
		Block.Spin = FMath::DegreesToRadians(Settings.SpinSpeed * FMath::FRandRange(0.5f, 1.0f));
		const FVector Home = GetHome(Block);
		Block.ScatterDir = (Home - Centre).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const FTransform Transform(Block.Rotation, Home, FVector(Block.Size / 100.0f));
		Block.Instance = Pools[Block.Pool]->AddInstance(Transform, true);
	}

	Trail.Add({StartTime, Centre});
	SetTargetHidden(Settings.bHideTargetMesh);
	SetupCameraBlocks(Shapes);
}

void AZL_Disintegrate::SetupCameraBlocks(const TArray<UStaticMesh*>& Shapes)
{
	// Only on the target's own player's screen.
	const APawn* Pawn = Cast<APawn>(Target.Get());
	UCameraComponent* Camera = Pawn ? Pawn->FindComponentByClass<UCameraComponent>() : nullptr;
	if (Settings.CameraCount <= 0 || !Camera || !Pawn->IsLocallyControlled() || !Pawn->IsPlayerControlled())
	{
		return;
	}
	for (UStaticMesh* Shape : Shapes)
	{
		CameraPools.Add(MakePool(this, Shape, Settings.Material, Camera));
		CameraPools.Add(MakePool(this, Shape, Settings.SecondMaterial ? Settings.SecondMaterial.Get() : Settings.Material.Get(), Camera));
	}
	const float MaxRadius = FMath::Max(Settings.CameraMaxRadius, Settings.CameraMinRadius);
	CameraBlocks.SetNum(Settings.CameraCount);
	for (FCameraBlock& Block : CameraBlocks)
	{
		Block.Angle = FMath::FRandRange(0.0f, 2.0f * PI);
		Block.Radius = FMath::FRandRange(Settings.CameraMinRadius, MaxRadius);
		Block.Phase = FMath::FRand();
		Block.Size = FMath::FRandRange(Settings.BlockSizeMin, FMath::Max(Settings.BlockSizeMin, Settings.BlockSizeMax)) * Settings.CameraSizeScale;
		Block.Rotation = FMath::VRand().ToOrientationQuat();
		Block.SpinAxis = FMath::VRand();
		Block.Spin = FMath::DegreesToRadians(Settings.SpinSpeed * FMath::FRandRange(0.5f, 1.0f));
		Block.Pool = FMath::RandRange(0, Shapes.Num() - 1) * 2 + (FMath::FRand() < Settings.SecondShare ? 1 : 0);
		// Start invisible (zero scale); the envelope grows them in.
		Block.Instance = CameraPools[Block.Pool]->AddInstance(FTransform(Block.Rotation, FVector::ForwardVector * Settings.CameraNear, FVector::ZeroVector), false);
	}
}

void AZL_Disintegrate::UpdateCameraBlocks(float T)
{
	if (CameraBlocks.Num() == 0)
	{
		return;
	}
	// Grow in while the body breaks, shrink away while it rebuilds.
	const float Envelope = Smooth(T / FMath::Max(Settings.BreakTime, 0.01f)) * Smooth((Duration - T) / FMath::Max(Settings.RecombineTime, 0.01f));
	const float Near = Settings.CameraNear;
	const float Range = FMath::Max(Settings.CameraFar - Near, 1.0f);
	for (FCameraBlock& Block : CameraBlocks)
	{
		// Loops from near to far; size fades at both ends so the wrap doesn't pop.
		const float Travel = FMath::Frac(Block.Phase + T * Settings.CameraSpeed / Range);
		const float DepthFade = FMath::Sin(PI * Travel);
		const FVector Local(Near + Travel * Range, FMath::Cos(Block.Angle) * Block.Radius, FMath::Sin(Block.Angle) * Block.Radius);
		const FQuat Rotation = FQuat(Block.SpinAxis, Block.Spin * T) * Block.Rotation;
		const FTransform Transform(Rotation, Local, FVector(Block.Size / 100.0f * Envelope * DepthFade));
		CameraPools[Block.Pool]->UpdateInstanceTransform(Block.Instance, Transform, false, false, true);
	}
	for (UInstancedStaticMeshComponent* Pool : CameraPools)
	{
		Pool->MarkRenderStateDirty();
	}
}

FVector AZL_Disintegrate::GetHome(const FBlock& Block) const
{
	const USkeletalMeshComponent* Mesh = TargetMesh.Get();
	if (!Mesh)
	{
		return GetActorLocation();
	}
	const FTransform BoneTransform = Mesh->GetBoneTransform(Block.Bone);
	return BoneTransform.GetLocation() + BoneTransform.GetRotation().RotateVector(Block.BoneOffset);
}

FVector AZL_Disintegrate::GetBodyCentre() const
{
	const USkeletalMeshComponent* Mesh = TargetMesh.Get();
	return Mesh ? Mesh->GetComponentTransform().TransformPosition(CentreOffset) : GetActorLocation();
}

FVector AZL_Disintegrate::GetTrailAt(double Time) const
{
	if (Trail.Num() == 0)
	{
		return GetBodyCentre();
	}
	if (Time <= Trail[0].Time)
	{
		return Trail[0].Location;
	}
	for (int32 Index = Trail.Num() - 1; Index > 0; --Index)
	{
		const FTrailPoint& Before = Trail[Index - 1];
		if (Before.Time <= Time)
		{
			const FTrailPoint& After = Trail[Index];
			const double Span = After.Time - Before.Time;
			const float Alpha = Span > UE_KINDA_SMALL_NUMBER ? FMath::Clamp(float((Time - Before.Time) / Span), 0.0f, 1.0f) : 1.0f;
			return FMath::Lerp(Before.Location, After.Location, Alpha);
		}
	}
	return Trail.Last().Location;
}

void AZL_Disintegrate::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!Target.IsValid() || !TargetMesh.IsValid())
	{
		Destroy();
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const float T = float(Now - StartTime);
	if (T >= Duration)
	{
		Destroy();
		return;
	}

	// The path he is really travelling on this machine.
	Trail.Add({Now, GetBodyCentre()});
	int32 Drop = 0;
	while (Drop < Trail.Num() - 2 && Now - Trail[Drop + 1].Time > Settings.TrailLag + 0.25)
	{
		++Drop;
	}
	if (Drop > 0)
	{
		Trail.RemoveAt(0, Drop, EAllowShrinking::No);
	}

	// Stepped glitch jitter.
	StepAccumulator += DeltaSeconds;
	const float Step = 1.0f / FMath::Max(Settings.StepRate, 1.0f);
	const bool bReroll = StepAccumulator >= Step;
	if (bReroll)
	{
		StepAccumulator = FMath::Fmod(StepAccumulator, Step);
	}

	const float BreakDuration = FMath::Max(Settings.BreakTime * 0.5f, 0.01f);
	const float Swirl = FMath::DegreesToRadians(Settings.SwirlSpeed) * T;
	for (FBlock& Block : Blocks)
	{
		if (bReroll)
		{
			Block.Jitter = FMath::FRand() < Settings.JitterChance ? FMath::VRand() * Settings.JitterDistance : FVector::ZeroVector;
		}
		const FVector Home = GetHome(Block);
		const float Angle = FMath::DegreesToRadians(Block.Angle) + Swirl;
		const FVector Stream = GetTrailAt(Now - Block.Delay)
			+ FVector(FMath::Cos(Angle) * Block.Radius, FMath::Sin(Angle) * Block.Radius, Block.Height);

		// Break off the body into the stream, bulging outward on the way.
		const float BreakAlpha = FMath::Clamp((T - Block.BreakStart) / BreakDuration, 0.0f, 1.0f);
		FVector Location = FMath::Lerp(Home, Stream, Smooth(BreakAlpha)) + Block.ScatterDir * Settings.ScatterDistance * FMath::Sin(PI * BreakAlpha);

		// Fly back onto the bones at the end.
		const float RecombineDuration = FMath::Max(Duration - Block.RecombineStart, 0.01f);
		const float RecombineAlpha = FMath::Clamp((T - Block.RecombineStart) / RecombineDuration, 0.0f, 1.0f);
		Location = FMath::Lerp(Location, Home, Smooth(RecombineAlpha)) + Block.ScatterDir * Settings.ScatterDistance * 0.5f * FMath::Sin(PI * RecombineAlpha);

		// Settled blocks don't jitter.
		const float Loose = FMath::Min(BreakAlpha, 1.0f - RecombineAlpha);
		Location += Block.Jitter * Loose;
		if (Settings.GridSnap > 0.0f)
		{
			Location = Location.GridSnap(Settings.GridSnap);
		}
		const FQuat Rotation = FQuat(Block.SpinAxis, Block.Spin * T) * Block.Rotation;
		const FTransform Transform(Rotation, Location, FVector(Block.Size / 100.0f));
		Pools[Block.Pool]->UpdateInstanceTransform(Block.Instance, Transform, true, false, true);
	}
	for (UInstancedStaticMeshComponent* Pool : Pools)
	{
		Pool->MarkRenderStateDirty();
	}
	UpdateCameraBlocks(T);
}

void AZL_Disintegrate::SetTargetHidden(bool bHide)
{
	USkeletalMeshComponent* Mesh = TargetMesh.Get();
	if (!Mesh || bHide == bHidTarget)
	{
		return;
	}
	bHidTarget = bHide;
	// Hidden-in-game, not visibility: stealth owns the visibility flag.
	Mesh->SetHiddenInGame(bHide, false);
	if (bHide)
	{
		HiddenChildren.Reset();
		TArray<USceneComponent*> MeshChildren;
		Mesh->GetChildrenComponents(true, MeshChildren);
		for (USceneComponent* Child : MeshChildren)
		{
			if (Child && !Child->bHiddenInGame)
			{
				Child->SetHiddenInGame(true, false);
				HiddenChildren.Add(Child);
			}
		}
	}
	else
	{
		for (const TWeakObjectPtr<USceneComponent>& Child : HiddenChildren)
		{
			if (USceneComponent* Component = Child.Get())
			{
				Component->SetHiddenInGame(false, false);
			}
		}
		HiddenChildren.Reset();
	}
}

void AZL_Disintegrate::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetTargetHidden(false);
	Super::EndPlay(EndPlayReason);
}

bool UZL_GCN_Disintegrate::OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
	UWorld* World = MyTarget ? MyTarget->GetWorld() : nullptr;
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}
	// Someone who can't see him (stealth) doesn't get a block stream giving him away.
	const APawn* Pawn = Cast<APawn>(MyTarget);
	const USkeletalMeshComponent* Mesh = FindBodyMesh(MyTarget);
	if (!Mesh || (!(Pawn && Pawn->IsLocallyControlled()) && !Mesh->IsVisible()))
	{
		return false;
	}
	const float Duration = Parameters.RawMagnitude > 0.0f ? Parameters.RawMagnitude : Settings.DefaultDuration;
	AZL_Disintegrate* Effect = World->SpawnActorDeferred<AZL_Disintegrate>(AZL_Disintegrate::StaticClass(), FTransform::Identity, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Effect)
	{
		return false;
	}
	Effect->Init(MyTarget, Settings, Duration);
	Effect->FinishSpawning(FTransform::Identity);
	return true;
}
