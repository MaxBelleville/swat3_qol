#pragma once
#include "common.h"
void GameFixEarly();     // at DLL load: intro skip + menu resolution
void GameFixInstall();   // at the first DirectDrawCreate: everything else
void GameFixApplyDrawDistance();   // re-apply the draw distance patch (console command)
void GameFixApplyTextureLimit();   // re-apply the texture limit patch (console command)
void GameFixLightmap32Set(bool on);   // install/remove the lightmap32 converter cave patches (blmaps auto-suspend)
