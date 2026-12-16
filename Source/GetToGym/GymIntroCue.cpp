#include "GymIntroCue.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GymControlIcons.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Text/STextBlock.h"

void FGymIntroCue::Attach(const APawn& Rider, const TSharedRef<SWidget>& Content)
{
    Hide();
    UGameViewportClient* Client = Rider.GetWorld()->GetGameViewport();
    if (!Client || !Rider.IsLocallyControlled()) return;

    Widget = Content;
    Widget->SetVisibility(EVisibility::HitTestInvisible);
    Viewport = Client;
    Client->AddViewportWidgetContent(Content);
}

void FGymIntroCue::ShowKeys(const APawn& Rider)
{
    const auto* PC = Cast<APlayerController>(Rider.GetController());
    if (!PC) return;

    Attach(Rider, SNew(SConstraintCanvas)
        + SConstraintCanvas::Slot()
        .Anchors(FAnchors(.19f, .84f))
        .AutoSize(true)
        [ GymControlIcons::Keys(PC) ]);
}

void FGymIntroCue::ShowDialogue(const APawn& Rider, const FText& Text)
{
    const FLinearColor Ink(.006f, .012f, .025f);
    FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 30.f);
    Font.OutlineSettings = FFontOutlineSettings(3, Ink);
    Attach(Rider, SNew(SConstraintCanvas)
        + SConstraintCanvas::Slot()
        .Anchors(FAnchors(.5f, .925f))
        .AutoSize(true)
        [
            SNew(STextBlock)
            .Text(Text)
            .Font(Font)
            .ShadowColorAndOpacity(Ink)
            .ShadowOffset(FVector2D(0., 3.))
            .ColorAndOpacity(FLinearColor(1.f, .965f, .85f))
        ]);
}

void FGymIntroCue::ShowMouse(const APawn& Rider)
{
    const auto* PC = Cast<APlayerController>(Rider.GetController());
    if (!PC) return;

    const TWeakObjectPtr<const APawn> Pawn(&Rider);
    TSharedRef<SConstraintCanvas> Overlay = SNew(SConstraintCanvas);
    // Evaluate during layout, after the camera has followed the bar. Normalized
    // screen coordinates keep the icons on their respective wheels at any DPI.
    for (const bool bRight : { false, true })
    {
        const FVector Top(0., bRight ? 80. : -80., 62.);
        Overlay->AddSlot()
            .Anchors_Lambda([Pawn, Top]()
            {
                const APawn* Actor = Pawn.Get();
                const auto* Player = Actor ? Cast<APlayerController>(Actor->GetController()) : nullptr;
                if (!Player) return FAnchors(-1.f, -1.f);
                int32 Width, Height;
                Player->GetViewportSize(Width, Height);
                FVector2D Pixel;
                const FVector Point = Actor->GetActorTransform().TransformPositionNoScale(Top);
                if (Width <= 0 || Height <= 0 || !Player->ProjectWorldLocationToScreen(Point, Pixel))
                    return FAnchors(-1.f, -1.f);
                return FAnchors(float(Pixel.X / Width), float(Pixel.Y / Height));
            })
            .Alignment(FVector2D(.5, 1.))
            .AutoSize(true)
            [ GymControlIcons::Mouse(PC, bRight) ];
    }
    Attach(Rider, Overlay);
}

void FGymIntroCue::SetOpacity(float Opacity)
{
    if (Widget) Widget->SetRenderOpacity(FMath::Clamp(Opacity, 0.f, 1.f));
}

void FGymIntroCue::Hide()
{
    if (Widget && Viewport.IsValid())
        Viewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
    Widget.Reset();
    Viewport.Reset();
}
