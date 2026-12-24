# Functions the Game Gives Its Scripts

All 1134 functions registered by the Windows GOG game. Arguments in `[]` are optional. Types come from the checks in the game's code: `value` means the type wasn't clear, and `(...)` means no argument check was found. Results list what a function can return. Being listed doesn't mean it has been tried: [Game Internals](../game-internals.md) lists the ones multiplayer relies on.

Built by `python scripts/game_files.py reference` from an installed game. Names only, no game content.

```text
ActivateBunkControlHandler(...)
ActivateFigmentControlHandler()
ActivateLevitation([number])
ActivateMainMenuControlHandler(...)
ActivateSlideshowControlHandler(string, number, string)
Add2DLine(number, number, number, number, number, number, number, number, [number], [number]) -> number
AddCompletedGoalDisplay(string, [string])
AddCreditsTextToMesh(string, string, [entity], [number], [number], [number], [number], [number], [number], [number], [number]) -> number
AddEndingCredits(string, string)
AddExtraRazIdle(string, [number], [number])
AddFontTexturedMesh(entity, string, [number], [number], [number], [number], [number], [number], [number])
AddFrozen(string, [string])
AddLevelsToPolishedMenu(number, string, string)
AddLineCollision(number, number, number, number, number, number)
AddMapLabel(value, [number], [number], [number], [number], [number])
AddNewGoalDisplay(string)
AddPolishedMenuTitle(string) -> number
AddQuickMenuItem(string, string)
AddSprite(texture, number, number, [number], [number], [number], [number]) -> handle
AddSpriteHandle(texture, number, number, [number], [number], [number], [number], [number], [number], [number], [number], [number], [number], [number]) -> handle
AddTutorialBox(string, [texture], [string], [string], [entity]) -> handle
AdjustColor3(handle, number, number, number, number)
AdjustPlayerMood(number)
AdjustPos3(handle, number, number, number)
AdjustPsiBlastAmmo(number)
AdjustScale3(handle, number, number, number)
AdjustSplinePath(handle, number, value)
AdjustTextLine(handle, [number], [value], [value], [number], [number], [value], [number], [value], [number], [number], [string])
AlignY(number, number, number, number) -> number
AlternateChaseCameraSettings()
AnalyzeSounds(...)
AnimateOnSpline(entity, entity)
AnimManager_PurgeCache([number])
AnimManager_SetCacheSize(number)
AnimManager_SqueezeCache([number])
APIDontRunPlayerControls(number, [number])
APISetState(entity, [value])
ApplyOrientation(number, number, number, number, number, number) -> number
ApplyRelativeVelocity(entity, number, number, number)
ApplyVelocity(entity, number, number, number)
AssignCameraToChannel(value, value)
AttachCameraToEntity(entity, [number], [number], [number], [number], [number], [number], [number])
AttachDecal(texture, number, number, number, number, number, number, number, number, number, [number], [number], [number], [number], [number], [number], ...) -> handle | number
AttachEntityToEntity(entity, entity, [number])
AttachEntityToEntityBone(entity, entity, string, [number])
AttachInventoryEntityToPlayer(entity, [string], [entity])
AttachKnapsackToPlayer([entity])
AttachToSpline(entity, entity, number, number)
AttractModePlaybackInput(string)
AttractModePlaybackInputUseSaveGame(string)
AttractModeRecordInput(string)
AttractModeRecordInputUseSaveGame(string)
Autosave()
AxisAngleToEuler(number, number, number, number) -> number
BeginVisibilityQuery(number, entity)
BitAnd(number, number) -> number
BitFetch(number, number, number) -> handle
BitLsh(number, number) -> number
BitNot(number) -> number
BitOr(number, number) -> number
BitRsh(number, number) -> number
BitStore(number, number, number, number) -> handle
BitXor(number, number) -> number
BreakZLock(...)
BubbleGetAverageSpeed_ForSpikyBall(entity) -> number
BubbleSelectOnRelease(number)
BubbleSetSquish(number)
BubbleSetTrailEntity(entity, entity)
BubbleSetTrailTexture(entity, texture)
BubbleUseLeftStick(number)
BunkhouseUIAnimComplete([number])
BunkhouseUIGetBunkDisplayName(number) -> string
BunkhouseUIPauseControls([number])
BunkhouseUIShowKeyboardUI([number])
CalculateRightVector(number, number, number) -> number
CameraStartShakeDriven(value)
CameraStartShakePeriodic(value, value, value, value, value, value, value)
CameraStartShakeRandom(value, value, value, value, value, value)
CameraStopShake()
CanHandleMessage(entity, string) -> number
CaptureEnvironmentMap([number], [number])
CaptureScreenShot([number], [number])
CheckForCollision(number, number, number, number, number, number, [number], [number], [entity], [number]) -> number | x, y, z | table | nil
ClearAllQuickMenuItems(value)
ClearCameraPath(...)
ClearCollectedItemText()
ClearExtraRazIdles()
ClearRazTable()
CloseTKClaw(entity)
CollectiblePickedUp(entity)
CollectibleToJournalDisplay(texture, string, number, number, number, number)
ConnectNavLinks(entity, string, entity, string, [number])
ControlsArePaused(...) -> number
CoolDownPower(number, number)
CopyStaticPose(entity, entity, [number])
CreateAbsolutePath(entity, number, number, value) -> number | handle
CreateCameraPath(value, number, number, number, [number]) -> nil | handle
CreateChasePath(entity, entity, value, value, value, value, value, value) -> number | handle
CreateChildDomain(string, string)
CreateCylindricalParticleAffector(value, value, value, value, value, value) -> table | nil
CreateCylindricalParticleDeflector(string, number, number) -> table | nil
CreateGravitySpline(number, number, number, number, number, number, number, number, [number], [number], [number]) -> handle
CreateLineParticleEmitter(string, number, [number]) -> handle
CreateLocatorPath(entity, number, number, value) -> number | handle
CreateMeshEmitter(string, string, number, [number]) -> handle
CreateNamedTimer(entity, number, string, number, [number])
CreateNewCamera([number]) -> handle | number
CreateObject(string) -> table | string | nil
CreateParticleEmitter(string, number, [number]) -> handle
CreateProceduralTexture(number, number, [string]) -> handle
CreateRelativePath(entity, number, number, value) -> number | handle
CreateSphericalParticleAffector(value, value, value, value, value) -> table | nil
CreateSphericalParticleDeflector(value, value, value, value, value) -> table | nil
CreateSplinePath(number, value, [number]) -> handle | string
CreateTightropeCollision(entity, number, number, number, number, number, number, number, [value])
CreateTKClaw(string, number, number, number) -> table | nil
CrossProduct(number, number, number, number, number, number, [number]) -> number
CubeGravityForAll(number, number, number, number, number)
CustomAutosave(string)
Cutscene_DisableBackpackBounce(number)
DaveCo(number, string, entity, [number], [number]) -> number
DbgMenuAppend(string, string, [string])
DbgMenuReset(string, string, [string])
DBGMenuSelect(string)
DBGMenuSetCheck(string, number)
dcs([number])
DeactivateBunkControlHandler(...)
DeactivateMainMenuControlHandler(...)
DeactivateSlideshowControlHandler(...)
Debug_GetEntityName(entity) -> string
Debug_GetEntityType(entity) -> string
Debug_SetProductionLoading(number) -> number
DebugBossCamera(number)
DebugClearGlobals(value) -> number
DebugCurrentCamera([number])
DebugCycleCollisionDisplay(...)
DebugCycleHighlightedSurface([number])
DebugCycleHighlightedSurface2(...)
DebugDumpBaseClassHash(...)
DebugDumpBlendshape(entity)
DebugDumpBlendShapes()
DebugDumpCollisionMem(...)
DebugDumpDomainEntities([string], [number])
DebugDumpLSODupes(...)
DebugDumpMemory()
DebugDumpNonGarbage(...)
DebugDumpParticles([number], [number])
DebugDumpSounds([number])
DebugGetSharedBase(string) -> table
DebugGetTableSize(value) -> number
DebugHookVars(number, string, [number]) -> number
DebugIs3dFlyCamera() -> number
DebugLookAt(number)
DebugPrint(...)
DebugPrint2(string, entity)
DebugReloadClassConstructor(string) -> string
DebugResetRaz()
DebugSetAnimCacheSize(number)
DebugSetGameSpeed(number)
DebugToggleInGameMenu(...)
DebugTogglePrimaryTarget([number])
DeleteCameraPath(handle)
DeletePrintMessages(...)
DeregisterNavObstacle(entity)
DestroyPath(handle)
DetachChildEntity(entity, entity)
DetachEntityFromParent(entity, [entity])
DetachFromSpline(entity)
DetonatePsiBlast(entity, number, number, number)
DialogChoiceAddOatmealTextures(value) -> nil | string
DialogChoiceBubble(value, number, [number], [number]) -> nil | string | number
DialogChoiceSetLineColor(number, number, number, number)
DisableAllDeltaTransAnims(entity)
DisablePower(number)
DisconnectNavLink(entity, string, [entity], [string])
DisplayReflectionTexture([number]) -> number
DisplayText(string, number, number, [number], [number], [number], [number], [number], [number], [number], [number], [number], [number], [number], [number], [number], ...) -> handle
DisplayText3(string, number, number, number, [number], [number], [number], [number], [number], [number], [number], [number], [number], [number], [number], [number], ...) -> handle
DoesAnyGameProfileExist() -> number
DoesContinueExist() -> number
DoFile(string, [number])
DoFileDirectory(string, [number])
DomainExists(string) -> number
DomainSleep(string, number)
DoNothing(...)
DotProduct(number, number, number, number, number, number, [number]) -> number
Draw2DLine(number, number, number, number, number, number, number, [number], [number])
DrawCircle(number, number, number, number, number, number, number, value, value, value, value, number)
DrawCylinder(number, number, number, number, number, number, number, number, number, value, value, value, value, number)
DrawLine(number, number, number, number, number, number, [value], [value], [value], [value], [number])
DrawMainMenuText(number)
DrawSphere(number, number, number, number, [value], [value], [value], [value])
DrawStringWorldSpace(number, number, number, string, [number], [number], [number])
DrawText(number, number, number, string, [number])
DumpDoFileArray([number])
DumpEntityInfo(...)
DumpLightInfo(...)
DumpMeshLookAtParams(entity)
DumpMeshManagerInfo(entity)
DumpNavMeshInfo(...)
DumpSkeletonInfo(entity)
DumpTextureInfo([number])
DumpTriggerOBBs(...)
EnableAuras(number)
EnableLooking(entity, number)
EnablePlayerJumping(number)
EnablePower(number, [number])
EnableRumble(number)
EnableTKClawRendering(entity, number)
EnableWater(number)
EndGlobalTimer(...)
EndLineCollision(entity, number)
EnterClairvoyanceCloud([number], [number], [number], [number])
EntityHasSkeleton(entity) -> number
EntityIsPE(entity) -> number
EntityVisibleFromCamera(entity) -> number
EulerToAxisAngle(number, number, number) -> number
EulerToVector(number, number, number) -> number
EvaluateCurve(number, number, number, number, number, number, number, number, number, number, number, number, number) -> number
ExitClairvoyanceCloud()
ExitDialogChoiceBubble(...)
ExitJournal()
ExitKeypad()
FadeGetCurrentState(...) -> number | string
FadeToColor(...)
FindLight(entity, string) -> handle
FindNearestEntity(entity, number, [string], [entity]) -> table | string
FindPathToEntity(entity, entity, [number], [number], [number]) -> x, y, z | number
FindPathToPosition(entity, number, number, number, [number], [number], [number], [number], [number], [number]) -> x, y, z | number
FindScriptObject(string, [number]) -> string | nil | table
FindTrajectory(number, number, number, number, number, number, number, [number], [number], [number], [number]) -> number
FirePsiBlast([entity], [value], [number])
FirestartingDetonated(...)
FirestartingIgnited(...)
FirestartingPunchBalloon(...)
FirestartingSlamGround(...)
FMI(number)
FollowOnSpline(entity, entity, number)
ForceRazJump(string)
foreach_entity(value, [number], [value], [number]) -> entity
foreach_entity_unsafe(value) -> entity
foreach_lso(value, [number], [value])
ForEachEntityInRadius(number, number, number, number, value) -> entity
FormationOnSpline(entity, entity, number, number, number, number)
FragDebug_CanSee(number)
FragDebug_Reset(...)
FreezeCoyoteProjections(number)
FreezeManager_SetInstaThaw(...)
FreezePVS([number])
FXVolume(number)
GameLog(value, [value], [value], [value], [value])
GamePrint(...)
Get2DCoordsFromPos(entity, [number]) -> number
GetAbsOrientation(entity) -> number
GetAbsPosition(entity) -> number
GetActionState(entity) -> string
GetAngleBetween(number, number, number, number, number, number, [number], [number], [number]) -> number
GetAnimatedTextureFrame(texture, [entity]) -> number
GetAnimatedTextureFramerate(texture, [entity]) -> number
GetAnimatedTexturePlayMode(texture, [entity]) -> number
GetAnimCompletion(entity, [number], [string], [number]) -> nil | number
GetAnimVelocity(entity) -> number
GetAxisAngleBetween(number, number, number, number, number, number, [number], [number], [number]) -> number
GetBaseClass(string) -> nil | table
GetBillboard(...) -> number
GetBlendAnimCompletion(entity, string) -> number
GetBoneID(entity, string) -> number
GetBoneWorldPosition(entity, string, [number]) -> number
GetBoundingBox(entity) -> number
GetCamera(...) -> number
GetCameraDefaultFOV(...) -> number
GetCameraFieldOfView(...) -> number
GetCameraOrientation(...) -> number
GetCameraPosition(...) -> number
GetCameraPrimaryTarget(...) -> table | nil
GetCameraRightVector(...) -> number
GetCameraSecondaryTarget(...) -> table | nil
GetCameraShakeEnable() -> number
GetCameraTargetHeight(...) -> number
GetCameraTertiaryTarget(...) -> table | nil
GetCameraViewVector(...) -> number
GetChaseCameraAltitude(...) -> number
GetChaseCameraAzimuth(...) -> number
GetChaseCameraIdealOrientation(...) -> number
GetChaseCameraIdealPosition(...) -> number
GetChaseCameraRadius(...) -> number
GetCollectedFigmentCount() -> number
GetCollisionMaterialNumber(entity) -> number
GetControlHandler() -> number
GetCueLength(sound)
GetCurrentAnimName(entity) -> string
GetCurrentCamera(...) -> number
GetCurrentLevelName() -> string
GetCurrentProfileName() -> string
GetDartInvisibility(...) -> number
GetDeadZone() -> number
GetDirectoryListing(string) -> string
GetDistance(number, number, number, number, number, number) -> number
GetEntityAlpha(entity) -> number
GetEntityAnimSpeedScale(entity) -> number
GetEntityCollideSpheres(entity) -> number | x, y, z
GetEntityCollideType(entity) -> number
GetEntityDomain(entity) -> string
GetEntityFeelCenter(entity) -> number
GetEntityFeelExtent(entity) -> number
GetEntityFlag(entity, number) -> number
GetEntityForwardVector(entity) -> number
GetEntityGravityDir(entity) -> number
GetEntityGround(entity) -> entity
GetEntityInvisibility(...) -> number
GetEntityLookCenter(entity) -> number
GetEntityLookOffsetPos(entity) -> number
GetEntityLookOffsetPos_Local(entity) -> number
GetEntityOrientationVector(entity, number, number, number) -> number
GetEntityTexCoordVel(entity) -> number
GetEntityTouching(entity) -> entity
GetEntityUp(entity) -> number
GetFadeCompletion(...) -> number
GetFrame60ths([number]) -> number
GetFrameCount(...) -> number
GetFrameSecs(...) -> number
GetFreezeThawDists(...) -> number
GetGameTimePlayedSecs() -> number
GetGameTimeSecs(...) -> number
GetGroundMaterial(entity) -> number
GetHeadForwardVector(entity) -> number
GetJointID(...)
GetJointWorldPos(...)
GetKnapsackConstant(number) -> number
GetLanguage() -> number
GetLastSkelAnimLenSecs(entity) -> number
GetLightBrightness(handle) -> number
GetLightColor(handle) -> number
GetLightPosition(handle) -> number
GetLocalizedText(string) -> string
GetLocalTime(...) -> number
GetLookTarget(entity) -> table | nil | number
GetLuaMem(...) -> number
GetMappedPower(number) -> number
GetMeshEmitterMeshEntity(entity) -> table
GetMeshIsBackwards(entity) -> number
GetOrientation(entity) -> number
GetParentEntity(entity) -> entity
GetPathInfo(entity, [number]) -> number
GetPeriodicGameTimeSecs(number) -> number
GetPhysicsConstant(number) -> number
GetPhysicsFlag(entity, number) -> number
GetPhysicsState(entity, number) -> number
GetPlayerActionItem() -> entity
GetPlayerControlCameraRelativeVector(entity) -> number
GetPlayerDist(...) -> number
GetPlayerInvisibility(...) -> number
GetPlayerLSO(...) -> table
GetPlayerMaxMood() -> number
GetPlayerMood(...) -> number
GetPlayerPosition(...) -> number
GetPlayerPsiBlastCharge(...) -> number
GetPosition(...)
GetPsiBlastAmmo() -> number
GetPsiBlastCharge(...) -> number
GetPushParams(entity) -> number
GetRelOrientation(entity) -> number
GetRelPosition(entity) -> number
GetRootJointName(entity) -> string
GetSaveString() -> string
GetScale(entity) -> number
GetSimulationCullDistance(entity) -> number
GetSkeletonScale(entity, [number]) -> number
GetSoundName(sound) -> string
GetStringDims(number, string, [number], [number], [number], [number]) -> number
GetTextureDimensions(handle) -> number
GetThoughtBubbleState(...) -> number
GetTimerSecs(entity, number, [string]) -> number
GetTKClawApparentDestination() -> x, y, z
GetTKClawTarget() -> entity
GetTotalVelocity(entity) -> number
GetTriggerSurfaceDistance(entity) -> number
GetTriggerSurfaceNormal(entity, [number]) -> x, y, z
GetTriggerSurfaceNumber(entity) -> number
GetTriggerVolumeBounds(string, value, [entity]) -> x, y, z
GetTriggerVolumeOrientation(...) -> x, y, z
GetVelocity(entity) -> number
GetViewPortDimensions() -> number
GetVisibilityQueryResult(number) -> number
GetWallMaterial() -> number
GetXboxMem(...) -> number
Halt(...)
HardBreak(string)
HasCollideGeometry(entity) -> number
HasEntity(entity) -> number
HideFordCheering(number)
HideHUD(number, [number])
HideMainMenuText(number)
HLP(number, number)
HUDRankup(number, number, number)
IDsAreEqual(handle, handle) -> number
IgnoreCollideLayer(entity, number, number)
InitEndingCredits()
InitKeypad(string, [entity], [number])
InitMap(string)
InitPlayerMood(number, [number])
InitPosition(entity, number, number, number)
InterruptPowers([number])
InvertOrientation(number, number, number) -> number
InvisibilityHopThroughLasso(...)
IS(number, [number], [number], [number])
IsCameraPathRunning(...) -> number
IsCompletedGoalDisplayDone() -> number
IsDead(entity) -> number
IsDomainSleeping(string) -> number
IsEndCreditsDone() -> number
IsEntityMeshAnimDone(entity, [value]) -> number
IsEntityOnPath(entity, [number]) -> number
IsEntityPlayingCategory(entity, number) -> number
IsEntitySleeping(entity) -> number
IsExitFromJournal() -> number
IsLSOShowingDialog(entity) -> number
IsMainMenuStartPressed() -> number
IsMeshAnimDone(string) -> number
IsNewGoalDisplayDone() -> number
IsOXMBuild() -> number
IsPathToEntitySolid(entity, entity, [number], [number], [number]) -> number | x, y, z
IsPathToPositionSolid(entity, number, number, number, [number], [number], [number]) -> number | x, y, z
IsPCBuild() -> number
IsPlaybackDone([string]) -> number
IsPlaybackMode([string]) -> number
IsPlayingAnim(entity, [string]) -> number
IsPositionOnPath(number, number, number, [number], [number], [number]) -> number
IsPowerEnabled(number) -> number
IsPrintMessageDone(...) -> number
IsRankupCheerDone() -> number
IsRazZLocked(...) -> number
IsRecordMode([string]) -> number
IsRunningAtDF() -> number
IsSaylineDone(...) -> number
IsSimulationCulled(entity) -> number
IsSkelAnimDone(entity) -> number
IsSoundPlaying(sound) -> number
IsSubtitlesEnabled() -> number
IsSurfaceFlagSet(entity, number) -> number
JournalAddEmoBagItem(string, string, [string])
JournalAddGameMenuItem(string, string)
JournalAddGoal(string, [string], [string], [number], [number]) -> string
JournalAddMovie(string)
JournalAddScrapbookItem(string, string, [string])
JournalCompletedGoal(string)
JournalRemoveAllGoals()
JournalRemoveGameMenuItem()
KeypadAddNumber(number)
KillAllTimers(entity)
KillScript(entity)
KillTimer(entity, number, [number], [string])
LA(number, number, number)
LAmoeba(number)
LaunchEntity(entity, number, number, number, number, number, number, number, [number], [number])
LaunchPsiBlast(entity, number, number, number, number, number, number, number, [number], [number]) -> number
LevelFilter([value])
Levitate(entity, number, number)
Levitation_InhibitJump(number)
LF(number, number, number)
LinkCheckOnly(number, number, number) -> number
ListDomains([string])
ListNavObstacles(entity)
LoadAnim(entity, string, [number], [number], [number], [number]) -> number
LoadBlendAnim(entity, string, number, [number], [number]) -> number
LoadCameraPath(string, [number], [entity]) -> nil | handle
LoadMesh(entity, string, [number]) -> nil | number
LoadNewLevel(string)
LoadNewPlayerMesh(string, [number])
LoadPriorityAnim(entity, string, number, [number], [number], [number]) -> number
LoadSound(string) -> handle
LoadSoundData(string, [number], [number])
LoadTexture(string, [number]) -> handle
LoadWorldMesh(string, [string]) -> handle
LocatorPath(...)
LockMeshEntityLODLevel(entity, number)
LookAtEntity(entity, entity)
LP(number)
LPEDeactivateSoftEmitter(entity)
LPEDrawWaveyCircle(entity, number, number, number, number, number, number, number, value, value, value, value)
LPEDrawWaveyCurve(entity, value, [value], [value], [value], [value], [value], [value], [value], [value], [value], [value], [value], [value], [value], [value], ...)
LPEDrawWaveyEllipse(entity, number, number, number, number, number, number, number, number, value, value, value, value)
LPEDrawWaveyHelix(entity, number, number, number, number, number, number, number, number, number, number, value, value, value, value)
LPEDrawWaveyLine(entity, number, number, number, number, number, number, number, value, value, value, value, number)
LPEDrawWaveySkeleton(entity, entity, [value], [value], [value], [value], [number], [string])
LPESetAmplitude(entity, number)
LPESetDensity(entity, number)
LPESetFrequency(entity, number)
LPESetJointFlare(entity, string, [number])
LPESetJointNoDraw(entity, string, [number])
LPESetJointNoDrawChildren(entity, string, [number])
LPESetJointNoDrawSkip(entity, string, [number])
LPESetPeriod(entity, number, number)
LPESetSoftPeriod(...)
LR(number)
MainMenuProcessSelection(number)
MakeDialogFile(string, string) -> number
MakeEventFile(string, string) -> number
MakeSharedTableWritable(value)
MapPowerToButton(number, number) -> number
MathRotateY(number, number, number) -> number
MI_DisableFallOffBall(number)
MM_DisableOOWKludge(number)
MMGravityEntity_DoWork(entity)
MMGravityEntity_Register(entity, entity)
MMGravityEntity_Unregister(entity, entity)
MoveCameraToIdeal(...)
MoverAddForceAffector(entity) -> number
MoverAddSpring(entity, number, number, [number], [number], [number], [number], [number], [number]) -> number
MoverAddTorqueSpring(entity, number, number, [number], [number], [number]) -> number
MoverAddWaterSpring(entity, number, number, number, number, number, number, number) -> number
MoverCalculateMassDistribution(entity, number)
MoverReset(entity)
MoverSetDebug(entity, number)
MoverSetMass(entity, number)
MoverSetSpringWorldPos(entity, number, number, number, number)
MoverSetTorqueSpringRestOrientation(entity, number, number, number, number)
MoveTKClawTowardPosition(entity, number, number, number, [number]) -> number
MoveToPosition(entity, number, number, number, [number], [number])
MovieCaptureMode(number, [number])
MultiCheckCollision(number, number, number, number, number, number, value, [number], [number], [entity], [number], [value]) -> number | entity
MusicVolume(number)
NativeEulerToQuat(number, number, number)
NativeMulQuatQuat(number, number, number, number, number, number, number, number)
NativeMulQuatVec(number, number, number, number, number, number, number) -> number
NativeQuatFromAxisAngle(number, number, number, number)
NativeQuatFromVectorPair(number, number, number, number, number, number)
NativeQuatSlerp(number, number, number, number, number, number, number, number, number)
NativeQuatToEuler(number, number, number, number) -> number
newpb(number)
NormalizeVector(number, number, number) -> number
NotifyItemRemovedFromInventory(string)
NudgeTowardPosition(entity, number, number, number, number, [number])
OpenThoughtBubble(...) -> number
OpenTKClaw(entity)
PalettizeLightmaps()
PASetActive(entity, number)
PASetDimensions(entity, number, number)
PASetFlag(entity, value, [number])
PASetForces(entity, number, number, number)
PASetInverse(entity, number)
PASetTurbulence(entity, number, number, number)
PASetType(entity, value)
PassItemToPsack(string, [number])
PauseMenuControlHandler(number)
PausePlayerControls(number, [number])
PauseScript(entity, number)
PEAddAffector(entity, entity) -> number
PEAgeParticles(entity, number)
PEAttachChild(entity, entity)
PEDestroyEmitter(entity)
PEDetachChild(entity)
PEGetActive(entity) -> number
PEGetAlwaysDraw(entity) -> number
PEGetApplyGravity(entity) -> number
PEGetCollideWithGround(entity) -> number
PEGetConeAngle(entity) -> number
PEGetDepthSort(entity) -> number
PEGetDepthTexture(entity) -> string
PEGetDistortion(entity) -> number
PEGetEndColor(entity) -> number
PEGetGlare(entity) -> number
PEGetGroundStopRotation(entity) -> number
PEGetLit(entity) -> number
PEGetMaterialColor(entity) -> number
PEGetMaxParticles(entity) -> number
PEGetMaxStartOffset(entity) -> number
PEGetNoSpread(entity) -> number
PEGetNoZBuffer(entity) -> number
PEGetNumActiveParticles(entity) -> number
PEGetOriented(entity) -> number
PEGetParticleBlendMode(entity) -> number
PEGetParticleForce(entity) -> number
PEGetParticleLifetime(entity) -> number
PEGetParticleRotation(entity) -> number
PEGetParticleSize(entity) -> number
PEGetParticleSpeed(entity) -> number
PEGetParticlesPerSec(entity) -> number
PEGetPointSprite(entity) -> number
PEGetPostOnly(entity) -> number
PEGetRelative(entity) -> number
PEGetRelGravForce(entity) -> number
PEGetScale(entity) -> number
PEGetStartColor(entity) -> number
PEGetTexAnimInfo(entity) -> number
PEGetTexture(entity) -> string
PEGetZSprite(entity) -> number
PEInjectParticles(entity, number)
PEReset(entity, [number])
PESetActive(entity, number)
PESetActiveStage(entity, number)
PESetAffector(entity, entity, number)
PESetAlwaysDraw(entity, number)
PESetApplyGravity(entity, number)
PESetCollideWithGround(entity, number, [number])
PESetConeAngle(entity, number, number)
PESetDepthSort(entity, number)
PESetDepthTexture(entity, string)
PESetDistortion(entity, number)
PESetDistribution(entity, value, value, [entity], [value], [value], [value], [value], [value], [value], [value], [value], [value], [value], [value], [value], ...)
PESetDistributionFlag(entity, number, [number])
PESetEndAlpha(entity, number)
PESetEndColor(entity, value, value, value, value)
PESetGlare(entity, number, [number])
PESetGroundStopRotation(entity, number)
PESetLit(entity, number)
PESetMaterialColor(entity, value, value, value, value)
PESetMaxParticles(entity, number)
PESetMaxParticlesPerSec(entity, number)
PESetMaxStartOffset(entity, number)
PESetMeshName(entity, string)
PESetNoSpread(entity, number)
PESetNoZBuffer(entity, number)
PESetNumStages(entity, number)
PESetOriented(entity, number, [number])
PESetParticle3DRotation(entity, number, number, number, number, number, number, [number])
PESetParticleBlendMode(entity, number)
PESetParticleBounceFactor(entity, number)
PESetParticleForce(entity, number, number, number)
PESetParticleLifetime(entity, number, [number])
PESetParticleRotation(entity, number, number, [number])
PESetParticleSize(entity, number, number)
PESetParticleSpeed(entity, number, number)
PESetParticlesPerSec(entity, number, number)
PESetParticleStageSize(entity, number)
PESetParticleStartEndSize(entity, number, number)
PESetPointSprite(entity, number)
PESetPostOnly(entity, number)
PESetRelative(entity, number)
PESetRelGravForce(entity, number)
PESetScale(entity, number, [number])
PESetSortBuddy(entity, entity, [number])
PESetStageDuration(entity, number)
PESetStartAlpha(entity, number)
PESetStartColor(entity, value, value, value, value)
PESetTexAnimInfo(entity, number, number, number, number, [number])
PESetTexAnimInfo2D(entity, number, number, number, number, number)
PESetText(entity, string)
PESetTexture(entity, texture, [number])
PESetZSprite(entity, number)
PETickEmitter(entity, number)
PlaybackControllerInput([string])
PlayerControl_onSlide(number)
PlayerGetLadderLSO(entity) -> entity | number
PlayerGetSuckStatus_LLLL(entity) -> number
PlayerLockInputTransform([number])
PlayerSetLookTargetSearchDist(entity, number)
PlayPCSound(string, [number], [number])
PlaySound(entity, sound, [number], [number], [number], [number]) -> handle
PlaySoundWithBabble(string, entity, sound, [string], [number], [number], [number], [number]) -> handle | number
PlayVideo(string, [number], [number], [number]) -> number
PointIsContainedBy(number, number, number, entity) -> number
PointVisibleFromCamera(number, number, number) -> number
PrecomputeTrajectory(entity, number, number, number, number) -> entity | number | x, y, z
PreloadAnim(value, string, [number], [number])
PreloadAnimData(string, [number])
PreloadLuaClass(string)
PreloadMesh(string, [number])
PreloadSaylineHead(string)
PrintMessage(...)
PrintNote(value)
PurgeBlendAnims(...)
PurgeBlends(...)
PurgeCreditsText()
PurgeSoundData([string], [number])
Rail_ShowClosestPoints(entity, number, number, number, number) -> entity | number | x, y, z
random([number], [number]) -> number
RandomVector([number], [number]) -> number
RankupCheerNewPower(number, number, string, texture)
RankupCheerNoPower(number, number, string)
RazBlink(number, number, number)
RecordControllerInput([string], [string])
RefreshPixelShaders()
RefreshVertexShaders()
RegisterCollectible(entity) -> number
RegisterCutscene(entity)
RegisterNavLink(number, number, number, number, number, number, [number])
RegisterNavObstacle(entity, number)
RegisterScrapbookEnvelope(string, string, string)
RegisterTriggerVolume(entity, string, [number], [entity])
RelativeRazPos(entity, number)
Remove2DLine(handle)
RemoveAllDecals([entity], [texture])
RemoveAllFontTexturedMeshes()
RemoveDecal(handle, [number])
RemoveRankupCheer()
RemoveSayline([number])
RemoveSprite(handle)
RemoveText(handle)
RemoveText3(handle)
RemoveTKTarget(entity)
RenderLightTrail(texture, texture, number, number, number, number, number, value, value, value, value, value, value, [value], [value], [value], ...)
RenderReachable(entity)
RenderSpline(texture, number, number, number, value, [value], [value], [value], [value], [value]) -> string
ReportTriCache(entity)
Reset()
ResetAction(entity)
ResetCameraMode(number)
ResetIdleAnimationTimer(entity)
ResetMeshSkelPos(entity)
ResetSaylinePosition()
ResetSteamUserStats() -> nil
RestoreBaseTexture(entity, [texture])
RestoreChaseCameraSettings()
RestoreFordCheering()
ReturnToStartMenu(...)
RopeSetDamp(entity, number)
RopeSetEnd(entity, number, number, number)
RopeSetK(entity, number)
RopeSetM(entity, number)
RopeSetStart(entity, number, number, number)
RotateBraintank(entity, number, number)
RotateEntityY(entity, number, [number], [number])
RotateLike(number, number, number, number, number, number, number, number, number) -> number
RotateTowards2D(entity, number, number, number, number, [number]) -> number
RotateTowards3D(entity, number, number, number, number, [number], [number]) -> number
RotateVector(number, number, number, number, number, number) -> number
RoundToInt(value) -> number
RumbleLeft(number, number, number)
RumbleLeftBezier(number, number, number, number, number, number, number, number)
RumbleRight(number, number, number)
RumbleRightBezier(number, number, number, number, number, number, number, number)
RumbleSpeed(number, number)
RunCameraPath(handle, value, [entity])
SayLine(string)
SelectNavGroup(...)
SelectNavMesh(...)
SendMessage(entity, entity, string, value, [number])
SendMessageEx(entity, entity, string, value, string, value, [value], [value])
SendMessageToDomain(entity, string, number, string, string, [number])
Set2DAttenuation(number)
SetAbsOrientation(entity, number, number, number)
SetAbsPosition(entity, number, number, number, [number], [number])
SetActionTable(entity, string, [number])
SetActiveSkyBox(number)
SetAnimatedTextureFrame(texture, number, [entity])
SetAnimatedTextureFramerate(texture, number, [entity])
SetAnimatedTexturePlayMode(texture, number, [number], [entity])
SetAnimCompletion(entity, string, number, [number]) -> nil
SetAnimDisplayEntity(entity)
SetAnimSpeedScale(entity, number)
SetBaseTexture(entity, texture, [texture])
SetBinaryAlphaThreshhold(number)
SetCamera(number, [number]) -> number
SetCameraChannelDeeLiteTexture(number, number, [handle], [entity])
SetCameraChannelFilter(number, number)
SetCameraChannelFixedTexture(number, handle)
SetCameraChannelMaskTexture(number, handle)
SetCameraChannelMovieStatic(number, number, number, number)
SetCameraFieldOfView(number, [number], [number], [number])
SetCameraFixedTarget(number, number, number, [number])
SetCameraFloatingTarget(number, number, number)
SetCameraIR(number)
SetCameraOrientation(number, number, number)
SetCameraPosition(number, number, number)
SetCameraPrimaryTarget(entity, [number])
SetCameraRotateToTarget(number)
SetCameraSecondaryTarget(entity, [number], [number])
SetCameraShakeEnable(number)
SetCameraShakePeriodic(value)
SetCameraShakeRandom(value)
SetCameraTargetHeight(...)
SetCameraTertiaryTarget(entity)
SetCameraUpwardTracking(number, [number])
SetCamFirstPersonInvertPitch([number])
SetCamInvertPitch([number])
SetCamInvertYaw([number])
SetChaseCameraAltitude(value)
SetChaseCameraAutoRotateRange(number, number)
SetChaseCameraAzimuth(number, [entity])
SetChaseCameraDistanceAdjustParam(number)
SetChaseCameraDistanceAdjustRange(number)
SetChaseCameraFallingAltitude(number)
SetChaseCameraFixedPosition(number, number, number, [number], [number])
SetChaseCameraFixedSpherical(number, number, number, [number])
SetChaseCameraFree([number])
SetChaseCameraFreePosition([number])
SetChaseCameraHintAzimuth(number)
SetChaseCameraLadderAzimuth(number)
SetChaseCameraPaused([number])
SetChaseCameraPhysicsAltitude(value, value)
SetChaseCameraPhysicsRadius(value, value)
SetChaseCameraRadius(value)
SetChaseCameraStatic(number, number, number, number, number, number, [number])
SetChaseCameraZLock(number)
SetClairvoyanceFilter(number)
SetClairvoyanceMask(texture)
SetClairvoyanceNightvision(number)
SetClairvoyanceTarget([entity], [number], [number])
SetCollectedItemFlyTime(number)
SetCollectedItemText(string, [number])
SetCollideLayer(entity, number, number)
SetControlHandler(number, [entity]) -> number
SetCreditsText(string, string, number, [number], [number], [number], [number], [number], [number], [number], [number]) -> number
SetCurrentCamera(number)
SetDeadZone(number)
SetDetailCullingRange(number, number)
SetDialogBubbleCurSelection(number)
SetDialogBubbleFont(number)
SetDialogBubbleFontColors(number, number, number, [number], [number], [number])
SetDialogBubbleFontScale(number, number)
SetDistanceFogColor(value, value, value)
SetDistanceFogEnable(number)
SetDistanceFogRange(value, value)
SetDistortionColor(value, value, value)
SetDistortionFilter(number)
SetDistortionFullScreen(value)
SetDistortionScale(value)
SetDistortionTexture(handle)
SetDynamicLightIntensity(number)
SetEditableLightMode(number)
SetEntityAlpha(entity, number, [number])
SetEntityAmbientLight(entity, number, number, number)
SetEntityAnimationMovementScale(entity, number)
SetEntityAnimSpeedScale(entity, number)
SetEntityAura(entity, value, value, value, value, [number], [number], [number], [number], [number])
SetEntityAuraColor(entity, value, value, value, value)
SetEntityCameraAlphaRadius(entity, number)
SetEntityCollideCylinder(entity, number, number)
SetEntityCollideGeometry(entity)
SetEntityCollideIgnoreEntity(entity, entity, number)
SetEntityCollideSphere(entity, number, [number], [number], [number], [number])
SetEntityColor(entity, number, number, number, [number])
SetEntityDistortionColor(entity, number, number, number)
SetEntityDistortionScale(entity, number)
SetEntityDomain(entity, string)
SetEntityFlag(entity, number, number)
SetEntityGlow(entity, value, value)
SetEntityGravityDir(entity, number, number, number)
SetEntityInterestLevel(entity, number)
SetEntityInvisibility(...)
SetEntityLightRigScale(entity, number, number, number)
SetEntityLookOffsetPos(entity, number, number, number)
SetEntitySolidColor(entity, number, number, number, number)
SetEntitySolidColorIntensity(entity, number, [number])
SetEntitySortingSphere(entity, number)
SetEntitySplineRadius(entity, number)
SetEntityStepHeight(entity, number)
SetEntityTexCoordVel(entity, number, number)
SetEntityVisible(entity, number)
SetEnvironmentMap(handle)
SetFlyCamOri(number, number, number)
SetFlyCamPos(number, number, number)
SetFreezeThawDists(number, [value])
SetFresnelBumpScale(number)
SetGlareColor(number, number, number, number)
SetGroundNav(number)
SetHackAnimYaw(number)
SetHeadConstraint(entity, number, number, number)
SetHeadJoint(entity, string)
SetHeightFogColor(value, value, value)
SetHeightFogEnable(number)
SetHeightFogRange(value, value)
SetKnapsackConstant(number, number)
SetLastSkelAnimTranslateMode(entity, number)
SetLightAttenRange(handle, number, number)
SetLightBrightness(handle, number, [number])
SetLightColor(handle, number, number, number, [number])
SetLightPosition(handle, number, number, number)
SetLightRadius(handle, number)
SetLightRigBoost(number, number, number)
SetLightRigIntensity(number)
SetLightShadowEntity(handle, entity)
SetMass(entity, number)
SetMaxViewDistance(entity, number)
SetMeshIsBackwards(entity, number)
SetMeshLookAtParams(entity, number, number, number)
SetMeshMaterialProperty(entity, number, number, [texture])
SetMeshProperty(entity, number, number, [texture])
SetMeshSayLineParams(...)
SetMirrorScene(number)
SetMonitorChannel(entity, number)
SetMotionBlurEnable(number, [number])
SetMotionBlurFilter(number)
SetMotionBlurInput(number, [number], [number])
SetMotionBlurMaskTexture(handle)
SetMotionBlurOutput(number, [number], [number], [number])
SetMotionBlurScale(number)
SetMotionBlurState(number, [number])
SetNavGroup(entity, number)
SetNewAction(entity, string, [string])
SetNumGlowBlurs(number)
SetNumWaterBlurs(number)
SetOrientation(...)
SetPCDisplayOptions(number, number, [number], [number])
SetPhysics(entity, number) -> number
SetPhysicsConstant(value, number, number)
SetPhysicsFlag(entity, number, number)
SetPhysicsState(entity, number, [number])
SetPlayerConfused(number)
SetPlayerInvisibility(...)
SetPlayerIsConfused(number)
SetPlayerLookBox(number, number, [number])
SetPlayerMaxMood(number)
SetPlayerMovementScale(number)
SetPosition(entity, number, number, number, [number])
SetPrimaryAffector(entity, entity)
SetPrintMessageParams(...)
SetProximityHint([string], [number])
SetPsiBlastAmmo(number)
SetPsiBlastColor(number, value, value, value, value)
SetPsiBlastTexture(number, texture)
SetPsiLightColor(number, number, number)
SetPsychedelicAlpha(number, [number])
SetPushParams(entity, number, number)
SetQuickMenuFont(number)
SetQuickMenuTextColor(number, number, number)
SetRailCameraAltitude(number)
SetRailCameraPaths(handle, handle)
SetRailCameraRadius(number)
SetReflectionBumpScale(number)
SetReflectionScale(number)
SetRefractionBumpScale(number)
SetRefractionScale(number)
SetRelOrientation(entity, number, number, number)
SetRelPosition(entity, number, number, number, [value])
SetRenderSplineDensity(number)
SetRenderSplineTexture(handle)
SetRenderSplineThickness(number)
SetSaylinePosition(value, value)
SetScale(entity, number, number, number)
SetScriptControlHandler(entity)
SetScriptValueTest(...)
SetSecondaryAffector(entity, entity)
SetShaderLOD(number)
SetShadowBlendMode(value)
SetShadowColor(value, value, value, value)
SetShadowCullingBias(number)
SetShadowFixedDirection(number)
SetShadowFixedLightSource(handle)
SetSimulationCullDistance(entity, number)
SetSkeletonScale(entity, number, number, number, [number])
SetSkyBox(string, [number])
SetStaticLightIntensity(number)
SetSteamRichPresenceStatus(string)
SetSwitchableCollisionEnable(number, number)
SetTextPriority(handle, number)
SetThoughtBubbleSource(entity, [number])
SetTKClawSnapType(entity, string)
SetTKClawTarget(entity)
SetTKOldWay(number)
SetTKRequireHeldButton(number)
SetTKRequireTarget(number)
SetTKSource(...)
SetTrapTextureString(string)
SetTriCache(entity, number, number, number, number)
SetUIControlHandler(number, [entity])
SetupWaterTextures([texture], [texture], [texture])
SetVelocity(entity, number, number, number)
SetVideoVolume(number)
SetViewCone(entity, number)
SetViewportFarZ(value)
SetViewportNearZ(value)
SetVolumeFogColor(value, value, value, value)
SetWaterBumpTexture(texture)
SetWaterFresnelTexture(texture)
SetWaterRefractionTexture(texture)
SetWorldMeshActive(handle, number, [number])
ShootEntityAtTarget(entity, number, number, number, number, number, number, number)
ShowAllCommands()
ShowDebugInfo(number)
ShowDemoEndScreen(number)
ShowHealth(...)
ShowHUDCollectible(number, number)
ShowJournal(number)
ShowMainMenuText(number)
ShowMap()
ShowQuickPickMenu([number])
ShowRecPlayInfo(number)
ShowScavengerHuntSheet(number)
ShowTimingInfo(number)
SlerpVectors(number, number, number, number, number, number, number) -> x, y, z
SnapEntityToGround(entity, [number])
SoundEnableDebugStreams(number)
SoundGetTriggerVariable(number) -> number
SoundIsDolbyDigital() -> number
SoundMute2D(...)
SoundMute3D(...)
SoundMuteAll(...)
SoundMuteCategory(number, [number])
SoundMuteNone(...)
SoundPauseAll(...)
SoundPauseCategory(number)
SoundPauseNonMenu(...)
SoundResumeAll(...)
SoundResumeCategory(number)
SoundResumeNonMenu(...)
SoundSetCameraRelative(number, [number])
SoundSetDistanceFactor(number)
SoundSetDucking(number)
SoundSetEcho(entity, number)
SoundSetParameterControl(sound, handle, string, number)
SoundSetRolloffFactor(number)
SoundSetTriggerVariable(number, number)
SoundStopCategory(number)
SoundUnmuteCategory(number, [number])
SoundVolumeCategory(number, number, [number])
SpawnScript(string, [string], [string], [number], [number], [number], [number], [number], [number], [number], [number], [number], [number]) -> table | string | number | nil
Spline_AddSkip(entity, number, [number])
Spline_ClearSkips(entity)
Spline_FindClosest(number, number, number) -> number
Spline_FindClosestTo(entity, number, number, number) -> number
Spline_GetRight(entity, number) -> x, y, z
Spline_ParametricToPoint(entity, number) -> x, y, z
SplineAdaptiveSubdivision(entity, number, number)
SplineBanking(entity, number)
SplineCharacter(entity, number)
SplineChase(entity, entity, number, number, number)
SplineConformJoints(entity, number)
SplineDirection(entity, number)
SplineDisplay(entity, number)
SplineDisplayAxis(entity, number)
SplineDisplayUp(entity, number)
SplineEaseInOut(entity, number, number, [number])
SplineEE(number)
SplineEnd(entity)
SplineForceMove(entity, number)
SplineFwdOnlyFlag(entity, number)
SplineGetNearestPoint(handle, number, number, number) -> number
SplineGetNumWaypoints(handle) -> number
SplineInfo(entity) -> number
SplineLoopMode(entity, number)
SplineOrientationFlag(entity, number)
SplineOrigin(entity, number, number, number)
SplinePath(...)
SplinePeriodInSecs(entity, number)
SplinePositionAtWaypoint(entity, number)
SplinePositionInMeters(entity, number)
SplinePositionParametric(entity, number)
SplineRelative(entity, entity)
SplineRelativePath(...)
SplineSetListener(entity, entity)
SplineSetValues(handle, value)
SplineSpeedAbs(entity, value)
SplineSpeedRel(entity, number)
SplineUnidirectional(entity, number)
SplineUniformSubdivision(entity, number)
SplineWorldOffset(entity, number, number, number)
SpriteAdjust(handle, [number], [number], [number], [number], [number], [number], [number], [number], [number], [number], [number])
SpriteColor(handle, value, value, value, value)
SpriteFadeOnHUD(handle, number, [number])
StackTrace([number], [number])
StartEntityMeshAnim(entity, number, [number])
StartFireBlast(...)
StartGlobalTimer(...)
StartLineCollision(...)
StartMeshAnim(string, number, [number])
StopAllBlendAnims(entity, [number]) -> number
StopAllSounds(...)
StopBabbleForLine(entity, string, string)
StopBlendAnim(entity, string, [number]) -> number
StopEndingCredits()
StopEntityMeshAnim(entity, [number])
StopMeshAnim(string, [number])
StopPlaybackInput() -> number
StopRecordingInput()
StopSound(sound, [entity])
StopSoundInstance(sound, handle)
StopSoundsOnEntity(entity)
StraightNav(number)
TEGetPA(entity, number, number) -> table
TEGetPE(entity, number) -> handle
TEGetRotationOffsets(entity, number) -> x, y, z
TEGetTranslationOffsets(entity, number) -> x, y, z
TEKillPE(entity, number)
TelekinesisHideBubble(...)
TelekinesisOpenClaw(...)
TelekinesisPunchBalloon(...)
TESetPA(entity, number, number, entity)
TESetPE(entity, number, entity)
TESetRotationOffsets(entity, number, number, number, number)
TESetTranslationOffsets(entity, number, number, number, number)
TEST_RazIdleBeat(entity, number, number, number)
TestAssert(...)
TestAssertf(...)
TestAssertfWarn(...)
TestAssertWarn(...)
TestBitfields()
TestExit(...)
TestSegFault(...)
TestSphereInScene(number, number, number, [number]) -> number
TestTableArray(entity, string)
Text3DAttachToBone(handle, entity, string)
TextFadeOnHUD(handle, number)
TightropeAddVel(number, number)
TightropeGetRope(...) -> entity
TightropeSetBouncy(entity, number)
TightropeSetMass(entity, number)
TightropeSetStiffness(entity, number, number)
tkcarry(number)
tknew(...)
tkold(...)
ToggleSuperJump(...)
TraceSetEnabled(number, number)
Trampoline_ClearBouncer(entity)
Trampoline_onBeginLevel(entity)
Trampoline_onEntered(entity, entity)
Trampoline_onExited(entity, entity)
TrapezeGetSwingSpeed(entity) -> number
TrapezeReset(entity)
TrapezeSetMaxEnergyPct(entity, number)
TrapezeSetSwingSpeed(entity, number)
Trigger_ContainsEntity(value, entity) -> number
Trigger_GetListeners(value)
Trigger_RegisterListener(value, entity, [number])
Trigger_UnregisterListener(value, entity, [number])
TriggerMesh_Delete(value)
TriggerMesh_New(string, entity, [number], [number])
TriggerOBB_GetAABB(value) -> x, y, z
TriggerOBB_GetExtent(value) -> x, y, z
TriggerOBB_GetName(value) -> string
TriggerOBB_Lookup(entity, string)
TriggerOBB_SetExtent(value, number, number, number)
TriggerOBB_SetPointCheck(value, number)
TriggerSphere_Delete(value)
TriggerSphere_GetSphere(value) -> x, y, z | number
TriggerSphere_New(number, number, number, number, [entity]) -> handle
TriggerSphere_SetPosition(value, number, number, number)
TriggerSphere_SetRadius(value, number)
TriggerSphere_SetSphere(value, number, number, number, number)
UI_AddFigment(texture, number, number, number, number, number, number)
UI_AdjustCollectible(string, number, entity)
UI_SetNumCollectibles(string, number)
UnLoadPriorityAnim(entity, number, [number])
UnlockAchievement(string)
UnregisterCutscene(entity)
UnregisterTriggerVolume(entity, string, [number])
UsePath(handle, entity, number, number)
VectorToEuler(number, number, number, [number], [number], [number]) -> number
VoiceVolume(number)
WorldCoordsToScreen(number, number, number, [value]) -> number
WriteAllTexturesToPackFile(number, number)
XSayLine(string) -> handle
Yield(...)
```
