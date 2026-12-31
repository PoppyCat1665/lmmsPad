/*
 * MainWindow.h - declaration of class MainWindow, the main window of LMMS
 *
 * Copyright (c) 2004-2014 Tobias Doerffel <tobydox/at/users.sourceforge.net>
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public
 * License along with this program (see COPYING); if not, write to the
 * Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301 USA.
 *
 */

#ifndef LMMS_GUI_MAIN_WINDOW_H
#define LMMS_GUI_MAIN_WINDOW_H

#include <QBasicTimer>
#include <QTimer>
#include <QList>
#include <QMainWindow>
#include <QMdiArea>
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
#include <QPointer>
#endif

#include "ConfigManager.h"

class QAction;
class QDomElement;
class QGridLayout;
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
class QComboBox;
class QPushButton;
class QResizeEvent;
class QStackedWidget;
class QTouchEvent;
#endif

namespace lmms
{

namespace gui
{

class PluginView;
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
class SideBar;
#endif
class SubWindow;
class ToolButton;


class MainWindow : public QMainWindow
{
	Q_OBJECT
public:
	QMdiArea* workspace()
	{
		return static_cast<QMdiArea*>(m_workspace);
	}

	QWidget* toolBar()
	{
		return m_toolBar;
	}

	int addWidgetToToolBar( QWidget * _w, int _row = -1, int _col = -1 );
	void addSpacingToToolBar( int _size );

	// wrap the widget with a window decoration and add it to the workspace
	LMMS_EXPORT SubWindow* addWindowedWidget(QWidget *w, Qt::WindowFlags windowFlags = QFlag(0));


	void refocus();

	///
	/// \brief	Asks whether changes made to the project are to be saved.
	///
	/// Opens a dialog giving the user the choice to (a) confirm his choice
	/// (such as opening a new file), (b) save the current project before
	/// proceeding or (c) cancel the process.
	///
	/// Every function that replaces the current file (e.g. creates new file,
	/// opens another file...) must call this before and may only proceed if
	/// this function returns true.
	///
	/// \param	stopPlayback whether playback should be stopped upon prompting.  If set to false, the caller should ensure that Engine::getSong()->stop() is called before unloading/loading a song.
	///
	/// \return	true if the user allows the software to proceed, false if they
	///         cancel the action.
	///
	bool mayChangeProject(bool stopPlayback);

	// Auto save timer intervals. The slider in SetupDialog.cpp wants
	// minutes and the rest milliseconds.
	static const int DEFAULT_SAVE_INTERVAL_MINUTES = 2;
	static const int DEFAULT_AUTO_SAVE_INTERVAL = DEFAULT_SAVE_INTERVAL_MINUTES * 60 * 1000;

	static const int m_autoSaveShortTime = 10 * 1000; // 10s short loop

	void autoSaveTimerReset( int msec = ConfigManager::inst()->
					value( "ui", "saveinterval" ).toInt()
						* 60 * 1000 )
	{
		if( msec < m_autoSaveShortTime ) // No 'saveinterval' in .lmmsrc.xml
		{
			msec = DEFAULT_AUTO_SAVE_INTERVAL;
		}
		m_autoSaveTimer.start( msec );
	}

	int getAutoSaveTimerInterval()
	{
		return m_autoSaveTimer.interval();
	}

	enum class SessionState
	{
		Normal,
		Recover
	};

	void setSession( SessionState session )
	{
		m_session = session;
	}

	SessionState getSession()
	{
		return m_session;
	}

	void sessionCleanup();

	void clearKeyModifiers();

	bool isShiftPressed() const { return m_keyMods.m_shift; }

	static void saveWidgetState( QWidget * _w, QDomElement & _de );
	static void restoreWidgetState( QWidget * _w, const QDomElement & _de );
	void setAllSubWindowsDetached(bool detached);

	bool eventFilter(QObject* watched, QEvent* event) override;

#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	enum class WorkspaceTab
	{
		Song,
		Pattern,
		Piano,
		Mixer,
		Automation
	};

	enum class DrawerPage
	{
		Assets,
		ControllerRack
	};

	void activateWorkspaceTab(WorkspaceTab tab);
	void toggleSlideOverDrawer(DrawerPage page);
	void closeSlideOverDrawer();
	bool isPrimaryTabbedWindow(const QWidget* w) const;
	void syncCompactToolbarState();
#endif

signals:
	void detachAllSubWindows(bool detached);

public slots:
	void resetWindowTitle();

	void emptySlot();
	void createNewProject();
	void openProject();
	bool saveProject();
	bool saveProjectAs();
	bool saveProjectAsNewVersion();
	void saveProjectAsDefaultTemplate();
	void showSettingsDialog();
	void aboutLMMS();
	void help();
	void toggleAutomationEditorWin();
	void togglePatternEditorWin(bool forceShow = false);
	void toggleSongEditorWin();
	void toggleProjectNotesWin();
	void toggleMicrotunerWin();
	void toggleMixerWin();
	void togglePianoRollWin();
	void toggleControllerRack();
	void toggleFullscreen();

	void updatePlayPauseIcons();

	void updateUndoRedoButtons();
	void undo();
	void redo();

	void autoSave();

#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	void onCompactPlayClicked();
	void onCompactStopClicked();
	void onCompactRecSnapToggled(bool checked);
	void onCompactSnapChanged(int index);
	void onCompactCountInToggled(bool checked);
#endif

private slots:
	void onExportProjectMidi();

protected:
	void closeEvent( QCloseEvent * _ce ) override;
	void keyPressEvent( QKeyEvent * _ke ) override;
	void keyReleaseEvent( QKeyEvent * _ke ) override;
	void timerEvent( QTimerEvent * _ev ) override;
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	void resizeEvent( QResizeEvent * event ) override;
#endif


private:
	MainWindow();
	MainWindow( const MainWindow & );
	~MainWindow() override;

	void finalize();

	void toggleWindow( QWidget *window, bool forceShow = false );

	void exportProject(bool multiExport = false);
	void handleSaveResult(QString const & filename, bool songSavedSuccessfully);
	bool guiSaveProject();
	bool guiSaveProjectAs( const QString & filename );

	class MovableQMdiArea : public QMdiArea
	{
	public:
		MovableQMdiArea(QWidget* parent = nullptr);
		~MovableQMdiArea() {}
	protected:
		void mousePressEvent(QMouseEvent* event) override;
		void mouseMoveEvent(QMouseEvent* event) override;
		void mouseReleaseEvent(QMouseEvent* event) override;
	private:
		bool m_isBeingMoved;
		int m_lastX;
		int m_lastY;
	};

	MovableQMdiArea * m_workspace;

	QWidget * m_toolBar;
	QGridLayout * m_toolBarLayout;

	struct keyModifiers
	{
		keyModifiers() :
			m_ctrl( false ),
			m_shift( false ),
			m_alt( false )
		{
		}
		bool m_ctrl;
		bool m_shift;
		bool m_alt;
	} m_keyMods;

	QMenu * m_toolsMenu;
	QAction * m_undoAction;
	QAction * m_redoAction;
	QList<PluginView *> m_tools;

	QBasicTimer m_updateTimer;
	QTimer m_autoSaveTimer;
	int m_autoSaveInterval;

	friend class GuiApplication;

	QMenu * m_viewMenu;

	ToolButton * m_metronomeToggle;

	SessionState m_session;
	
	bool maximized;

#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	enum class TouchTargetKind { None, PianoRoll, SongEditor, PatternEditor, AutomationEditor, MixerView };
	void layoutSlideOverDrawer();
	bool handleGlobalTouchEvent(QTouchEvent* te);
	void resolveTouchTargetAt(const QPoint& globalPos, TouchTargetKind& outKind, QWidget*& outWidget);
	void dispatchEndTwoFingerTouch();

	QWidget* m_workspaceHost = nullptr;
	QWidget* m_hiddenToolbarContainer = nullptr;
	QWidget* m_drawerScrim = nullptr;
	QWidget* m_drawerPanel = nullptr;
	QStackedWidget* m_drawerStack = nullptr;
	QWidget* m_drawerAssetsPage = nullptr;
	QWidget* m_drawerRackPage = nullptr;
	QPushButton* m_drawerTabAssetsBtn = nullptr;
	QPushButton* m_drawerTabRackBtn = nullptr;
	SideBar* m_sideBar = nullptr;

	QPushButton* m_browserDrawerBtn = nullptr;
	QPushButton* m_rackDrawerBtn = nullptr;
	QPushButton* m_tabSongBtn = nullptr;
	QPushButton* m_tabPatternBtn = nullptr;
	QPushButton* m_tabPianoBtn = nullptr;
	QPushButton* m_tabMixerBtn = nullptr;
	QPushButton* m_tabAutoBtn = nullptr;
	QPushButton* m_compactPlayBtn = nullptr;
	QPushButton* m_compactStopBtn = nullptr;
	QPushButton* m_compactRecSnapBtn = nullptr;
	QComboBox* m_compactSnapCombo = nullptr;
	QPushButton* m_compactCountInBtn = nullptr;
	QPushButton* m_compactTempoBtn = nullptr;
	QPushButton* m_compactKeysBtn = nullptr;
	QPushButton* m_compactDriveSaveBtn = nullptr;
	QPushButton* m_compactDriveOpenBtn = nullptr;

	WorkspaceTab m_activeTab = WorkspaceTab::Song;
	DrawerPage m_activeDrawerPage = DrawerPage::Assets;

	TouchTargetKind m_touchTargetKind = TouchTargetKind::None;
	QPointer<QWidget> m_touchTargetWidget;
	bool m_twoFingerActive = false;
	bool m_suppressTouchMouseUntilAllUp = false;
	qint64 m_touchSingleDownMs = 0;
#endif

private slots:
	void browseHelp();
	void showTool( QAction * _idx );
	void updateViewMenu();
	void updateConfig( QAction * _who );
	void onToggleMetronome();
	void onExportProject();
	void onExportProjectTracks();
	void onImportProject();
	void onSongModified();
	void onProjectFileNameChanged();

signals:
	void periodicUpdate();
	void initProgress(const QString &msg);

} ;

} // namespace gui

} // namespace lmms

#endif // LMMS_GUI_MAIN_WINDOW_H
