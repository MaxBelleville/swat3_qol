#pragma once
#include "common.h"
void GameFixEarly();     // at DLL load: intro skip + menu resolution
void GameFixRepairMenuCfg();   // master-off safety: restore swat.cfg res=800x600 if its menu art is unreachable
void ApplyLastResortMount(int mode);   // mount (1) / unmount (0) Last Resort in Swat.ini; -1 = leave alone
void GameFixInstall();   // at the first DirectDrawCreate: everything else
void GameFixApplyDrawDistance();   // re-apply the draw distance patch (console command)
void GameFixApplyTextureLimit();   // re-apply the texture limit patch (console command)
void GameFixLightmap32Set(bool on);   // install/remove the lightmap32 converter cave patches (blmaps auto-suspend)
