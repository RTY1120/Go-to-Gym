#include "GymBed.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/Scene.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"

void GymBed::Create(AActor& Owner, const FTransform& FloorFrame)
{
    if (Owner.GetNetMode() == NM_DedicatedServer) return;

    // Reuse the engine shapes already referenced by the checkpoint and ride effects.
    enum EShape { Block, Drum, Oval, Panel, ShapeCount };
    UStaticMesh* Shapes[ShapeCount] = {
        LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")),
        LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")),
        LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"))
    };
    Shapes[Panel] = Shapes[Block];
    auto* Paint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Shapes[Block] || !Shapes[Drum] || !Shapes[Oval] || !Paint) return;

    TMap<FColor, TArray<FTransform>> Groups[ShapeCount];
    const auto Part = [&](EShape Shape, FColor Color, FVector Center, FVector Size, FRotator Rotation = FRotator::ZeroRotator)
    {
        Groups[Shape].FindOrAdd(Color).Emplace(Rotation, Center, Size / 100.);
    };
    const FColor Walnut(98, 54, 45), Oak(175, 105, 66), Brass(228, 157, 68);
    const FColor Ink(28, 44, 62), Teal(34, 106, 117), Seafoam(101, 183, 175);
    const FColor Linen(241, 234, 214), Ivory(255, 249, 230), Saffron(238, 172, 68);
    const FRotator AlongX(90, 0, 0), AlongY(0, 0, 90);

    // Open towards the bar and the camera arc. Partition the rear wall around
    // a real opening so the map's morning sky shows through the window.
    const FColor Plaster(218, 206, 181), Wainscot(75, 117, 125);
    Part(Panel, Plaster, {-52, 203, 120}, {424, 4, 240});
    Part(Panel, Plaster, {-265, -155, 120}, {4, 130, 240});
    Part(Panel, Plaster, {-265, 143.5, 120}, {4, 115, 240});
    Part(Panel, Plaster, {-265, -2, 35}, {4, 176, 70});
    Part(Panel, Plaster, {-265, -2, 220}, {4, 176, 40});
    Part(Panel, Wainscot, {-52, 200, 31}, {424, 2, 62});
    Part(Panel, Wainscot, {-262, -10, 31}, {2, 420, 62});
    for (double Z : {5., 62.})
    {
        const double Height = Z < 10. ? 10. : 4.;
        Part(Panel, Linen, {-52, 198, Z}, {424, 3, Height});
        Part(Panel, Linen, {-260, -10, Z}, {3, 420, Height});
    }
    for (double Y : {-90., -2., 86.})
        Part(Panel, Ivory, {-262, Y, 135}, {6, 6, 136});
    for (double Z : {70., 135., 200.})
        Part(Panel, Ivory, {-262, -2, Z}, {6, 176, 5});
    Part(Panel, Oak, {-260, -2, 69}, {10, 192, 4});

    // A framed sunrise and barbell motif above the headboard.
    Part(Panel, Walnut, {-79, 199, 155}, {106, 4, 78});
    Part(Panel, Linen, {-79, 196.8, 155}, {101, 1, 73});
    Part(Panel, Ink, {-79, 196, 155}, {90, 1, 62});
    Part(Drum, Saffron, {-79, 195, 157}, {45, 45, 1.2}, AlongY);
    Part(Panel, Teal, {-79, 194, 135}, {90, 1, 22});
    Part(Panel, Ivory, {-79, 193, 150}, {76, 1, 2.5});
    for (double Side : {-1., 1.})
    {
        Part(Panel, Ivory, {-79 + 26 * Side, 193, 150}, {6, 1, 23});
        Part(Panel, Ivory, {-79 + 32 * Side, 193, 150}, {3, 1, 15});
    }

    // A nearly flush wood floor keeps the same foot contacts as the test deck.
    const FColor Boards[] = {FColor(175, 127, 92), FColor(191, 144, 105), FColor(182, 134, 99)};
    Part(Panel, Walnut, {-52, -9, .01}, {424, 422, .02});
    for (int i = 0; i < 16; ++i)
    {
        const double X = -250.75 + 26.5 * i;
        const double Joint = -9. + ((i % 3) - 1) * 60.;
        Part(Panel, Boards[i % 3], {X, (Joint - 220.) / 2., .04}, {26.2, 219.7 + Joint, .06});
        Part(Panel, Boards[(i + 1) % 3], {X, (Joint + 202.) / 2., .04}, {26.2, 201.7 - Joint, .06});
    }

    // A stitched rug just above the deck. The floor remains the sole collision surface.
    Part(Block, Ink, {-62, 0, .06}, {268, 292, .12});
    for (double Side : {-1., 1.})
    {
        Part(Block, Seafoam, {-62, Side * 136, .16}, {268, 5, .08});
        Part(Block, Saffron, {-62, Side * 129, .16}, {268, 1.5, .08});
        for (int i = 0; i < 26; ++i)
            Part(Block, Linen, {-187. + i * 10., Side * 148.5, .07}, {5, 5, .14});
    }

    // Raised oak platform and upholstered headboard at the +Y end.
    for (double X : {-145., -12.})
        for (double Y : {-99., 99.})
        {
            Part(Block, Walnut, {X, Y, 9}, {9, 9, 18});
            Part(Block, Brass, {X, Y, 2}, {9.3, 9.3, 4});
        }
    Part(Block, Walnut, {-79, 0, 23}, {156, 219, 14});
    Part(Block, Oak, {-79, 0, 31}, {158, 224, 5});
    Part(Block, Walnut, {-79, 115, 58}, {160, 9, 90});
    Part(Block, Oak, {-79, 115, 103}, {163, 11, 4});
    for (int i = 0; i < 7; ++i)
    {
        const double X = -145. + i * 22.;
        Part(Block, Teal, {X, 109, 76}, {21, 6, 46});
        Part(Drum, Teal, {X, 109, 99}, {21, 4, 6}, AlongY);
        Part(Drum, Brass, {X, 105.6, 79}, {2.4, 2.4, 1}, AlongY);
    }

    // The flat sleeping surface ends at X=0 and is 50 cm above the floor.
    // Cap the long sides with rolls so fabric edges stay soft in close-up.
    Part(Block, Linen, {-78, 0, 41.75}, {150, 214, 16.5});
    for (double Side : {-1., 1.})
    {
        Part(Drum, Linen, {-78 + Side * 75, 0, 41.75}, {6, 16.5, 214}, AlongY);
        Part(Drum, Linen, {-78, Side * 107, 41.75}, {16.5, 6, 150}, AlongX);
        for (double X : {-153., -3.})
            Part(Oval, Linen, {X, Side * 107, 41.75}, {6, 6, 16.5});
    }
    Part(Oval, Ivory, {-34, 73, 51.5}, {66, 48, 10}, FRotator(0, -4, 0));
    Part(Oval, Ivory, {-114, 76, 53}, {72, 49, 15}, FRotator(0, 5, 0));

    // The quilt is pushed to the far half, clear of the hero's arms and knees.
    Part(Block, Teal, {-114, -37, 51.5}, {86, 148, 4});
    for (int i = 0; i < 6; ++i)
        Part(Drum, Teal, {-114, -100. + i * 23., 53}, {8, 26, 86}, AlongX);
    Part(Drum, Teal, {-71, -37, 52}, {8, 9, 148}, AlongY);
    Part(Block, Teal, {-114, -112, 42}, {86, 6, 22});
    Part(Drum, Teal, {-114, -110, 52}, {9, 10, 86}, AlongX);
    Part(Block, Saffron, {-114, -115.1, 37}, {86, .4, 3});
    Part(Block, Seafoam, {-114, 28, 56}, {91, 21, 5});
    Part(Drum, Seafoam, {-114, 19, 57}, {10, 11, 91}, AlongX);
    Part(Block, Linen, {-114, 31, 58.6}, {91, 2, .4});

    // Bedside cabinet and a brass reading lamp, outside the walking lane.
    for (double X : {9., 49.})
        for (double Y : {125., 157.})
            Part(Block, Walnut, {X, Y, 7}, {5, 5, 14});
    Part(Block, Walnut, {29, 141, 31}, {49, 42, 38});
    Part(Block, Oak, {29, 141, 52}, {53, 46, 4});
    for (double Z : {22., 40.})
    {
        Part(Block, Oak, {29, 119, Z}, {46, 2, 16});
        Part(Block, Brass, {29, 117, Z}, {12, 3, 2});
    }
    Part(Drum, Brass, {19, 146, 55.5}, {19, 19, 3});
    Part(Drum, Brass, {19, 146, 73}, {3, 3, 33});
    Part(Drum, FColor(255, 211, 127), {19, 146, 92}, {32, 32, 23});
    for (double Z : {80.5, 103.5})
        Part(Drum, Brass, {19, 146, Z}, {33, 33, 1.5});

    // A clock faces the foot of the bed. Hands point to six o'clock.
    Part(Drum, Ink, {43, 130, 64}, {18, 18, 8}, AlongY);
    Part(Drum, Ivory, {43, 125.8, 64}, {15, 15, .6}, AlongY);
    Part(Block, Ink, {43, 125, 67}, {.8, .7, 6});
    Part(Block, Ink, {43, 125, 62}, {1.5, .7, 4});
    for (double X : {37., 49.})
    {
        Part(Drum, Brass, {X, 130, 56}, {2, 2, 4});
        Part(Oval, Brass, {X, 130, 72}, {8, 8, 5});
    }

    // Only share the pawn's lifetime. No attachment to the moving axle.
    for (int32 i = 0; i < ShapeCount; ++i)
    {
        for (const auto& Batch : Groups[i])
        {
            auto* Mesh = NewObject<UInstancedStaticMeshComponent>(&Owner, NAME_None, RF_Transient);
            Mesh->SetAbsolute(true, true, true);
            Mesh->SetWorldTransform(FloorFrame);
            Mesh->SetMobility(EComponentMobility::Static);
            Mesh->SetCollisionProfileName(TEXT("NoCollision"));
            Mesh->SetGenerateOverlapEvents(false);
            Mesh->SetCanEverAffectNavigation(false);
            // Keep the open test map's sunlight on the character throughout the turn.
            if (i == Panel) Mesh->SetCastShadow(false);
            Mesh->SetStaticMesh(Shapes[i]);
            Mesh->SetMaterial(0, Paint);
            Mesh->SetColorParameterValueOnMaterials(TEXT("Color"), FLinearColor::FromSRGBColor(Batch.Key));
            Mesh->AddInstances(Batch.Value, false, false, false);
            Mesh->RegisterComponent();
        }
    }
    auto* Glow = NewObject<UPointLightComponent>(&Owner, NAME_None, RF_Transient);
    Glow->SetAbsolute(true, true, true);
    Glow->SetWorldLocation(FloorFrame.TransformPosition(FVector(19, 146, 85)));
    Glow->SetMobility(EComponentMobility::Movable);
    Glow->SetCastShadows(false);
    Glow->SetLightColor(FLinearColor(1.f, .48f, .17f));
    Glow->SetIntensityUnits(ELightUnits::Lumens);
    Glow->SetIntensity(28.f);
    Glow->SetSourceRadius(9.f);
    Glow->SetAttenuationRadius(128.f);
    Glow->RegisterComponent();
}
