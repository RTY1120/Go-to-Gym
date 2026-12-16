#pragma once

#include "Templates/SharedPointer.h"

class APlayerController;
class SWidget;

namespace GymControlIcons
{
    TSharedRef<SWidget> Keys(const APlayerController* Player);
    TSharedRef<SWidget> Mouse(const APlayerController* Player, bool bRightButton);
}
