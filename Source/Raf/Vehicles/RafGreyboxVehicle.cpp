#include "RafGreyboxVehicle.h"
#include "RafToggleInteractableComponent.h"
#include "RafVehicleTestMotionComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

ARafGreyboxVehicle::ARafGreyboxVehicle(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UBoxComponent>(ARafVehicle::HullComponentName))
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cube = CubeFinder.Object;

	// inside dimensions of the room
	constexpr float Length = 1200.0f;
	constexpr float Width = 600.0f;
	constexpr float Height = 360.0f;
	constexpr float Wall = 20.0f;

	// doorway in the back (-X) wall
	constexpr float DoorWidth = 200.0f;
	constexpr float DoorHeight = 250.0f;

	const float OuterLength = Length + 2.0f * Wall;
	const float OuterWidth = Width + 2.0f * Wall;

	// the hull is a box (swapped in above) that encloses the whole room
	UBoxComponent* HullBox = CastChecked<UBoxComponent>(GetHull());
	HullBox->InitBoxExtent(FVector(OuterLength, OuterWidth, Height + 2.0f * Wall) * 0.5f);

	// float like a submarine: no gravity, with water-like drag
	HullBox->SetEnableGravity(false);
	HullBox->SetLinearDamping(0.5f);
	HullBox->SetAngularDamping(1.0f);
	HullBox->BodyInstance.SetMassOverride(20000.0f);

	// floor and roof cover the full footprint
	const float CapZ = Height * 0.5f + Wall * 0.5f;
	AddPiece(TEXT("Floor"), Cube, FVector(0.0f, 0.0f, -CapZ), FVector(OuterLength, OuterWidth, Wall));
	AddPiece(TEXT("Roof"), Cube, FVector(0.0f, 0.0f, CapZ), FVector(OuterLength, OuterWidth, Wall));

	// side walls run the full length so the corners are closed
	const float SideY = Width * 0.5f + Wall * 0.5f;
	AddPiece(TEXT("LeftWall"), Cube, FVector(0.0f, -SideY, 0.0f), FVector(OuterLength, Wall, Height));
	AddPiece(TEXT("RightWall"), Cube, FVector(0.0f, SideY, 0.0f), FVector(OuterLength, Wall, Height));

	// the front wall sits between the side walls
	const float EndX = Length * 0.5f + Wall * 0.5f;
	AddPiece(TEXT("FrontWall"), Cube, FVector(EndX, 0.0f, 0.0f), FVector(Wall, Width, Height));

	// back wall: a pillar on each side of the doorway and a lintel above it
	const float PillarWidth = (Width - DoorWidth) * 0.5f;
	const float PillarY = DoorWidth * 0.5f + PillarWidth * 0.5f;
	AddPiece(TEXT("BackWallLeft"), Cube, FVector(-EndX, -PillarY, 0.0f), FVector(Wall, PillarWidth, Height));
	AddPiece(TEXT("BackWallRight"), Cube, FVector(-EndX, PillarY, 0.0f), FVector(Wall, PillarWidth, Height));

	const float LintelHeight = Height - DoorHeight;
	const float LintelZ = -Height * 0.5f + DoorHeight + LintelHeight * 0.5f;
	//AddPiece(TEXT("BackWallLintel"), Cube, FVector(-EndX, 0.0f, LintelZ), FVector(Wall, DoorWidth, LintelHeight));

	// sliding door just inside the doorway, as tall as the room because the doorway has no lintel.
	// Open, it lies against the inside of the right pillar
	constexpr float DoorThickness = 10.0f;
	const float DoorX = -Length * 0.5f + DoorThickness * 0.5f;
	DoorClosedLocation = FVector(DoorX, 0.0f, 0.0f);
	DoorOpenLocation = FVector(DoorX, DoorWidth, 0.0f);
	Door = AddPiece(TEXT("Door"), Cube, DoorOpenLocation, FVector(DoorThickness, DoorWidth, Height));

	// players open and close it through the interaction system. It starts open, so boarding works as before
	DoorToggle = CreateDefaultSubobject<URafToggleInteractableComponent>(TEXT("DoorToggle"));
	DoorToggle->SetupAttachment(Door);
	DoorToggle->PromptWhenOn = NSLOCTEXT("RafGreyboxVehicle", "CloseDoor", "close door");
	DoorToggle->PromptWhenOff = NSLOCTEXT("RafGreyboxVehicle", "OpenDoor", "open door");
	DoorToggle->SetIsOn(true);

	// boarding volume: 1 m around the hull, 50 cm below it and 2.5 m above the roof
	constexpr float BoardingSide = 100.0f;
	constexpr float BoardingBelow = 50.0f;
	constexpr float BoardingAbove = 250.0f;
	const FVector HullExtent = HullBox->GetUnscaledBoxExtent();

	UBoxComponent* Boarding = GetBoardingVolume();
	Boarding->InitBoxExtent(FVector(HullExtent.X + BoardingSide, HullExtent.Y + BoardingSide, HullExtent.Z + (BoardingBelow + BoardingAbove) * 0.5f));
	Boarding->SetRelativeLocation(FVector(0.0f, 0.0f, (BoardingAbove - BoardingBelow) * 0.5f));

	// light the room from the ceiling
	InteriorLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("InteriorLight"));
	InteriorLight->SetupAttachment(HullBox);
	InteriorLight->SetRelativeLocation(FVector(0.0f, 0.0f, Height * 0.5f - 50.0f));
	InteriorLight->SetIntensityUnits(ELightUnits::Lumens);
	InteriorLight->SetIntensity(5000.0f);
	InteriorLight->SetAttenuationRadius(1500.0f);
	InteriorLight->SetCastShadows(false);

	// move it around, and keep it level so a test run doesn't end upside down
	TestMotion = CreateDefaultSubobject<URafVehicleTestMotionComponent>(TEXT("TestMotion"));
	TestMotion->UprightStrength = 2.0f;
}

void ARafGreyboxVehicle::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	UpdateDoor();
}

void ARafGreyboxVehicle::BeginPlay()
{
	Super::BeginPlay();

	// the state replicates through the toggle, so every machine moves its own copy of the door
	DoorToggle->OnToggled.AddDynamic(this, &ARafGreyboxVehicle::OnDoorToggled);
	UpdateDoor();
}

void ARafGreyboxVehicle::OnDoorToggled(bool bIsOpen)
{
	UpdateDoor();
}

void ARafGreyboxVehicle::UpdateDoor()
{
	Door->SetRelativeLocation(DoorToggle->IsOn() ? DoorOpenLocation : DoorClosedLocation);
}

UStaticMeshComponent* ARafGreyboxVehicle::AddPiece(FName Name, UStaticMesh* Cube, const FVector& Center, const FVector& Size)
{
	UStaticMeshComponent* Piece = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Piece->SetupAttachment(GetHull());
	Piece->SetStaticMesh(Cube);
	Piece->SetRelativeLocation(Center);

	// the engine cube is 100 cm on each side
	Piece->SetRelativeScale3D(Size / 100.0f);

	Piece->SetCollisionProfileName(PassengerCollisionProfile);
	Piece->SetCanEverAffectNavigation(false);
	Pieces.Add(Piece);

	return Piece;
}
