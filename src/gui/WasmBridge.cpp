/*
 * WasmBridge.cpp - Emscripten JS <-> C++ bridge for Touch Piano, Record+Snap,
 *                  Metronome/Count-in, and Google Drive project sync.
 */

#include "WasmBridge.h"

#ifdef __EMSCRIPTEN__

#include <emscripten.h>

#include <algorithm>
#include <array>

#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QString>

#include "Engine.h"
#include "GuiApplication.h"
#include "InstrumentTrack.h"
#include "MainWindow.h"
#include "Metronome.h"
#include "MidiClip.h"
#include "Note.h"
#include "Piano.h"
#include "PianoRoll.h"
#include "Song.h"

EM_JS(void, js_lmms_sync_state, (
	int playing,
	int recording,
	int recSnapArmed,
	int snapDiv,
	int metronome,
	int countIn,
	int countInBeat,
	int tempo,
	const char* instrName,
	const char* projName),
{
	if (window.lmmsStudio && typeof window.lmmsStudio.onNativeState === 'function')
	{
		window.lmmsStudio.onNativeState({
			playing: !!playing,
			recording: !!recording,
			recSnapArmed: !!recSnapArmed,
			snapDiv: snapDiv,
			metronome: !!metronome,
			countIn: !!countIn,
			countInBeat: countInBeat,
			tempo: tempo,
			instrumentName: instrName ? UTF8ToString(instrName) : "",
			projectName: projName ? UTF8ToString(projName) : ""
		});
	}
});

EM_JS(void, js_lmms_toggle_piano, (), {
	if (window.lmmsStudio && typeof window.lmmsStudio.togglePiano === 'function')
	{
		window.lmmsStudio.togglePiano();
	}
});

EM_JS(void, js_lmms_drive_save, (), {
	if (window.lmmsStudio && typeof window.lmmsStudio.saveToDrive === 'function')
	{
		window.lmmsStudio.saveToDrive();
	}
});

EM_JS(void, js_lmms_drive_open, (), {
	if (window.lmmsStudio && typeof window.lmmsStudio.openFromDrive === 'function')
	{
		window.lmmsStudio.openFromDrive();
	}
});

EM_JS(void, js_lmms_open_tempo_popover, (int bpm), {
	if (window.lmmsStudio && typeof window.lmmsStudio.openTempoPopover === 'function')
	{
		window.lmmsStudio.openTempoPopover(bpm);
	}
});

EM_JS(void, js_lmms_set_text_input_active, (int active), {
	window.__lmmsQtTextInputActive = !!active;
	if (!active && typeof window.__lmmsClearStraySelection === 'function')
	{
		window.__lmmsClearStraySelection();
	}
});

namespace lmms::gui
{

namespace
{

bool s_bridgeReady = false;
std::array<QPointer<InstrumentTrack>, NumKeys> s_activeNoteTracks{};

} // namespace

void wasmBridgeSetReady(bool ready)
{
	s_bridgeReady = ready;
}

bool wasmBridgeIsReady()
{
	return s_bridgeReady;
}

void wasmBridgeNotifyState()
{
	if (!s_bridgeReady) { return; }
	auto* song = Engine::getSong();
	auto* gui = getGUI();
	if (!song || !gui || !gui->mainWindow() || !gui->pianoRoll()) { return; }

	auto* prw = gui->pianoRoll();
	const int playing = song->isPlaying() ? 1 : 0;
	const int recording = (prw && prw->isRecording()) ? 1 : 0;
	const int recSnapArmed = (prw && prw->isRecordSnapEnabled()) ? 1 : 0;
	const int snapDiv = prw ? prw->recordSnapDiv() : 16;
	const int metronome = song->metronome().active() ? 1 : 0;
	const int countIn = (prw && prw->isCountInEnabled()) ? 1 : 0;
	const int countInBeat = prw ? prw->countInRemainingBeats() : 0;
	const int tempo = static_cast<int>(song->getTempo());

	QString instrName;
	if (prw)
	{
		if (auto* track = prw->resolveActiveInstrumentTrack())
		{
			instrName = track->name().isEmpty() ? track->instrumentName() : track->name();
		}
	}

	QString projName;
	if (!song->projectFileName().isEmpty())
	{
		projName = QFileInfo(song->projectFileName()).fileName();
	}

	const QByteArray instrUtf8 = instrName.toUtf8();
	const QByteArray projUtf8 = projName.toUtf8();

	js_lmms_sync_state(
		playing,
		recording,
		recSnapArmed,
		snapDiv,
		metronome,
		countIn,
		countInBeat,
		tempo,
		instrUtf8.constData(),
		projUtf8.constData());
}

void wasmBridgeTogglePiano()
{
	js_lmms_toggle_piano();
}

void wasmBridgeTriggerDriveSave()
{
	js_lmms_drive_save();
}

void wasmBridgeTriggerDriveOpen()
{
	js_lmms_drive_open();
}

void wasmBridgeOpenTempoPopover(int bpm)
{
	js_lmms_open_tempo_popover(bpm);
}

void wasmBridgeSetTextInputActive(bool active)
{
	js_lmms_set_text_input_active(active ? 1 : 0);
}

void wasmBridgeClearActiveNotes()
{
	for (int k = 0; k < NumKeys; ++k)
	{
		if (auto* track = s_activeNoteTracks[k].data())
		{
			if (auto* piano = track->pianoModel())
			{
				piano->handleKeyRelease(k);
			}
		}
		s_activeNoteTracks[k] = nullptr;
	}
}

} // namespace lmms::gui

extern "C"
{

EMSCRIPTEN_KEEPALIVE
void lmms_wasm_note_on(int key, int velocity)
{
	using namespace lmms;
	using namespace lmms::gui;
	if (!wasmBridgeIsReady()) { return; }

	key = std::clamp(key, 0, NumKeys - 1);
	velocity = std::clamp(velocity, 1, 127);

	auto* gui = getGUI();
	auto* prw = gui ? gui->pianoRoll() : nullptr;
	if (!prw) { return; }

	prw->handleLiveNoteTriggerForRecordSnap();

	auto* track = prw->resolveActiveInstrumentTrack();
	if (!track || !track->pianoModel()) { return; }

	if (auto* prevTrack = s_activeNoteTracks[key].data())
	{
		if (auto* prevPiano = prevTrack->pianoModel())
		{
			prevPiano->handleKeyRelease(key);
		}
		s_activeNoteTracks[key] = nullptr;
	}

	s_activeNoteTracks[key] = track;
	track->pianoModel()->handleKeyPress(key, velocity);
}

EMSCRIPTEN_KEEPALIVE
void lmms_wasm_note_off(int key)
{
	using namespace lmms;
	using namespace lmms::gui;
	if (!wasmBridgeIsReady()) { return; }

	if (key < 0 || key >= NumKeys) { return; }

	InstrumentTrack* track = s_activeNoteTracks[key].data();
	s_activeNoteTracks[key] = nullptr;

	if (!track)
	{
		auto* gui = getGUI();
		auto* prw = gui ? gui->pianoRoll() : nullptr;
		if (prw)
		{
			track = prw->resolveActiveInstrumentTrack();
		}
	}

	if (track && track->pianoModel())
	{
		track->pianoModel()->handleKeyRelease(key);
	}
}

EMSCRIPTEN_KEEPALIVE
void lmms_wasm_all_notes_off()
{
	if (!lmms::gui::wasmBridgeIsReady()) { return; }
	lmms::gui::wasmBridgeClearActiveNotes();
}

EMSCRIPTEN_KEEPALIVE
void lmms_wasm_set_record_snap(int enabled)
{
	if (!lmms::gui::wasmBridgeIsReady()) { return; }
	auto* gui = lmms::gui::getGUI();
	if (!gui) { return; }
	if (auto* prw = gui->pianoRoll())
	{
		prw->setRecordSnapEnabled(enabled != 0);
	}
	if (auto* mw = gui->mainWindow())
	{
		mw->syncCompactToolbarState();
	}
	lmms::gui::wasmBridgeNotifyState();
}

EMSCRIPTEN_KEEPALIVE
void lmms_wasm_set_snap_div(int denom)
{
	if (!lmms::gui::wasmBridgeIsReady()) { return; }
	if (denom != 4 && denom != 8 && denom != 16 && denom != 32) { return; }
	auto* gui = lmms::gui::getGUI();
	if (!gui) { return; }
	if (auto* prw = gui->pianoRoll())
	{
		prw->setRecordSnapDiv(denom);
	}
	if (auto* mw = gui->mainWindow())
	{
		mw->syncCompactToolbarState();
	}
	lmms::gui::wasmBridgeNotifyState();
}

EMSCRIPTEN_KEEPALIVE
void lmms_wasm_set_metronome(int enabled)
{
	if (!lmms::gui::wasmBridgeIsReady()) { return; }
	auto* song = lmms::Engine::getSong();
	if (!song) { return; }
	song->metronome().setActive(enabled != 0);
	if (auto* gui = lmms::gui::getGUI())
	{
		if (auto* mw = gui->mainWindow())
		{
			mw->syncCompactToolbarState();
		}
	}
	lmms::gui::wasmBridgeNotifyState();
}

EMSCRIPTEN_KEEPALIVE
void lmms_wasm_set_count_in(int enabled)
{
	if (!lmms::gui::wasmBridgeIsReady()) { return; }
	auto* gui = lmms::gui::getGUI();
	if (!gui) { return; }
	if (auto* prw = gui->pianoRoll())
	{
		prw->setCountInEnabled(enabled != 0);
	}
	if (auto* mw = gui->mainWindow())
	{
		mw->syncCompactToolbarState();
	}
	lmms::gui::wasmBridgeNotifyState();
}

EMSCRIPTEN_KEEPALIVE
void lmms_wasm_toggle_play()
{
	if (!lmms::gui::wasmBridgeIsReady()) { return; }
	auto* gui = lmms::gui::getGUI();
	if (gui && gui->mainWindow())
	{
		gui->mainWindow()->onCompactPlayClicked();
	}
}

EMSCRIPTEN_KEEPALIVE
void lmms_wasm_stop()
{
	if (!lmms::gui::wasmBridgeIsReady()) { return; }
	auto* gui = lmms::gui::getGUI();
	if (gui && gui->mainWindow())
	{
		gui->mainWindow()->onCompactStopClicked();
	}
}

EMSCRIPTEN_KEEPALIVE
int lmms_wasm_save_project_vfs(const char* path)
{
	if (!lmms::gui::wasmBridgeIsReady()) { return 0; }
	if (!path || !path[0]) { return 0; }
	auto* song = lmms::Engine::getSong();
	if (!song) { return 0; }

	const QString qpath = QString::fromUtf8(path);
	QDir().mkpath(QFileInfo(qpath).absolutePath());
	return song->saveProjectFile(qpath, false) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
int lmms_wasm_load_project_vfs(const char* path)
{
	if (!lmms::gui::wasmBridgeIsReady()) { return 0; }
	if (!path || !path[0]) { return 0; }
	auto* song = lmms::Engine::getSong();
	auto* gui = lmms::gui::getGUI();
	if (!song) { return 0; }

	lmms::gui::wasmBridgeClearActiveNotes();
	if (gui && gui->mainWindow())
	{
		gui->mainWindow()->onCompactStopClicked();
	}
	else
	{
		song->stop();
	}

	const QString qpath = QString::fromUtf8(path);
	song->loadProject(qpath);

	if (gui && gui->mainWindow())
	{
		gui->mainWindow()->activateWorkspaceTab(lmms::gui::MainWindow::WorkspaceTab::Song);
		gui->mainWindow()->syncCompactToolbarState();
	}
	lmms::gui::wasmBridgeNotifyState();
	return !song->projectFileName().isEmpty() ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void lmms_wasm_request_state()
{
	if (!lmms::gui::wasmBridgeIsReady()) { return; }
	lmms::gui::wasmBridgeNotifyState();
}

EMSCRIPTEN_KEEPALIVE
void lmms_wasm_set_tempo(int bpm)
{
	if (!lmms::gui::wasmBridgeIsReady()) { return; }
	auto* song = lmms::Engine::getSong();
	if (!song) { return; }
	const int clamped = std::clamp(bpm, 10, 999);
	song->tempoModel().setValue(clamped);
	if (auto* gui = lmms::gui::getGUI())
	{
		if (auto* mw = gui->mainWindow())
		{
			mw->syncCompactToolbarState();
		}
	}
	lmms::gui::wasmBridgeNotifyState();
}

} // extern "C"

#endif // __EMSCRIPTEN__
