#include "GymControlIcons.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

namespace
{
    enum class EControlGlyph { Keys, LeftMouse, RightMouse };

    class SGymControlGlyph final : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(SGymControlGlyph) {}
        SLATE_END_ARGS()

        void Construct(const FArguments&, const APlayerController* InPlayer, EControlGlyph InGlyph)
        {
            Player = InPlayer;
            Glyph = InGlyph;
            // Reflect held inputs even under a cached HUD. Never take keyboard or pointer focus.
            ForceVolatile(true);
        }

        virtual FVector2D ComputeDesiredSize(float) const override
        {
            return Glyph == EControlGlyph::Keys ? FVector2D(186., 122.) : FVector2D(58., 86.);
        }

        virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
            FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool) const override
        {
            const APlayerController* PC = Player.Get();
            const FLinearColor Tint = Style.GetColorAndOpacityTint();
            const FLinearColor Ink(0.009f, 0.022f, 0.044f);
            const FLinearColor Shell(0.98f, 0.955f, 0.86f);
            const FLinearColor Mint(0.095f, 0.96f, 0.64f);
            const FLinearColor Shadow(0.003f, 0.008f, 0.016f, 0.38f);
            const auto Box = [&](int32 Z, FVector2f Position, FVector2f Size,
                const FSlateRoundedBoxBrush& Brush, FLinearColor Color)
            {
                FSlateDrawElement::MakeBox(Elements, Layer + Z,
                    Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position)),
                    &Brush, ESlateDrawEffect::None, Tint * Color);
            };

            if (Glyph == EControlGlyph::Keys)
            {
                static const FSlateRoundedBoxBrush Rim(FLinearColor::White, 11.f);
                static const FSlateRoundedBoxBrush Cap(FLinearColor::White, 8.f);
                static const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 24.f);
                const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
                const auto Key = [&](const FKey& Code, const FString& Label, FVector2f Origin)
                {
                    const bool bDown = PC && PC->IsInputKeyDown(Code);
                    const FVector2f Face = Origin + FVector2f(3, bDown ? 8 : 3);
                    Box(0, Origin + FVector2f(0, 4), {58, 55}, Rim, Shadow);
                    Box(1, Origin, {58, 56}, Rim, Ink);
                    Box(2, Origin + FVector2f(3, 4), {52, 49}, Cap, FLinearColor(.42f, .51f, .55f));
                    Box(3, Face, {52, 45}, Cap, bDown ? Mint : Shell);
                    const FVector2f TextSize = Measure->Measure(Label, Font);
                    const FVector2f TextOrigin = Face + (FVector2f(52, 45) - TextSize) * .5f;
                    FSlateDrawElement::MakeText(Elements, Layer + 4,
                        Geometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(TextOrigin)),
                        Label, Font, ESlateDrawEffect::None, Tint * Ink);
                };
                Key(EKeys::W, TEXT("W"), {64, 0});
                Key(EKeys::A, TEXT("A"), {0, 63});
                Key(EKeys::S, TEXT("S"), {64, 63});
                Key(EKeys::D, TEXT("D"), {128, 63});
                return Layer + 4;
            }

            static const FSlateRoundedBoxBrush Body(FLinearColor::White, 28.f);
            static const FSlateRoundedBoxBrush Left(FLinearColor::White, FVector4(23, 2, 2, 2));
            static const FSlateRoundedBoxBrush Right(FLinearColor::White, FVector4(2, 23, 2, 2));
            static const FSlateRoundedBoxBrush Palm(FLinearColor::White, FVector4(2, 2, 23, 23));
            static const FSlateRoundedBoxBrush Wheel(FLinearColor::White, 6.f);
            const bool bRight = Glyph == EControlGlyph::RightMouse;
            const bool bDown = PC && PC->IsInputKeyDown(bRight ? EKeys::RightMouseButton : EKeys::LeftMouseButton);
            const FLinearColor Active = bDown ? FLinearColor(1.f, .50f, .054f) : Mint;
            const FLinearColor Muted(.083f, .121f, .165f);
            Box(0, {0, 4}, {58, 82}, Body, Shadow);
            Box(1, {0, 0}, {58, 82}, Body, Ink);
            Box(2, {4, 4}, {23, 34}, Left, bRight ? Muted : Active);
            Box(2, {31, 4}, {23, 34}, Right, bRight ? Active : Muted);
            Box(2, {4, 42}, {50, 36}, Palm, Shell);
            Box(3, {23, 13}, {12, 22}, Wheel, Ink);
            Box(4, {26, 16}, {6, 16}, Wheel, Shell);
            return Layer + 4;
        }

    private:
        TWeakObjectPtr<const APlayerController> Player;
        EControlGlyph Glyph = EControlGlyph::Keys;
    };
}

TSharedRef<SWidget> GymControlIcons::Keys(const APlayerController* Player)
{
    return SNew(SGymControlGlyph, Player, EControlGlyph::Keys).Visibility(EVisibility::HitTestInvisible);
}

TSharedRef<SWidget> GymControlIcons::Mouse(const APlayerController* Player, bool bRightButton)
{
    const EControlGlyph Glyph = bRightButton ? EControlGlyph::RightMouse : EControlGlyph::LeftMouse;
    return SNew(SGymControlGlyph, Player, Glyph).Visibility(EVisibility::HitTestInvisible);
}
