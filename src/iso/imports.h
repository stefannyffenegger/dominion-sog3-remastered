/* Game logic: the functions we call in the engine and the other modules, through their import
 * table entries (imports_*.def). Each call site casts the entry to the type it uses, as it
 * did when it called the original's import stub. */
#ifndef DOMINION_ISO_IMPORTS_H
#define DOMINION_ISO_IMPORTS_H

extern void *imp_BFDrawTextShadow __asm__("__imp__BFDrawTextShadow");
extern void *imp_BFStringPixelWidth __asm__("__imp__BFStringPixelWidth");
extern void *imp_BF_BlastText __asm__("__imp__BF_BlastText");
extern void *imp_BF_DrawTextShadow __asm__("__imp__BF_DrawTextShadow");
extern void *imp_DPDestroyPlayer __asm__("__imp__DPDestroyPlayer");
extern void *imp_DPDestroyPlayerRemote __asm__("__imp__DPDestroyPlayerRemote");
extern void *imp_DPDestroyPlayerRemoteClient __asm__("__imp__DPDestroyPlayerRemoteClient");
extern void *imp_DPGetGameData __asm__("__imp__DPGetGameData");
extern void *imp_DPGetHostPlayer __asm__("__imp__DPGetHostPlayer");
extern void *imp_DPGetMaxBufLen __asm__("__imp__DPGetMaxBufLen");
extern void *imp_DPGetNumPlayers __asm__("__imp__DPGetNumPlayers");
extern void *imp_DPGetPlayerEvent __asm__("__imp__DPGetPlayerEvent");
extern void *imp_DPGetPlayerLatency __asm__("__imp__DPGetPlayerLatency");
extern void *imp_DPGetReceiveBytes __asm__("__imp__DPGetReceiveBytes");
extern void *imp_DPGetSendBytes __asm__("__imp__DPGetSendBytes");
extern void *imp_DPGetStartUpInfo __asm__("__imp__DPGetStartUpInfo");
extern void *imp_DPGetTransferBuf __asm__("__imp__DPGetTransferBuf");
extern void *imp_DPIsComputerPlayer __asm__("__imp__DPIsComputerPlayer"); /* (ours) */
extern void *imp_DPSendFileTo __asm__("__imp__DPSendFileTo"); /* (ours) */
extern void *imp_DPIsMPlayer __asm__("__imp__DPIsMPlayer");
extern void *imp_DPLoadReady __asm__("__imp__DPLoadReady");
extern void *imp_DPReceiveMsgDirect __asm__("__imp__DPReceiveMsgDirect");
extern void *imp_DPSendMsg __asm__("__imp__DPSendMsg");
extern void *imp_DPSetGameData __asm__("__imp__DPSetGameData");
extern void *imp_DSPauseAudio __asm__("__imp__DSPauseAudio");
extern void *imp_DebugStr __asm__("__imp__DebugStr");
extern void *imp_GetAngle __asm__("__imp__GetAngle");
extern void *imp_MemMgrSize __asm__("__imp__MemMgrSize");
extern void *imp_RtCaptureFrame __asm__("__imp__RtCaptureFrame");
extern void *imp_RtFadeOut __asm__("__imp__RtFadeOut");
extern void *imp_RtMapEditorMode __asm__("__imp__RtMapEditorMode");
extern void *imp_RtSetClickHook __asm__("__imp__RtSetClickHook");
extern void *imp_RtGetDirectDrawMode __asm__("__imp__RtGetDirectDrawMode");
extern void *imp_RtGetLibraryState __asm__("__imp__RtGetLibraryState");
extern void *imp_RtGetResType __asm__("__imp__RtGetResType");
extern void *imp_RtGetResource __asm__("__imp__RtGetResource");
extern void *imp_RtPostMsg __asm__("__imp__RtPostMsg");
extern void *imp_RtRestoreFromGDISurface __asm__("__imp__RtRestoreFromGDISurface");
extern void *imp_RtRunMsg __asm__("__imp__RtRunMsg");
extern void *imp_RtShowGDISurface __asm__("__imp__RtShowGDISurface");
extern void *imp_SpriteDibFree __asm__("__imp__SpriteDibFree");
extern void *imp_SpriteDibMerge __asm__("__imp__SpriteDibMerge");
extern void *imp_SpriteDibSet __asm__("__imp__SpriteDibSet");
extern void *imp_SpriteEmptyQueue __asm__("__imp__SpriteEmptyQueue");
extern void *imp_SpriteGetBounds __asm__("__imp__SpriteGetBounds");
extern void *imp_SpriteGetNumMsgSprites __asm__("__imp__SpriteGetNumMsgSprites");
extern void *imp_SpriteGetNumSprites __asm__("__imp__SpriteGetNumSprites");
extern void *imp_SpriteGetScrollableClipBox __asm__("__imp__SpriteGetScrollableClipBox");
extern void *imp_SpriteHide __asm__("__imp__SpriteHide");
extern void *imp_SpriteHitDetect __asm__("__imp__SpriteHitDetect");
extern void *imp_SpritePostMessage __asm__("__imp__SpritePostMessage");
extern void *imp_SpriteRegisterOverlaySprite __asm__("__imp__SpriteRegisterOverlaySprite");
extern void *imp_SpriteReplaceCellRange __asm__("__imp__SpriteReplaceCellRange");
extern void *imp_SpriteSendMessage __asm__("__imp__SpriteSendMessage");
extern void *imp_SpriteSetFlip __asm__("__imp__SpriteSetFlip");
extern void *imp_SpriteSetLevel __asm__("__imp__SpriteSetLevel");
extern void *imp_SpriteSetPaintHook __asm__("__imp__SpriteSetPaintHook");
extern void *imp_SpriteSetPosition __asm__("__imp__SpriteSetPosition");
extern void *imp_SpriteSetProcessMsgs __asm__("__imp__SpriteSetProcessMsgs");
extern void *imp_SpriteSetScrollable __asm__("__imp__SpriteSetScrollable");
extern void *imp_SpriteShow __asm__("__imp__SpriteShow");
extern void *imp_SpriteTileMerge __asm__("__imp__SpriteTileMerge");
extern void *imp_calc_crc32 __asm__("__imp__calc_crc32");
extern void *imp_rdfPlayWave __asm__("__imp__rdfPlayWave");
extern void *imp_winfree __asm__("__imp__winfree");
extern void *imp_winmalloc __asm__("__imp__winmalloc");

#endif
