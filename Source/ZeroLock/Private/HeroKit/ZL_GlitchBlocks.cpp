// Copyright Preetham Mukundan (C) 2026


#include "HeroKit/ZL_GlitchBlocks.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float StopFadeTime = 0.15f;

	UInstancedStaticMeshComponent* MakeBlockComponent(AActor* Owner, const TCHAR* Name, UStaticMesh* Cube)
	{
		UInstancedStaticMeshComponent* Component = Owner->CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCastShadow(false);
		Component->bReceivesDecals = false;
		Component->SetMobility(EComponentMobility::Movable);
		if (Cube)
		{
			Component->SetStaticMesh(Cube);
		}
		return Component;
	}
}

AZL_GlitchBlocks::AZL_GlitchBlocks()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	SetCanBeDamaged(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);
	BlocksA = MakeBlockComponent(this, TEXT("BlocksA"), Cube.Object);
	BlocksA->SetupAttachment(Root);
	BlocksB = MakeBlockComponent(this, TEXT("BlocksB"), Cube.Object);
	BlocksB->SetupAttachment(Root);
}

AZL_GlitchBlocks* AZL_GlitchBlocks::SpawnGlitch(UWorld* World, const FZL_GlitchBlocksSettings& Settings, const FVector& Location,
	const FRotator& Rotation, USceneComponent* AttachTo, float RadiusScale)
{
	if (!World || !Settings.bEnabled || World->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Where = Location + FVector(0.f, 0.f, Settings.UpOffset);
	AZL_GlitchBlocks* Glitch = World->SpawnActor<AZL_GlitchBlocks>(AZL_GlitchBlocks::StaticClass(), Where, FRotator(0.f, Rotation.Yaw, 0.f), Params);
	if (!Glitch)
	{
		return nullptr;
	}
	if (AttachTo)
	{
		Glitch->AttachToComponent(AttachTo, FAttachmentTransformRules::KeepWorldTransform);
	}
	Glitch->Init(Settings, RadiusScale);
	return Glitch;
}

void AZL_GlitchBlocks::Init(const FZL_GlitchBlocksSettings& InSettings, float RadiusScale)
{
	Settings = InSettings;
	Radius = FMath::Max(Settings.Radius * FMath::Max(RadiusScale, 0.01f), 1.f);
	Random.Initialize(FMath::Rand());
	if (Settings.Material)
	{
		BlocksA->SetMaterial(0, Settings.Material);
	}
	BlocksB->SetMaterial(0, Settings.SecondMaterial ? Settings.SecondMaterial.Get() : BlocksA->GetMaterial(0));

	Blocks.SetNum(FMath::Clamp(Settings.Count, 1, 500));
	for (int32 Index = 0; Index < Blocks.Num(); ++Index)
	{
		Blocks[Index].bSecond = Random.FRand() < Settings.SecondShare;
		Shuffle(Index, 0.f);
	}
	Apply();
}

FTransform AZL_GlitchBlocks::MakeBlock(float LifeAlpha) const
{
	const float Grid = FMath::Max(Settings.BlockSize, 1.f);
	FVector Position = FVector::ZeroVector;
	switch (Settings.Shape)
	{
	case EZL_GlitchShape::Ring:
	{
		const float Angle = Random.FRandRange(0.f, 2.f * PI);
		const float Distance = Radius * Random.FRandRange(0.85f, 1.05f);
		Position = FVector(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, Random.FRandRange(0.f, Grid * 3.f));
		break;
	}
	case EZL_GlitchShape::Column:
		Position = FVector(Random.FRandRange(-Radius, Radius) * 0.4f, Random.FRandRange(-Radius, Radius) * 0.4f, Random.FRandRange(-90.f, 90.f));
		break;
	case EZL_GlitchShape::Burst:
		Position = Random.GetUnitVector() * Radius * FMath::Clamp(LifeAlpha * 1.3f, 0.1f, 1.f) * Random.FRandRange(0.6f, 1.f);
		break;
	default:
		Position = Random.GetUnitVector() * Radius * FMath::Pow(Random.FRand(), 0.5f);
		break;
	}
	// Snap to the grid: blocks jump between cells, never slide.
	Position = FVector(FMath::GridSnap(Position.X, Grid), FMath::GridSnap(Position.Y, Grid), FMath::GridSnap(Position.Z, Grid));

	// Engine cube is 100 cm.
	const float Size = Grid / 100.f;
	FVector Scale(Size * Random.FRandRange(0.5f, 1.5f), Size * Random.FRandRange(0.5f, 1.5f), Size * Random.FRandRange(0.5f, 1.5f));
	if (Random.FRand() < Settings.SliceChance)
	{
		// A horizontal tear: long, thin, flat.
		Scale = FVector(Size * Random.FRandRange(3.f, 9.f), Size * 0.6f, Size * 0.15f);
	}
	return FTransform(FRotator::ZeroRotator, Position, Scale);
}

FTransform AZL_GlitchBlocks::MakeFloorBlock(int32 Index) const
{
	const float Grid = FMath::Max(Settings.BlockSize, 1.f);
	const float Size = Grid / 100.f; // Engine cube is 100 cm.
	const int32 EdgeCount = FMath::RoundToInt(Blocks.Num() * Settings.FloorEdgeShare);
	const int32 ScanCount = FMath::RoundToInt((Blocks.Num() - EdgeCount) * Settings.FloorScanShare);
	const auto Snap = [Grid](float Value) { return FMath::GridSnap(Value, Grid); };

	if (Index < EdgeCount)
	{
		// The edge wall: short flickering pillars and cubes standing on the border.
		const float Angle = Random.FRandRange(0.f, 2.f * PI);
		const float Distance = Radius * Random.FRandRange(0.96f, 1.01f);
		const float Height = Grid * Random.FRandRange(0.5f, 3.5f);
		const FVector Position(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, Snap(Random.FRandRange(0.f, Grid * 2.f)) + Height * 0.5f);
		return FTransform(FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f), Position, FVector(Size * Random.FRandRange(0.4f, 1.2f), Size * Random.FRandRange(0.5f, 1.5f), Height / 100.f));
	}

	// Floor tiles: flat, a couple of cm off the ground (no z-fighting), long ones are tears.
	const float Lift = 1.5f + Random.FRandRange(0.f, 1.5f);
	if (Index < EdgeCount + ScanCount)
	{
		// The scanline band: crosses the disc along X every FloorScanTime, tiles stretched across it (along Y).
		const float Sweep = FMath::Frac(Age / FMath::Max(Settings.FloorScanTime, 0.1f));
		const float X = FMath::Lerp(-Radius, Radius, Sweep) + Random.FRandRange(-Grid, Grid);
		const float HalfChord = FMath::Sqrt(FMath::Max(FMath::Square(Radius * 0.97f) - X * X, 0.f));
		const float Length = FMath::Min(Grid * Random.FRandRange(2.f, 8.f), HalfChord * 2.f);
		const float Y = Random.FRandRange(-HalfChord + Length * 0.5f, FMath::Max(HalfChord - Length * 0.5f, -HalfChord + Length * 0.5f));
		return FTransform(FRotator::ZeroRotator, FVector(Snap(X), Snap(Y), Lift), FVector(Size * 0.4f, Length / 100.f, 0.02f));
	}

	const float Angle = Random.FRandRange(0.f, 2.f * PI);
	const float Distance = Radius * 0.95f * FMath::Sqrt(Random.FRand());
	FVector Position(Snap(FMath::Cos(Angle) * Distance), Snap(FMath::Sin(Angle) * Distance), Lift);
	FVector Scale(Size * Random.FRandRange(0.6f, 2.f), Size * Random.FRandRange(0.6f, 2.f), 0.02f);
	if (Random.FRand() < Settings.SliceChance)
	{
		// A tear along X, kept inside the disc.
		const float MaxLength = 2.f * FMath::Sqrt(FMath::Max(FMath::Square(Radius * 0.97f) - Position.Y * Position.Y, 0.f));
		const float Length = FMath::Min(Grid * Random.FRandRange(3.f, 10.f), MaxLength);
		Position.X = FMath::Clamp(Position.X, -MaxLength * 0.5f + Length * 0.5f, FMath::Max(MaxLength * 0.5f - Length * 0.5f, -MaxLength * 0.5f + Length * 0.5f));
		Scale = FVector(Length / 100.f, Size * 0.35f, 0.02f);
	}
	return FTransform(FRotator::ZeroRotator, Position, Scale);
}

void AZL_GlitchBlocks::Shuffle(int32 Index, float LifeAlpha)
{
	Blocks[Index].Transform = Settings.Shape == EZL_GlitchShape::Floor ? MakeFloorBlock(Index) : MakeBlock(LifeAlpha);
}

void AZL_GlitchBlocks::Apply()
{
	// Fade: shrink over the last 30% of a timed life, or after Stop().
	float Shrink = 1.f;
	if (StopAge >= 0.f)
	{
		Shrink = 1.f - FMath::Clamp((Age - StopAge) / StopFadeTime, 0.f, 1.f);
	}
	else if (Settings.Lifetime > 0.f)
	{
		const float Alpha = Age / Settings.Lifetime;
		Shrink = Alpha > 0.7f ? FMath::Clamp((1.f - Alpha) / 0.3f, 0.f, 1.f) : 1.f;
	}

	TArray<FTransform> A;
	TArray<FTransform> B;
	for (const FBlock& Block : Blocks)
	{
		// Some blocks blink out each step.
		if (Random.FRand() < 0.15f)
		{
			continue;
		}
		FTransform Transform = Block.Transform;
		Transform.SetScale3D(Transform.GetScale3D() * Shrink);
		(Block.bSecond ? B : A).Add(Transform);
	}
	BlocksA->ClearInstances();
	BlocksA->AddInstances(A, false);
	BlocksB->ClearInstances();
	BlocksB->AddInstances(B, false);
}

void AZL_GlitchBlocks::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if ((StopAge >= 0.f && Age - StopAge >= StopFadeTime) || (Settings.Lifetime > 0.f && Age >= Settings.Lifetime))
	{
		Destroy();
		return;
	}

	StepAccumulator += DeltaSeconds;
	const float Step = 1.f / FMath::Max(Settings.StepRate, 1.f);
	if (StepAccumulator < Step)
	{
		return;
	}
	StepAccumulator = FMath::Fmod(StepAccumulator, Step);

	const float LifeAlpha = Settings.Lifetime > 0.f ? Age / Settings.Lifetime : 0.5f;
	// Floor: the scanline band tiles follow the sweep every step.
	int32 AlwaysFrom = 0;
	int32 AlwaysTo = 0;
	if (Settings.Shape == EZL_GlitchShape::Floor)
	{
		AlwaysFrom = FMath::RoundToInt(Blocks.Num() * Settings.FloorEdgeShare);
		AlwaysTo = AlwaysFrom + FMath::RoundToInt((Blocks.Num() - AlwaysFrom) * Settings.FloorScanShare);
	}
	for (int32 Index = 0; Index < Blocks.Num(); ++Index)
	{
		if (Settings.Shape == EZL_GlitchShape::Burst || (Index >= AlwaysFrom && Index < AlwaysTo) || Random.FRand() < Settings.Churn)
		{
			Shuffle(Index, LifeAlpha);
		}
	}
	Apply();
}

void AZL_GlitchBlocks::Stop()
{
	if (StopAge < 0.f)
	{
		StopAge = Age;
	}
}
