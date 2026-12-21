# Actor and Char initialization notes

Static analysis of `swat_original.exe` with Ghidra 12.2 headless pseudocode and references, cross-checked against Rizin 0.8.1 on a disposable copy of `swat-named127.rzdb`. The decompiles completed for all three targets; this note records the observed metadata arguments and offsets without assigning semantics to the numeric kind/flag codes.

## Class and constructor relationship

- `0x5ece40` is the `actor` initializer/constructor: it calls `FUN_0041b0f0("actor", 1000, "GameEntity", &DAT_00740510, 0x24)`, stores the result in `DAT_006c1670`, writes vtable pointer `PTR_FUN_006680a0`, and registers 36 reflected entries (the `+0x0c` entry's label remains `DAT_006a7d70`, plus 35 named members). It sets one-time flag `DAT_00740750` and registers `LAB_005ed880` with the CRT atexit wrapper at `0x62a776`.
- `0x5dca00` is the `Char` initializer/constructor: the class descriptor begins with the observed ASCII string `Char` at `0x6965b8`; it calls the actor initializer first with the same `this` in ECX, writes vtable pointer `PTR_FUN_00667f08`, then registers 91 named members. It calls `FUN_0041b0f0(&DAT_006965b8, 5000, "actor", &DAT_0073fd30, 0x5b)` and stores the result in `DAT_006c1664`. One-time flag: `DAT_007402e0`; atexit callback: `LAB_005de4b0` through `0x62a776`.
- The direct constructor edge is `Char (0x5dca00) -> actor (0x5ece40)`; Ghidra/Rizin found no reverse direct call. `0x5ece40` has 14 incoming direct calls including the Char constructor; `0x5dca00` has 12 incoming calls from constructor thunks.
- The base actor schema covers transform, physics, collision and rendering. Char extends it with character position/aim, client control, health/skill/role, score, AI, state, injury, and equipment-related metadata. The full observed descriptor tables follow. Kind and flag values are the raw values passed to `FUN_0041b390`.

### `actor` / `GameEntity` descriptor entries (36 total)

| Offset | Field | Kind | Flag |
|---:|---|---:|---:|
| `+0xc` | `DAT_006a7d70` | 2 | 0 |
| `+0x34` | `s_mLastPos_006ba380` | 1 | 0 |
| `+0x5c` | `s_mPosVel_006ba378` | 1 | 0 |
| `+0x84` | `s_mPosAccel_006ba36c` | 1 | 0 |
| `+0xac` | `s_mPosTargetVel_006ba35c` | 1 | 0 |
| `+0xd4` | `s_mRotationAxis_006ba34c` | 2 | 1 |
| `+0xfc` | `s_mAngle_006ba344` | 2 | 0 |
| `+0x114` | `s_mLastAngle_006ba338` | 1 | 0 |
| `+0x12c` | `s_mAngleVel_006ba32c` | 1 | 0 |
| `+0x144` | `s_mAngleAccel_006ba320` | 1 | 0 |
| `+0x15c` | `s_mAngleTargetVel_006ba310` | 1 | 0 |
| `+0x174` | `s_mMass_006ba308` | 2 | 1 |
| `+0x18c` | `s_mBoundHeightA_006ba2f8` | 2 | 1 |
| `+0x1a4` | `s_mBoundHeightB_006ba2e8` | 2 | 1 |
| `+0x1bc` | `s_mBoundBoxHeight_006ba2d8` | 2 | 1 |
| `+0x1d4` | `s_mBoundRadius_006ba2c8` | 2 | 1 |
| `+0x1ec` | `s_mCollideWorld_006ba2b8` | 2 | 1 |
| `+0x200` | `s_mCollideActors_006ba2a8` | 2 | 1 |
| `+0x214` | `s_mHeightOffGround_006ba294` | 2 | 1 |
| `+0x22c` | `s_mMoveAxes_006ba288` | 2 | 1 |
| `+0x254` | `s_mFalling_006ba27c` | 1 | 0 |
| `+0x268` | `s_mVisible_006ba0f0` | 2 | 1 |
| `+0x27c` | `s_mGravMult_006ba1e8` | 1 | 0 |
| `+0x294` | `s_mFricMult_006ba1dc` | 1 | 0 |
| `+0x2ac` | `s_mSolid_006ba274` | 1 | 0 |
| `+0x2c0` | `s_mSolidHandle_006ba264` | 2 | 1 |
| `+0x2fc` | `s_mSprite_006ba25c` | 1 | 0 |
| `+0x310` | `s_mSpriteIndex_006ba12c` | 2 | 1 |
| `+0x324` | `s_mRender_006ba254` | 2 | 1 |
| `+0x338` | `s_mExpires_006ba248` | 1 | 0 |
| `+0x350` | `s_mRenderOffset_006ba238` | 2 | 1 |
| `+0x378` | `s_mOrigin_006ba230` | 2 | 1 |
| `+0x3a0` | `s_mBoundCircle1_006ba220` | 1 | 0 |
| `+0x3b4` | `s_mBoundCircle2_006ba210` | 1 | 0 |
| `+0x3c8` | `s_mBoundBoxLines_006ba200` | 1 | 0 |
| `+0x3dc` | `s_mShowBounds_006ba1f4` | 2 | 1 |

### `Char` / `actor` descriptor entries (91 total)

| Offset | Field | Kind | Flag |
|---:|---|---:|---:|
| `+0x3f4` | `s_mCharPos_006b93f4` | 2 | 0 |
| `+0x41c` | `s_mRespawnPos_006b93e8` | 2 | 1 |
| `+0x444` | `s_mLastValidPos_006b93d8` | 1 | 0 |
| `+0x46c` | `s_mLastPosTime_006b93c8` | 1 | 0 |
| `+0x6dc` | `s_mNextAimHeading_006b937c` | 1 | 0 |
| `+0x6f4` | `s_mAimHeading_006b93a0` | 1 | 0 |
| `+0x70c` | `s_mServerAimHeading_006b938c` | 2 | 0 |
| `+0x724` | `s_mAimPitch_006b93bc` | 2 | 0 |
| `+0x73c` | `s_mNextAimPitch_006b93ac` | 1 | 0 |
| `+0x754` | `s_mAimPoint_006b9370` | 1 | 0 |
| `+0x77c` | `s_mCharHeading_006b9360` | 2 | 0 |
| `+0x794` | `s_mNextCharHeading_006b934c` | 1 | 0 |
| `+0x7ac` | `s_mCharPitch_006b9340` | 2 | 1 |
| `+0x7c4` | `s_mInertialMove_006b9330` | 1 | 0 |
| `+0x7dc` | `s_mCharBank_006b9324` | 2 | 1 |
| `+0x7f4` | `s_mPitch_006b931c` | 1 | 1 |
| `+0x80c` | `s_mBank_006b9314` | 1 | 1 |
| `+0x824` | `s_mCrouchOffset_006b9294` | 1 | 0 |
| `+0x83c` | `s_mActions_006b9308` | 1 | 0 |
| `+0x854` | `s_mSentActions_006b92f8` | 2 | 0 |
| `+0x86c` | `s_mUseStrength_006b92e8` | 1 | 0 |
| `+0x880` | `s_mUseTarget_006b92dc` | 1 | 0 |
| `+0x898` | `s_mPrimaryItem_006b92cc` | 2 | 1 |
| `+0x8ac` | `s_mSecondaryItem_006b92bc` | 2 | 1 |
| `+0x8c0` | `s_mNextItem_006b92b0` | 1 | 1 |
| `+0x8d4` | `s_mCmdNotify_006b92a4` | 1 | 0 |
| `+0x9ac` | `s_mTurnToHeading_006b9284` | 1 | 0 |
| `+0x9c4` | `s_mEyeHeight_006b9278` | 2 | 1 |
| `+0x9dc` | `s_mViewOffset_006b926c` | 2 | 0 |
| `+0xa04` | `s_mClientViewOffset_006b9258` | 1 | 0 |
| `+0xa44` | `s_mHealth_006b920c` | 2 | 1 |
| `+0xa58` | `s_mIsClientControlled_006b9244` | 2 | 1 |
| `+0xa6c` | `s_mControllingID_006b9234` | 2 | 1 |
| `+0xa80` | `s_mClientRequestID_006b9220` | 3 | 1 |
| `+0xa94` | `s_mRespawned_006b9214` | 2 | 1 |
| `+0xaa8` | `s_mSkill_006b9204` | 2 | 0 |
| `+0xabc` | `s_mRace_006b91f0` | 2 | 1 |
| `+0xad0` | `s_mMaxSkill_006b91f8` | 1 | 1 |
| `+0xae4` | `s_mCharID_006b91dc` | 2 | 1 |
| `+0xaf8` | `s_mCharRole_006b91d0` | 2 | 1 |
| `+0xb0c` | `s_mCurCharRole_006b91c0` | 2 | 1 |
| `+0xb20` | `s_mCharType_006b91b4` | 2 | 1 |
| `+0xb34` | `s_mCharName_006b91e4` | 2 | 1 |
| `+0xb64` | `s_mCharBoundRadius_006b91a0` | 2 | 1 |
| `+0xb7c` | `s_mDeadTime_006b9194` | 2 | 1 |
| `+0xb94` | `s_mRebornTime_006b9188` | 2 | 1 |
| `+0xbb0` | `s_mScore_006b9180` | 2 | 1 |
| `+0xbc4` | `s_mTimesDied_006b9174` | 2 | 1 |
| `+0xbd8` | `s_mGoodKills_006b9168` | 2 | 1 |
| `+0xbec` | `s_mBadKills_006b915c` | 2 | 1 |
| `+0xc00` | `s_mEvacs_006b9154` | 2 | 1 |
| `+0xc14` | `s_mAICmd_006b914c` | 3 | 1 |
| `+0xc28` | `s_mAICmdEntity_006b913c` | 3 | 1 |
| `+0xc40` | `s_mAICmdDoor_006b9130` | 3 | 1 |
| `+0xc58` | `s_mAICmdPoint_006b9124` | 3 | 1 |
| `+0xc80` | `s_mAICmdTeam_006b9118` | 3 | 1 |
| `+0xc94` | `s_mShadow_006b9110` | 1 | 1 |
| `+0xcb0` | `s_mFlashbangLevel_006b9100` | 2 | 0 |
| `+0xcc8` | `s_mCSGasLevel_006b90f4` | 2 | 0 |
| `+0xce0` | `s_mSpeedMult_006b8f24` | 2 | 1 |
| `+0xcf8` | `s_mImmuneToCSGas_006b90e4` | 2 | 1 |
| `+0xd0c` | `s_mAIStress_006b90d8` | 1 | 1 |
| `+0xd20` | `s_mAIMarksmanship_006b90c8` | 1 | 1 |
| `+0xd34` | `s_mAIAggression_006b90b8` | 1 | 1 |
| `+0xd48` | `s_mAIExperience_006b90a8` | 1 | 1 |
| `+0xd5c` | `s_mAIFriendly_006b909c` | 2 | 1 |
| `+0xd70` | `s_mAILeadership_006b908c` | 1 | 1 |
| `+0xd84` | `s_mTutorialMsg_006b907c` | 2 | 0 |
| `+0xd9c` | `s_mHideLocation_006b906c` | 1 | 1 |
| `+0xdb4` | `s_mAimType_006b9060` | 2 | 1 |
| `+0xdc8` | `s_mLastThreatTime_006b9018` | 1 | 1 |
| `+0xde0` | `s_mState_006b9058` | 2 | 1 |
| `+0xdf4` | `s_mComplianceLevel_006b9044` | 2 | 0 |
| `+0xe08` | `s_mComplianceTime_006b9034` | 1 | 1 |
| `+0xe20` | `s_mStartMode_006b9028` | 1 | 1 |
| `+0xe34` | `s_mAttacker_006b8ffc` | 2 | 0 |
| `+0xe4c` | `s_mDownedDir_006b8ff0` | 1 | 0 |
| `+0xe60` | `s_mDownedFidgetTime_006b8fdc` | 1 | 0 |
| `+0xe78` | `s_mAutoCrouchCheckTime_006b8fc4` | 1 | 0 |
| `+0xe90` | `s_mWoundedTime_006b8fa0` | 2 | 1 |
| `+0xea8` | `s_mMarkedToEvac_006b8f90` | 2 | 1 |
| `+0xebc` | `s_mMarkedNeutralized_006b8f7c` | 2 | 1 |
| `+0xed0` | `s_mMarkedDown_006b8f70` | 2 | 1 |
| `+0xee4` | `s_mPlayersVisible_006b8f60` | 2 | 0 |
| `+0xef8` | `s_mCanShootTime_006b9008` | 1 | 1 |
| `+0xf10` | `s_mSecured_006b8f54` | 1 | 0 |
| `+0xf24` | `s_mCamoName_006b8f48` | 2 | 1 |
| `+0xf3c` | `s_mArmorClass_006b8f3c` | 2 | 1 |
| `+0xf5c` | `s_mAutoCrouchFlags_006b8fb0` | 1 | 0 |
| `+0xf70` | `s_mKillMeNow_006b8f30` | 3 | 1 |
| `+0xf88` | `s_mModem_006b8f1c` | 3 | 1 |

## Shared state and event setter (`0x5e2d50`)

`0x5e2d50` is a thiscall event/state transition helper, reached from 21 direct call sites including `SWAT_FN_SWITCH_4BA210`, `SWAT_FN_ELEMENT_UPDATE_4BB8A0`, `SWAT_FN_ELEMENT_CMD_4BD310`, `SWAT_FN_ELEMENT_DECIDE_4BE170`, and `SWAT_FN_ELEMENT_TICK_4BEA30`. It looks up the event through `PTR_DAT_00694d6c` (`FUN_0046ccb0`); an invalid lookup reports `'%s' is not a valid event` (string at `0x6b978c`) using the object pointer at `this+0xfd8`, then dispatches through `FUN_005eaf00`. It changes the byte at `this+0xdc4`; related control/gate fields are read at `this+0xa68`, `this+0xdb8`, `this+0xb30`, and `this+0xefc`. These offsets are not named entries in the reflected `Char` descriptor table.

When the requested state byte is `1`, it writes a float timer at `this+0xf08`. The baseline is `DAT_006b044c` (`0x3c23d70a`, 0.01f). If the byte at `this+0xb30` is `3`, the timer becomes `DAT_006b044c + DAT_00740318 * duration_argument`; otherwise it remains the baseline. A call site at `0x4ba341` passes event/state `0` and float `1.0`, demonstrating the two stack arguments.

`0x5dca00` is the writer of shared global `DAT_00740318`: it selects the `SuspectFireDelay_Easy`, `SuspectFireDelay_Med`, or `SuspectFireDelay_Hard` key based on the difficulty result from `FUN_0042e130`, with defaults 2.0, 1.0, and 0.5 respectively, then reads the setting through `FUN_0042d900`. The event setter at `0x5e2d50` is its consumer. The class metadata caches are `DAT_006c1670` (actor) and `DAT_006c1664` (Char); field descriptor arrays are at `0x740510` and `0x73fd30`.

## Direct call relationships

- `0x5dca00 -> 0x5ece40`; also initializes member groups through `0x619da0`, `0x628a80`, and `0x622450`, registers its reflected fields through `0x41b390` 91 times, initializes the class metadata through `0x41b0f0`, and registers its atexit callback through `0x62a776`.
- `0x5ece40` calls `0x434140` at entry, registers 36 reflected fields through `0x41b390`, initializes the actor class metadata through `0x41b0f0`, performs three allocations through `0x555a50`, and registers an atexit callback through `0x62a776`.
- `0x5e2d50` calls `0x46ccb0` (event lookup), `0x403300` (invalid-event report), `0x5eaf00` (event dispatch), and `0x471250` (helper guarded by the two nonzero fields). It is not called by either constructor.
