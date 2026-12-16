#pragma once

#include "CoreMinimal.h"

class APawn;
class SWidget;
class UGameViewportClient;

/** One hint or line of dialogue at a time, without taking input focus. */
struct FGymIntroCue
{
    void ShowKeys(const APawn& Rider);
    void ShowDialogue(const APawn& Rider, const FText& Text);
    void ShowMouse(const APawn& Rider);
    void SetOpacity(float Opacity);
    void Hide();

private:
    void Attach(const APawn& Rider, const TSharedRef<SWidget>& Content);
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TSharedPtr<SWidget> Widget;
};
