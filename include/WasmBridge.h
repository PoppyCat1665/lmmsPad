/*
 * WasmBridge.h - Bidirectional JS <-> WASM bridge for Emscripten touch studio UI
 */

#ifndef LMMS_GUI_WASM_BRIDGE_H
#define LMMS_GUI_WASM_BRIDGE_H

namespace lmms::gui
{

#ifdef __EMSCRIPTEN__
void wasmBridgeSetReady(bool ready);
bool wasmBridgeIsReady();
void wasmBridgeNotifyState();
void wasmBridgeTogglePiano();
void wasmBridgeTriggerDriveSave();
void wasmBridgeTriggerDriveOpen();
void wasmBridgeClearActiveNotes();
void wasmBridgeOpenTempoPopover(int bpm);
void wasmBridgeSetTextInputActive(bool active);
#else
inline void wasmBridgeSetReady(bool) {}
inline bool wasmBridgeIsReady() { return false; }
inline void wasmBridgeNotifyState() {}
inline void wasmBridgeTogglePiano() {}
inline void wasmBridgeTriggerDriveSave() {}
inline void wasmBridgeTriggerDriveOpen() {}
inline void wasmBridgeClearActiveNotes() {}
inline void wasmBridgeOpenTempoPopover(int) {}
inline void wasmBridgeSetTextInputActive(bool) {}
#endif

} // namespace lmms::gui

#endif // LMMS_GUI_WASM_BRIDGE_H
