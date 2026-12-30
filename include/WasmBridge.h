/*
 * WasmBridge.h - Bidirectional JS <-> WASM bridge for Emscripten touch studio UI
 */

#ifndef LMMS_GUI_WASM_BRIDGE_H
#define LMMS_GUI_WASM_BRIDGE_H

namespace lmms::gui
{

#ifdef __EMSCRIPTEN__
void wasmBridgeNotifyState();
void wasmBridgeTogglePiano();
void wasmBridgeTriggerDriveSave();
void wasmBridgeTriggerDriveOpen();
void wasmBridgeClearActiveNotes();
#else
inline void wasmBridgeNotifyState() {}
inline void wasmBridgeTogglePiano() {}
inline void wasmBridgeTriggerDriveSave() {}
inline void wasmBridgeTriggerDriveOpen() {}
inline void wasmBridgeClearActiveNotes() {}
#endif

} // namespace lmms::gui

#endif // LMMS_GUI_WASM_BRIDGE_H
