/*
 * MainWindow.cpp - implementation of LMMS-main-window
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

#include "MainWindow.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDomElement>
#include <QFileInfo>
#include <QMdiArea>
#include <QMenuBar>
#include <QMessageBox>
#include <QShortcut>
#include <QSplitter>
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
#include <QComboBox>
#include <QDateTime>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStyle>
#include <QToolButton>
#include <QTouchEvent>
#include <QVBoxLayout>
#include "AutomatableModelView.h"
#include "WasmBridge.h"
#endif

#include "AboutDialog.h"
#include "AutomationEditor.h"
#include "ControllerRackView.h"
#include "DeprecationHelper.h"
#include "embed.h"
#include "Engine.h"
#include "ExportProjectDialog.h"
#include "FileBrowser.h"
#include "FileDialog.h"
#include "Metronome.h"
#include "MixerView.h"
#include "GuiApplication.h"
#include "ImportFilter.h"
#include "InstrumentTrackView.h"
#include "InstrumentTrackWindow.h"
#include "MicrotunerConfig.h"
#include "PathUtil.h"
#include "PatternEditor.h"
#include "PianoRoll.h"
#include "PianoView.h"
#include "PluginBrowser.h"
#include "PluginFactory.h"
#include "PluginView.h"
#include "ProjectJournal.h"
#include "ProjectNotes.h"
#include "ProjectRenderer.h"
#include "RecentProjectsMenu.h"
#include "RemotePluginBase.h"
#include "SetupDialog.h"
#include "SideBar.h"
#include "SongEditor.h"
#include "SubWindow.h"
#include "TemplatesMenu.h"
#include "TextFloat.h"
#include "ToolButton.h"
#include "ToolPlugin.h"
#include "VersionedSaveDialog.h"

#include "lmmsversion.h"


namespace lmms::gui
{


MainWindow::MainWindow() :
	m_workspace( nullptr ),
	m_toolsMenu( nullptr ),
	m_autoSaveTimer( this ),
	m_viewMenu( nullptr ),
	m_metronomeToggle( 0 ),
	m_session( SessionState::Normal )
{
	setAttribute( Qt::WA_DeleteOnClose );

	auto main_widget = new QWidget(this);
	auto vbox = new QVBoxLayout(main_widget);
	vbox->setSpacing( 0 );
	vbox->setContentsMargins(0, 0, 0, 0);

	ConfigManager* confMgr = ConfigManager::inst();

#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	m_hiddenToolbarContainer = new QWidget(this);
	m_hiddenToolbarContainer->hide();

	// Single compact 44px top bar (populated in finalize())
	m_toolBar = new QWidget(main_widget);
	m_toolBar->setObjectName("compactTopBar");
	m_toolBar->setFixedHeight(44);
	m_toolBar->setStyleSheet(
		"#compactTopBar { background-color: #11161d; border-bottom: 1px solid #26303d; }"
		"#compactTopBar QPushButton, #compactTopBar QToolButton {"
		"  background-color: #1b222c; color: #dbe4ee; border: 1px solid #2c3746;"
		"  border-radius: 6px; padding: 3px 8px; font-size: 12px; font-weight: 600; min-height: 24px;"
		"}"
		"#compactTopBar QPushButton:hover, #compactTopBar QToolButton:hover { background-color: #242e3b; }"
		"#compactTopBar QPushButton:checked, #compactTopBar QToolButton:checked {"
		"  background-color: #10b981; color: #071410; border-color: #34d399;"
		"}"
		"#compactTopBar QPushButton#recSnapBtn:checked {"
		"  background-color: #dc2626; color: #fff5f5; border-color: #f87171;"
		"}"
		"#compactTopBar QPushButton#playBtn[playing=\"true\"] {"
		"  background-color: #10b981; color: #071410; border-color: #34d399;"
		"}"
		"#compactTopBar QComboBox {"
		"  background-color: #1b222c; color: #e6edf3; border: 1px solid #2c3746;"
		"  border-radius: 6px; padding: 2px 6px; font-size: 12px; min-height: 24px;"
		"}"
		"#compactTopBar QComboBox::drop-down { border: 0; width: 16px; }"
		"#compactTopBar QPushButton#tempoBtn {"
		"  background-color: #1c2430; color: #e6edf3; border: 1px solid #304056;"
		"  font-weight: 700; min-width: 68px;"
		"}"
		"#compactTopBar QPushButton#driveSaveBtn {"
		"  background-color: #163029; color: #6ee7b7; border-color: #255b49;"
		"}"
		"#compactTopBar QPushButton#driveOpenBtn {"
		"  background-color: #162638; color: #93c5fd; border-color: #254463;"
		"}"
	);
	m_toolBarLayout = nullptr;

	// Full-width workspace host with overlay slide-over drawer
	m_workspaceHost = new QWidget(main_widget);
	auto hostLayout = new QVBoxLayout(m_workspaceHost);
	hostLayout->setSpacing(0);
	hostLayout->setContentsMargins(0, 0, 0, 0);

	m_workspace = new MovableQMdiArea(m_workspaceHost);
	m_workspace->setOption(QMdiArea::DontMaximizeSubWindowOnActivation);
	m_workspace->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_workspace->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_workspace->setBackground(QBrush(QColor("#14171a")));
	hostLayout->addWidget(m_workspace);

	m_workspaceHost->installEventFilter(this);

	// Scrim overlay behind slide-over drawer
	m_drawerScrim = new QWidget(m_workspaceHost);
	m_drawerScrim->setStyleSheet("background-color: rgba(8, 11, 15, 0.56);");
	m_drawerScrim->hide();
	m_drawerScrim->installEventFilter(this);

	// Collapsible slide-over drawer hosting SideBar / Asset Browser and Controller Rack
	m_drawerPanel = new QWidget(m_workspaceHost);
	m_drawerPanel->setObjectName("slideOverDrawer");
	m_drawerPanel->setStyleSheet(
		"#slideOverDrawer { background-color: #181d24; border-right: 1px solid #2b3440; }"
		"#drawerHeader { background-color: #12161c; border-bottom: 1px solid #262e38; }"
		"#drawerHeader QPushButton {"
		"  background-color: #1c242e; color: #cbd5e1; border: 1px solid #2c3746;"
		"  border-radius: 6px; padding: 3px 10px; font-size: 12px; font-weight: 600;"
		"}"
		"#drawerHeader QPushButton:checked {"
		"  background-color: #10b981; color: #071410; border-color: #34d399;"
		"}"
	);
	m_drawerPanel->hide();

	auto drawerLayout = new QVBoxLayout(m_drawerPanel);
	drawerLayout->setSpacing(0);
	drawerLayout->setContentsMargins(0, 0, 0, 0);

	auto drawerHeader = new QWidget(m_drawerPanel);
	drawerHeader->setObjectName("drawerHeader");
	drawerHeader->setFixedHeight(38);
	auto drawerHeaderLayout = new QHBoxLayout(drawerHeader);
	drawerHeaderLayout->setContentsMargins(8, 4, 8, 4);
	drawerHeaderLayout->setSpacing(6);

	m_drawerTabAssetsBtn = new QPushButton(tr("Assets"), drawerHeader);
	m_drawerTabAssetsBtn->setCheckable(true);
	m_drawerTabAssetsBtn->setChecked(true);
	connect(m_drawerTabAssetsBtn, &QPushButton::clicked, this, [this]() {
		m_activeDrawerPage = DrawerPage::Assets;
		if (m_drawerStack) { m_drawerStack->setCurrentIndex(0); }
		if (m_drawerTabAssetsBtn) { m_drawerTabAssetsBtn->setChecked(true); }
		if (m_drawerTabRackBtn) { m_drawerTabRackBtn->setChecked(false); }
		if (m_browserDrawerBtn) { m_browserDrawerBtn->setChecked(true); }
		if (m_rackDrawerBtn) { m_rackDrawerBtn->setChecked(false); }
		if (m_sideBar) { m_sideBar->ensureActiveTab(); }
	});

	m_drawerTabRackBtn = new QPushButton(tr("Controller Rack"), drawerHeader);
	m_drawerTabRackBtn->setCheckable(true);
	connect(m_drawerTabRackBtn, &QPushButton::clicked, this, [this]() {
		m_activeDrawerPage = DrawerPage::ControllerRack;
		if (m_drawerStack) { m_drawerStack->setCurrentIndex(1); }
		if (m_drawerTabAssetsBtn) { m_drawerTabAssetsBtn->setChecked(false); }
		if (m_drawerTabRackBtn) { m_drawerTabRackBtn->setChecked(true); }
		if (m_browserDrawerBtn) { m_browserDrawerBtn->setChecked(false); }
		if (m_rackDrawerBtn) { m_rackDrawerBtn->setChecked(true); }
	});

	auto drawerCloseBtn = new QPushButton(QStringLiteral("\u2715"), drawerHeader);
	drawerCloseBtn->setFixedWidth(30);
	connect(drawerCloseBtn, &QPushButton::clicked, this, [this]() { closeSlideOverDrawer(); });

	drawerHeaderLayout->addWidget(m_drawerTabAssetsBtn);
	drawerHeaderLayout->addWidget(m_drawerTabRackBtn);
	drawerHeaderLayout->addStretch(1);
	drawerHeaderLayout->addWidget(drawerCloseBtn);
	drawerLayout->addWidget(drawerHeader);

	m_drawerStack = new QStackedWidget(m_drawerPanel);
	m_drawerAssetsPage = new QWidget(m_drawerStack);
	auto assetsLayout = new QHBoxLayout(m_drawerAssetsPage);
	assetsLayout->setSpacing(0);
	assetsLayout->setContentsMargins(0, 0, 0, 0);

	m_sideBar = new SideBar(Qt::Vertical, m_drawerAssetsPage);
	auto sideBarContentWidget = new QWidget(m_drawerAssetsPage);
	auto sideBarContentLayout = new QVBoxLayout(sideBarContentWidget);
	sideBarContentLayout->setSpacing(0);
	sideBarContentLayout->setContentsMargins(0, 0, 0, 0);

	auto addDrawerBrowserTab = [this, sideBarContentLayout](SideBarWidget* sbw) {
		m_sideBar->appendTab(sbw);
		sideBarContentLayout->addWidget(sbw);
	};

	emit initProgress(tr("Preparing plugin browser"));
	addDrawerBrowserTab(new PluginBrowser(sideBarContentWidget));
	emit initProgress(tr("Preparing file browsers"));

	addDrawerBrowserTab(new FileBrowser(FileBrowser::Type::Favorites, ConfigManager::inst()->favoriteItems().join("*"), FileItem::defaultFilters(), "My Favorites",
		embed::getIconPixmap("star").transformed(QTransform().rotate(90)), sideBarContentWidget, false, "", ""));

	addDrawerBrowserTab(new FileBrowser(FileBrowser::Type::Normal,
		confMgr->userProjectsDir() + "*" + confMgr->factoryProjectsDir(), "*.mmp *.mmpz *.xml *.mid *.mpt",
		tr("My Projects"), embed::getIconPixmap("project_file").transformed(QTransform().rotate(90)), sideBarContentWidget, false,
		confMgr->userProjectsDir(), confMgr->factoryProjectsDir()));

	addDrawerBrowserTab(new FileBrowser(FileBrowser::Type::Normal,
		confMgr->userSamplesDir() + "*" + confMgr->factorySamplesDir(), FileItem::defaultFilters(), tr("My Samples"),
		embed::getIconPixmap("sample_file").transformed(QTransform().rotate(90)), sideBarContentWidget, false,
		confMgr->userSamplesDir(), confMgr->factorySamplesDir()));

	addDrawerBrowserTab(new FileBrowser(FileBrowser::Type::Normal,
		confMgr->userPresetsDir() + "*" + confMgr->factoryPresetsDir(), "*.xpf *.cs.xml *.xiz *.lv2", tr("My Presets"),
		embed::getIconPixmap("preset_file").transformed(QTransform().rotate(90)), sideBarContentWidget, false,
		confMgr->userPresetsDir(), confMgr->factoryPresetsDir()));

	addDrawerBrowserTab(new FileBrowser(FileBrowser::Type::Normal, QDir::homePath(), FileItem::defaultFilters(),
		tr("My Home"), embed::getIconPixmap("home").transformed(QTransform().rotate(90)), sideBarContentWidget, false));

	QStringList root_paths;
	QString title = tr("Root Directory");
	QFileInfoList drives = QDir::drives();
	for (const QFileInfo& drive : drives)
	{
		root_paths += drive.absolutePath();
	}
	addDrawerBrowserTab(new FileBrowser(FileBrowser::Type::Normal, root_paths.join("*"), FileItem::defaultFilters(), title,
		embed::getIconPixmap("computer").transformed(QTransform().rotate(90)), sideBarContentWidget, false));

	assetsLayout->addWidget(m_sideBar);
	assetsLayout->addWidget(sideBarContentWidget, 1);

	m_drawerRackPage = new QWidget(m_drawerStack);
	auto rackLayout = new QVBoxLayout(m_drawerRackPage);
	rackLayout->setSpacing(0);
	rackLayout->setContentsMargins(4, 4, 4, 4);

	m_drawerStack->addWidget(m_drawerAssetsPage);
	m_drawerStack->addWidget(m_drawerRackPage);
	drawerLayout->addWidget(m_drawerStack, 1);

	emit initProgress(tr("Loading background picture"));

	vbox->addWidget(m_toolBar);
	vbox->addWidget(m_workspaceHost, 1);
	setCentralWidget(main_widget);
#else
	auto w = new QWidget(main_widget);
	auto hbox = new QHBoxLayout(w);
	hbox->setSpacing( 0 );
	hbox->setContentsMargins(0, 0, 0, 0);

	auto sideBar = new SideBar(Qt::Vertical, w);

	auto splitter = new QSplitter(Qt::Horizontal, w);
	splitter->setChildrenCollapsible( false );

	bool sideBarOnRight = confMgr->value("ui", "sidebaronright").toInt();

	emit initProgress(tr("Preparing plugin browser"));
	sideBar->appendTab( new PluginBrowser( splitter ) );
	emit initProgress(tr("Preparing file browsers"));

	sideBar->appendTab(new FileBrowser(FileBrowser::Type::Favorites, ConfigManager::inst()->favoriteItems().join("*"), FileItem::defaultFilters(), "My Favorites",
		embed::getIconPixmap("star").transformed(QTransform().rotate(90)), splitter, false, "", ""));

	sideBar->appendTab(new FileBrowser(FileBrowser::Type::Normal,
		confMgr->userProjectsDir() + "*" + confMgr->factoryProjectsDir(), "*.mmp *.mmpz *.xml *.mid *.mpt",
		tr("My Projects"), embed::getIconPixmap("project_file").transformed(QTransform().rotate(90)), splitter, false,
		confMgr->userProjectsDir(), confMgr->factoryProjectsDir()));

	sideBar->appendTab(new FileBrowser(FileBrowser::Type::Normal,
		confMgr->userSamplesDir() + "*" + confMgr->factorySamplesDir(), FileItem::defaultFilters(), tr("My Samples"),
		embed::getIconPixmap("sample_file").transformed(QTransform().rotate(90)), splitter, false,
		confMgr->userSamplesDir(), confMgr->factorySamplesDir()));

	sideBar->appendTab(new FileBrowser(FileBrowser::Type::Normal,
		confMgr->userPresetsDir() + "*" + confMgr->factoryPresetsDir(), "*.xpf *.cs.xml *.xiz *.lv2", tr("My Presets"),
		embed::getIconPixmap("preset_file").transformed(QTransform().rotate(90)), splitter, false,
		confMgr->userPresetsDir(), confMgr->factoryPresetsDir()));

	sideBar->appendTab(new FileBrowser(FileBrowser::Type::Normal, QDir::homePath(), FileItem::defaultFilters(),
		tr("My Home"), embed::getIconPixmap("home").transformed(QTransform().rotate(90)), splitter, false));

	QStringList root_paths;
	QString title = tr("Root Directory");
	bool dirs_as_items = false;

#ifdef LMMS_BUILD_APPLE
	title = tr( "Volumes" );
	root_paths += "/Volumes";
#elif defined(LMMS_BUILD_WIN32)
	title = tr( "My Computer" );
	dirs_as_items = true;
#endif

#if ! defined(LMMS_BUILD_APPLE)
	QFileInfoList drives = QDir::drives();
	for( const QFileInfo & drive : drives )
	{
		root_paths += drive.absolutePath();
	}
#endif

	sideBar->appendTab(new FileBrowser(FileBrowser::Type::Normal, root_paths.join("*"), FileItem::defaultFilters(), title,
		embed::getIconPixmap("computer").transformed(QTransform().rotate(90)), splitter, dirs_as_items));

	m_workspace = new MovableQMdiArea(splitter);

	// Load background
	emit initProgress(tr("Loading background picture"));
	QString backgroundPicFile = ConfigManager::inst()->backgroundPicFile();
	QImage backgroundPic;
	if( !backgroundPicFile.isEmpty() )
	{
		backgroundPic = QImage( backgroundPicFile );
	}
	if( !backgroundPicFile.isNull() )
	{
		m_workspace->setBackground( backgroundPic );
	}
	else
	{
		m_workspace->setBackground( Qt::NoBrush );
	}

	m_workspace->setOption( QMdiArea::DontMaximizeSubWindowOnActivation );
	m_workspace->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_workspace->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

	hbox->addWidget(sideBar);
	hbox->addWidget(splitter);
	// If the user wants the sidebar on the right, we move the workspace and
	// the splitter to the "left" side, or the first widgets in their list
	if (sideBarOnRight)
	{
		splitter->insertWidget(0, m_workspace);
		hbox->insertWidget(0, splitter);
	}

	// create global-toolbar at the top of our window
	m_toolBar = new QWidget( main_widget );
	m_toolBar->setObjectName( "mainToolbar" );
	m_toolBar->setFixedHeight( 64 );
	m_toolBar->move( 0, 0 );

	// add layout for organizing quite complex toolbar-layouting
	m_toolBarLayout = new QGridLayout( m_toolBar/*, 2, 1*/ );
	m_toolBarLayout->setContentsMargins(0, 0, 0, 0);
	m_toolBarLayout->setSpacing( 0 );

	vbox->addWidget( m_toolBar );
	vbox->addWidget( w );
	setCentralWidget( main_widget );
#endif

	m_updateTimer.start( 1000 / 60, this );  // 60 fps

	if( ConfigManager::inst()->value( "ui", "enableautosave" ).toInt() )
	{
		// connect auto save
		connect(&m_autoSaveTimer, SIGNAL(timeout()), this, SLOT(autoSave()));
		m_autoSaveInterval = ConfigManager::inst()->value(
					"ui", "saveinterval" ).toInt() < 1 ?
						DEFAULT_AUTO_SAVE_INTERVAL :
				ConfigManager::inst()->value(
					"ui", "saveinterval" ).toInt();

		// The auto save function mustn't run until there is a project
		// to save or it will run over recover.mmp if you hesitate at the
		// recover messagebox for a minute. It is now started in main.
		// See autoSaveTimerReset() in MainWindow.h
	}

	connect( Engine::getSong(), SIGNAL(playbackStateChanged()),
				this, SLOT(updatePlayPauseIcons()));

	connect(Engine::getSong(), SIGNAL(modified()), SLOT(onSongModified()));
	connect(Engine::getSong(), SIGNAL(projectFileNameChanged()), SLOT(onProjectFileNameChanged()));

	maximized = isMaximized();
	new QShortcut(QKeySequence(Qt::Key_F11), this, SLOT(toggleFullscreen()));

#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	qApp->installEventFilter(this);
#else
	if (ConfigManager::inst()->value("tooltips", "disabled").toInt())
	{
		qApp->installEventFilter(this);
	}
#endif

#ifdef __EMSCRIPTEN__
	connect(qApp, &QApplication::focusChanged, this, [](QWidget*, QWidget* now) {
		auto* le = qobject_cast<QLineEdit*>(now);
		const bool allow = (le != nullptr && !le->isReadOnly() && le->isEnabled());
		wasmBridgeSetTextInputActive(allow);
	});
#endif

	installEventFilter(this);
}




MainWindow::~MainWindow()
{
	for( PluginView *view : m_tools )
	{
		delete view->model();
		delete view;
	}
	// TODO: Close tools
	// dependencies are such that the editors must be destroyed BEFORE Song is deletect in Engine::destroy
	//   see issue #2015 on github
	delete getGUI()->automationEditor();
	delete getGUI()->pianoRoll();
	delete getGUI()->songEditor();
	// destroy engine which will do further cleanups etc.
	Engine::destroy();
}




void MainWindow::finalize()
{
	resetWindowTitle();
	setWindowIcon( embed::getIconPixmap( "icon_small" ) );

	auto addAction = [this](QMenu* menu, std::string_view icon, const QString& text,
		const QKeySequence& shortcut, auto(MainWindow::* slot)()) -> QAction*
	{
#if (QT_VERSION >= QT_VERSION_CHECK(6, 3, 0))
		return menu->addAction(embed::getIconPixmap(icon), text, shortcut, this, slot);
#else
		return menu->addAction(embed::getIconPixmap(icon), text, this, slot, shortcut);
#endif
	};

	// project-popup-menu
	auto project_menu = new QMenu(this);
	project_menu->setTitle(tr("&File"));
#if !(defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI))
	menuBar()->addMenu( project_menu )->setText( tr( "&File" ) );
#endif

	addAction(project_menu, "project_new", tr("&New"),
		QKeySequence::New, &MainWindow::createNewProject);

	auto templates_menu = new TemplatesMenu( this );
	project_menu->addMenu(templates_menu);

	addAction(project_menu, "project_open", tr("&Open..."),
		QKeySequence::Open, &MainWindow::openProject);

#ifdef __EMSCRIPTEN__
	project_menu->addAction(embed::getIconPixmap("project_open"), tr("Open from Google Drive..."),
		this, []() { wasmBridgeTriggerDriveOpen(); });
#endif

	project_menu->addMenu(new RecentProjectsMenu(this));

	addAction(project_menu, "project_save", tr("&Save"),
		QKeySequence::Save, &MainWindow::saveProject);

#ifdef __EMSCRIPTEN__
	project_menu->addAction(embed::getIconPixmap("project_save"), tr("Save to Google Drive"),
		this, []() { wasmBridgeTriggerDriveSave(); });
#endif

	addAction(project_menu, "project_save", tr("Save &As..."),
		keySequence(Qt::CTRL, Qt::SHIFT, Qt::Key_S), &MainWindow::saveProjectAs);

	addAction(project_menu, "project_save", tr("Save as New &Version"),
		keySequence(Qt::CTRL, Qt::ALT, Qt::Key_S), &MainWindow::saveProjectAsNewVersion);

	project_menu->addAction(embed::getIconPixmap("project_save"), tr("Save as default template"),
		this, &MainWindow::saveProjectAsDefaultTemplate);

	project_menu->addSeparator();

	project_menu->addAction(embed::getIconPixmap("project_import"), tr("Import..."),
		this, &MainWindow::onImportProject);

	addAction(project_menu, "project_export", tr("E&xport..."),
		keySequence(Qt::CTRL, Qt::Key_E), &MainWindow::onExportProject);

	addAction(project_menu, "project_export", tr("Export &Tracks..."),
		keySequence(Qt::CTRL, Qt::SHIFT, Qt::Key_E), &MainWindow::onExportProjectTracks);

	addAction(project_menu, "midi_file", tr("Export &MIDI..."),
		keySequence(Qt::CTRL, Qt::Key_M), &MainWindow::onExportProjectMidi);

	project_menu->addSeparator();

	project_menu->addAction(embed::getIconPixmap("exit"), tr("&Quit"),
		qApp, SLOT(closeAllWindows()))->setShortcut(keySequence(Qt::CTRL, Qt::Key_Q));

	auto edit_menu = new QMenu(this);
	edit_menu->setTitle(tr("&Edit"));
#if !(defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI))
	menuBar()->addMenu( edit_menu )->setText( tr( "&Edit" ) );
#endif

	m_undoAction = addAction(edit_menu, "edit_undo", tr("Undo"),
		QKeySequence::Undo, &MainWindow::undo);

	m_redoAction = addAction(edit_menu, "edit_redo", tr("Redo"),
		QKeySequence::Redo, &MainWindow::redo);

	m_undoAction->setShortcutContext(Qt::ApplicationShortcut);
	m_redoAction->setShortcutContext(Qt::ApplicationShortcut);

	edit_menu->addSeparator();
	edit_menu->addAction(embed::getIconPixmap("microtuner"), tr("Scales and keymaps"),
		this, SLOT(toggleMicrotunerWin()));
	edit_menu->addAction(embed::getIconPixmap("setup_general"), tr("Settings"),
		this, SLOT(showSettingsDialog()));

	connect(edit_menu, SIGNAL(aboutToShow()), this, SLOT(updateUndoRedoButtons()));

	m_viewMenu = new QMenu( this );
	m_viewMenu->setTitle(tr("&View"));
#if !(defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI))
	menuBar()->addMenu( m_viewMenu )->setText( tr( "&View" ) );
#endif
	connect( m_viewMenu, SIGNAL(aboutToShow()),
		 this, SLOT(updateViewMenu()));
	connect( m_viewMenu, SIGNAL(triggered(QAction*)), this,
		SLOT(updateConfig(QAction*)));
	updateViewMenu();


	m_toolsMenu = new QMenu( this );
	m_toolsMenu->setTitle(tr("&Tools"));
	for( const Plugin::Descriptor* desc : getPluginFactory()->descriptors(Plugin::Type::Tool) )
	{
		m_toolsMenu->addAction( desc->logo->pixmap(), desc->displayName );
		m_tools.push_back( ToolPlugin::instantiate( desc->name, /*this*/nullptr )
						   ->createView(this) );
	}
	if( !m_toolsMenu->isEmpty() )
	{
#if !(defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI))
		menuBar()->addMenu( m_toolsMenu )->setText( tr( "&Tools" ) );
#endif
		connect( m_toolsMenu, SIGNAL(triggered(QAction*)),
					this, SLOT(showTool(QAction*)));
	}


	// help-popup-menu
	auto help_menu = new QMenu(this);
	help_menu->setTitle(tr("&Help"));
#if !(defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI))
	menuBar()->addMenu( help_menu )->setText( tr( "&Help" ) );
#endif
	// May use offline help
	if( true )
	{
		help_menu->addAction( embed::getIconPixmap( "help" ),
						tr( "Online Help" ),
						this, SLOT(browseHelp()));
	}
	else
	{
		help_menu->addAction( embed::getIconPixmap( "help" ),
							tr( "Help" ),
							this, SLOT(help()));
	}

	help_menu->addSeparator();
	help_menu->addAction( embed::getIconPixmap( "icon_small" ), tr( "About" ),
				  this, SLOT(aboutLMMS()));

#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	// Hide native menu bar and mount sleek single-row compact top bar
	menuBar()->hide();
	menuBar()->setMaximumHeight(0);

	auto topLayout = new QHBoxLayout(m_toolBar);
	topLayout->setContentsMargins(8, 5, 8, 5);
	topLayout->setSpacing(5);

	auto menuBtn = new QToolButton(m_toolBar);
	menuBtn->setText(QStringLiteral("\u2630"));
	menuBtn->setToolTip(tr("Menu"));
	menuBtn->setPopupMode(QToolButton::InstantPopup);
	auto rootMenu = new QMenu(menuBtn);
	rootMenu->addMenu(project_menu);
	rootMenu->addMenu(edit_menu);
	rootMenu->addMenu(m_viewMenu);
	if (!m_toolsMenu->isEmpty()) { rootMenu->addMenu(m_toolsMenu); }
	rootMenu->addMenu(help_menu);
	menuBtn->setMenu(rootMenu);
	menuBtn->setFixedSize(32, 30);
	menuBtn->setFocusPolicy(Qt::NoFocus);

	m_browserDrawerBtn = new QPushButton(tr("Browser"), m_toolBar);
	m_browserDrawerBtn->setCheckable(true);
	m_browserDrawerBtn->setFocusPolicy(Qt::NoFocus);
	m_browserDrawerBtn->setToolTip(tr("Show/hide asset browser"));
	connect(m_browserDrawerBtn, &QPushButton::clicked, this, [this]() {
		toggleSlideOverDrawer(DrawerPage::Assets);
	});

	m_rackDrawerBtn = new QPushButton(tr("Rack"), m_toolBar);
	m_rackDrawerBtn->setCheckable(true);
	m_rackDrawerBtn->setFocusPolicy(Qt::NoFocus);
	m_rackDrawerBtn->setToolTip(tr("Show/hide controller rack"));
	connect(m_rackDrawerBtn, &QPushButton::clicked, this, [this]() {
		toggleSlideOverDrawer(DrawerPage::ControllerRack);
	});

	auto makeTabBtn = [this](const QString& label, const QString& tip, WorkspaceTab tab) {
		auto* btn = new QPushButton(label, m_toolBar);
		btn->setCheckable(true);
		btn->setFocusPolicy(Qt::NoFocus);
		btn->setToolTip(tip);
		connect(btn, &QPushButton::clicked, this, [this, tab]() {
			activateWorkspaceTab(tab);
		});
		return btn;
	};
	m_tabSongBtn = makeTabBtn(tr("Song"), tr("Song Editor"), WorkspaceTab::Song);
	m_tabPatternBtn = makeTabBtn(tr("Pattern"), tr("Pattern Editor"), WorkspaceTab::Pattern);
	m_tabPianoBtn = makeTabBtn(tr("Piano"), tr("Piano Roll"), WorkspaceTab::Piano);
	m_tabMixerBtn = makeTabBtn(tr("Mixer"), tr("Mixer"), WorkspaceTab::Mixer);
	m_tabAutoBtn = makeTabBtn(tr("Auto"), tr("Automation Editor"), WorkspaceTab::Automation);

	m_compactPlayBtn = new QPushButton(QStringLiteral("\u25B6"), m_toolBar);
	m_compactPlayBtn->setObjectName("playBtn");
	m_compactPlayBtn->setFocusPolicy(Qt::NoFocus);
	m_compactPlayBtn->setFixedSize(34, 30);
	m_compactPlayBtn->setToolTip(tr("Play / Pause"));
	connect(m_compactPlayBtn, &QPushButton::clicked, this, &MainWindow::onCompactPlayClicked);

	m_compactStopBtn = new QPushButton(QStringLiteral("\u25A0"), m_toolBar);
	m_compactStopBtn->setFocusPolicy(Qt::NoFocus);
	m_compactStopBtn->setFixedSize(30, 30);
	m_compactStopBtn->setToolTip(tr("Stop"));
	connect(m_compactStopBtn, &QPushButton::clicked, this, &MainWindow::onCompactStopClicked);

	m_compactRecSnapBtn = new QPushButton(QStringLiteral("\u25CF Rec+Snap"), m_toolBar);
	m_compactRecSnapBtn->setObjectName("recSnapBtn");
	m_compactRecSnapBtn->setCheckable(true);
	m_compactRecSnapBtn->setFocusPolicy(Qt::NoFocus);
	m_compactRecSnapBtn->setToolTip(tr("Live quantized overdub recording"));
	connect(m_compactRecSnapBtn, &QPushButton::toggled, this, &MainWindow::onCompactRecSnapToggled);

	m_compactSnapCombo = new QComboBox(m_toolBar);
	m_compactSnapCombo->addItem("1/4", 4);
	m_compactSnapCombo->addItem("1/8", 8);
	m_compactSnapCombo->addItem("1/16", 16);
	m_compactSnapCombo->addItem("1/32", 32);
	m_compactSnapCombo->setCurrentIndex(2); // 1/16 default
	m_compactSnapCombo->setFixedWidth(58);
	m_compactSnapCombo->setFocusPolicy(Qt::NoFocus);
	m_compactSnapCombo->setToolTip(tr("Record auto-snap grid"));
	connect(m_compactSnapCombo, qOverload<int>(&QComboBox::currentIndexChanged),
		this, &MainWindow::onCompactSnapChanged);

	m_metronomeToggle = new ToolButton(
		embed::getIconPixmap("metronome"),
		tr("Metronome"),
		this, SLOT(onToggleMetronome()),
		m_toolBar);
	m_metronomeToggle->setCheckable(true);
	m_metronomeToggle->setChecked(Engine::getSong()->metronome().active());
	m_metronomeToggle->setFocusPolicy(Qt::NoFocus);
	m_metronomeToggle->setFixedSize(30, 30);

	m_compactCountInBtn = new QPushButton(tr("1-Bar"), m_toolBar);
	m_compactCountInBtn->setCheckable(true);
	m_compactCountInBtn->setFocusPolicy(Qt::NoFocus);
	m_compactCountInBtn->setToolTip(tr("Toggle 1-bar count-in before recording"));
	connect(m_compactCountInBtn, &QPushButton::toggled, this, &MainWindow::onCompactCountInToggled);

	m_compactTempoBtn = new QPushButton(tr("%1 BPM").arg(Engine::getSong()->getTempo()), m_toolBar);
	m_compactTempoBtn->setObjectName("tempoBtn");
	m_compactTempoBtn->setFocusPolicy(Qt::NoFocus);
	m_compactTempoBtn->setFixedHeight(30);
	m_compactTempoBtn->setMinimumWidth(74);
	m_compactTempoBtn->setToolTip(tr("Tempo (BPM)"));
	connect(m_compactTempoBtn, &QPushButton::clicked, this, []() {
		wasmBridgeOpenTempoPopover(static_cast<int>(Engine::getSong()->getTempo()));
	});
	connect(&Engine::getSong()->tempoModel(), &IntModel::dataChanged, this, [this]() {
		if (m_compactTempoBtn)
		{
			m_compactTempoBtn->setText(tr("%1 BPM").arg(Engine::getSong()->getTempo()));
		}
		wasmBridgeNotifyState();
	});

	m_compactKeysBtn = new QPushButton(tr("Keys"), m_toolBar);
	m_compactKeysBtn->setFocusPolicy(Qt::NoFocus);
	m_compactKeysBtn->setToolTip(tr("Toggle on-screen touch piano"));
	connect(m_compactKeysBtn, &QPushButton::clicked, this, []() { wasmBridgeTogglePiano(); });

	m_compactDriveSaveBtn = new QPushButton(tr("Drive \u2191"), m_toolBar);
	m_compactDriveSaveBtn->setObjectName("driveSaveBtn");
	m_compactDriveSaveBtn->setFocusPolicy(Qt::NoFocus);
	m_compactDriveSaveBtn->setToolTip(tr("Save to Google Drive"));
	connect(m_compactDriveSaveBtn, &QPushButton::clicked, this, []() { wasmBridgeTriggerDriveSave(); });

	m_compactDriveOpenBtn = new QPushButton(tr("Drive \u2193"), m_toolBar);
	m_compactDriveOpenBtn->setObjectName("driveOpenBtn");
	m_compactDriveOpenBtn->setFocusPolicy(Qt::NoFocus);
	m_compactDriveOpenBtn->setToolTip(tr("Open from Google Drive"));
	connect(m_compactDriveOpenBtn, &QPushButton::clicked, this, []() { wasmBridgeTriggerDriveOpen(); });

	topLayout->addWidget(menuBtn);
	topLayout->addWidget(m_browserDrawerBtn);
	topLayout->addWidget(m_rackDrawerBtn);
	topLayout->addSpacing(4);
	topLayout->addWidget(m_tabSongBtn);
	topLayout->addWidget(m_tabPatternBtn);
	topLayout->addWidget(m_tabPianoBtn);
	topLayout->addWidget(m_tabMixerBtn);
	topLayout->addWidget(m_tabAutoBtn);
	topLayout->addStretch(1);
	topLayout->addWidget(m_compactPlayBtn);
	topLayout->addWidget(m_compactStopBtn);
	topLayout->addWidget(m_compactRecSnapBtn);
	topLayout->addWidget(m_compactSnapCombo);
	topLayout->addWidget(m_metronomeToggle);
	topLayout->addWidget(m_compactCountInBtn);
	topLayout->addWidget(m_compactTempoBtn);
	topLayout->addStretch(1);
	topLayout->addWidget(m_compactKeysBtn);
	topLayout->addWidget(m_compactDriveSaveBtn);
	topLayout->addWidget(m_compactDriveOpenBtn);

	ConfigManager::inst()->setValue("app", "configured", "1");

	// Reparent Controller Rack into slide-over drawer page
	if (auto* rack = getGUI()->getControllerRackView())
	{
		if (auto* oldSub = qobject_cast<SubWindow*>(rack->parentWidget()))
		{
			oldSub->hide();
			oldSub->setWidget(nullptr);
			m_workspace->removeSubWindow(oldSub);
			oldSub->deleteLater();
		}
		rack->setParent(m_drawerRackPage);
		rack->setMinimumWidth(0);
		rack->setMaximumWidth(QWIDGETSIZE_MAX);
		m_drawerRackPage->layout()->addWidget(rack);
		rack->show();
	}

	// Add editor subwindows and relax layout constraints so maximized tabs fit any viewport
	addWindowedWidget(getGUI()->automationEditor());
	addWindowedWidget(getGUI()->patternEditor());
	addWindowedWidget(getGUI()->pianoRoll());
	addWindowedWidget(getGUI()->songEditor());

	for (QWidget* primary : {
		static_cast<QWidget*>(getGUI()->songEditor()),
		static_cast<QWidget*>(getGUI()->patternEditor()),
		static_cast<QWidget*>(getGUI()->pianoRoll()),
		static_cast<QWidget*>(getGUI()->mixerView()),
		static_cast<QWidget*>(getGUI()->automationEditor()) })
	{
		if (auto* subWin = qobject_cast<SubWindow*>(primary->parentWidget()))
		{
			if (subWin->layout())
			{
				subWin->layout()->setSizeConstraint(QLayout::SetNoConstraint);
			}
			subWin->setMinimumSize(0, 0);
			subWin->hide();
		}
	}

	for (const QMdiSubWindow* subWindow : workspace()->subWindowList())
	{
		connect(subWindow, SIGNAL(windowStateChanged(Qt::WindowStates,Qt::WindowStates)), this, SLOT(resetWindowTitle()));
	}

	connect(getGUI()->pianoRoll(), &PianoRollWindow::recordSnapStateChanged, this, &MainWindow::syncCompactToolbarState);
	connect(getGUI()->pianoRoll(), &PianoRollWindow::currentMidiClipChanged, this, &MainWindow::syncCompactToolbarState);
	connect(Engine::getSong(), &Song::playbackStateChanged, this, [this]() {
		syncCompactToolbarState();
		wasmBridgeNotifyState();
	});
	connect(Engine::getSong(), &Song::projectLoaded, this, [this]() {
		syncCompactToolbarState();
		wasmBridgeNotifyState();
	});

	activateWorkspaceTab(WorkspaceTab::Song);
	syncCompactToolbarState();
	layoutSlideOverDrawer();
	wasmBridgeSetReady(true);
	QTimer::singleShot(150, this, []() { wasmBridgeNotifyState(); });
#else
	// create tool-buttons
	auto project_new = new ToolButton(
		embed::getIconPixmap("project_new"), tr("Create new project"), this, SLOT(createNewProject()), m_toolBar);

	auto project_new_from_template = new ToolButton(embed::getIconPixmap("project_new_from_template"),
		tr("Create new project from template"), this, SLOT(emptySlot()), m_toolBar);
	project_new_from_template->setMenu( templates_menu );
	project_new_from_template->setPopupMode( ToolButton::InstantPopup );

	auto project_open = new ToolButton(
		embed::getIconPixmap("project_open"), tr("Open existing project"), this, SLOT(openProject()), m_toolBar);

	auto project_open_recent = new ToolButton(embed::getIconPixmap("project_open_recent"),
		tr("Recently opened projects"), this, SLOT(emptySlot()), m_toolBar);
	project_open_recent->setMenu( new RecentProjectsMenu(this) );
	project_open_recent->setPopupMode( ToolButton::InstantPopup );

	auto project_save = new ToolButton(
		embed::getIconPixmap("project_save"), tr("Save current project"), this, SLOT(saveProject()), m_toolBar);

	auto project_export = new ToolButton(
		embed::getIconPixmap("project_export"), tr("Export current project"), this, SLOT(onExportProject()), m_toolBar);

	m_metronomeToggle = new ToolButton(
				embed::getIconPixmap( "metronome" ),
				tr( "Metronome" ),
				this, SLOT(onToggleMetronome()),
							m_toolBar );
	m_metronomeToggle->setCheckable(true);
	m_metronomeToggle->setChecked(Engine::getSong()->metronome().active());

	m_toolBarLayout->setColumnMinimumWidth( 0, 5 );
	m_toolBarLayout->addWidget( project_new, 0, 1 );
	m_toolBarLayout->addWidget( project_new_from_template, 0, 2 );
	m_toolBarLayout->addWidget( project_open, 0, 3 );
	m_toolBarLayout->addWidget( project_open_recent, 0, 4 );
	m_toolBarLayout->addWidget( project_save, 0, 5 );
	m_toolBarLayout->addWidget( project_export, 0, 6 );
	m_toolBarLayout->addWidget( m_metronomeToggle, 0, 7 );


	// window-toolbar
	auto song_editor_window = new ToolButton(embed::getIconPixmap("songeditor"), tr("Song Editor") + " (Ctrl+1)", this,
		SLOT(toggleSongEditorWin()), m_toolBar);
	song_editor_window->setShortcut(keySequence(Qt::CTRL, Qt::Key_1));

	auto pattern_editor_window = new ToolButton(embed::getIconPixmap("pattern_track_btn"),
		tr("Pattern Editor") + " (Ctrl+2)", this, SLOT(togglePatternEditorWin()), m_toolBar);
	pattern_editor_window->setShortcut(keySequence(Qt::CTRL, Qt::Key_2));

	auto piano_roll_window = new ToolButton(
		embed::getIconPixmap("piano"), tr("Piano Roll") + " (Ctrl+3)", this, SLOT(togglePianoRollWin()), m_toolBar);
	piano_roll_window->setShortcut(keySequence(Qt::CTRL, Qt::Key_3));

	auto automation_editor_window = new ToolButton(embed::getIconPixmap("automation"),
		tr("Automation Editor") + " (Ctrl+4)", this, SLOT(toggleAutomationEditorWin()), m_toolBar);
	automation_editor_window->setShortcut(keySequence(Qt::CTRL, Qt::Key_4));

	auto mixer_window = new ToolButton(
		embed::getIconPixmap("mixer"), tr("Mixer") + " (Ctrl+5)", this, SLOT(toggleMixerWin()), m_toolBar);
	mixer_window->setShortcut(keySequence(Qt::CTRL, Qt::Key_5));

	auto controllers_window = new ToolButton(embed::getIconPixmap("controller"),
		tr("Show/hide controller rack") + " (Ctrl+6)", this, SLOT(toggleControllerRack()), m_toolBar);
	controllers_window->setShortcut(keySequence(Qt::CTRL, Qt::Key_6));

	auto project_notes_window = new ToolButton(embed::getIconPixmap("project_notes"),
		tr("Show/hide project notes") + " (Ctrl+7)", this, SLOT(toggleProjectNotesWin()), m_toolBar);
	project_notes_window->setShortcut(keySequence(Qt::CTRL, Qt::Key_7));

	m_toolBarLayout->addWidget( song_editor_window, 1, 1 );
	m_toolBarLayout->addWidget( pattern_editor_window, 1, 2 );
	m_toolBarLayout->addWidget( piano_roll_window, 1, 3 );
	m_toolBarLayout->addWidget( automation_editor_window, 1, 4 );
	m_toolBarLayout->addWidget( mixer_window, 1, 5 );
	m_toolBarLayout->addWidget( controllers_window, 1, 6 );
	m_toolBarLayout->addWidget( project_notes_window, 1, 7 );
	m_toolBarLayout->setColumnStretch( 100, 1 );

#ifdef __EMSCRIPTEN__
	// Avoid blocking nested exec() dialogs during startup in single-threaded WASM.
	ConfigManager::inst()->setValue("app", "configured", "1");
#else
	// setup-dialog opened before?
	if( !ConfigManager::inst()->value( "app", "configured" ).toInt() )
	{
		ConfigManager::inst()->setValue( "app", "configured", "1" );
		// no, so show it that user can setup everything
		SetupDialog sd;
		sd.exec();
	}
	// look whether the audio engine failed to start the audio device selected by the
	// user and is using AudioDummy as a fallback
	// or the audio device is set to invalid one
	else if( Engine::audioEngine()->audioDevStartFailed() || !AudioEngine::isAudioDevNameValid(
		ConfigManager::inst()->value( "audioengine", "audiodev" ) ) )
	{
		QMessageBox::critical(nullptr, "Audio device setup failed",
			tr("Failed to setup audio device for playback. Try adjusting your audio device settings (e.g. the sample rate), then restart LMMS."));

		// if so, offer the audio settings section of the setup dialog
		SetupDialog sd( SetupDialog::ConfigTab::AudioSettings );
		sd.exec();
	}
#endif

	// Add editor subwindows
	addWindowedWidget(getGUI()->automationEditor());
	addWindowedWidget(getGUI()->patternEditor());
	addWindowedWidget(getGUI()->pianoRoll());
	addWindowedWidget(getGUI()->songEditor());

	getGUI()->automationEditor()->parentWidget()->hide();
	getGUI()->patternEditor()->parentWidget()->move(610, 5);
	getGUI()->patternEditor()->parentWidget()->hide();
	getGUI()->pianoRoll()->parentWidget()->move(5, 5);
	getGUI()->pianoRoll()->parentWidget()->hide();
	getGUI()->songEditor()->parentWidget()->move(5, 5);
	getGUI()->songEditor()->parentWidget()->show();

	// reset window title every time we change the state of a subwindow to show the correct title
	for( const QMdiSubWindow * subWindow : workspace()->subWindowList() )
	{
		connect( subWindow, SIGNAL(windowStateChanged(Qt::WindowStates,Qt::WindowStates)), this, SLOT(resetWindowTitle()));
	}
#endif
}


int MainWindow::addWidgetToToolBar( QWidget * _w, int _row, int _col )
{
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	Q_UNUSED(_row);
	Q_UNUSED(_col);
	if (_w && m_hiddenToolbarContainer)
	{
		_w->setParent(m_hiddenToolbarContainer);
		_w->hide();
	}
	return 0;
#else
	int col = ( _col == -1 ) ? m_toolBarLayout->columnCount() + 7 : _col;
	if( _w->height() > 32 || _row == -1 )
	{
		m_toolBarLayout->addWidget( _w, 0, col, 2, 1 );
	}
	else
	{
		m_toolBarLayout->addWidget( _w, _row, col );
	}
	return( col );
#endif
}




void MainWindow::addSpacingToToolBar( int _size )
{
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	Q_UNUSED(_size);
#else
	m_toolBarLayout->setColumnMinimumWidth( m_toolBarLayout->columnCount() +
								7, _size );
#endif
}




SubWindow* MainWindow::addWindowedWidget(QWidget *w, Qt::WindowFlags windowFlags)
{
	// wrap the widget in our own *custom* window that patches some errors in QMdiSubWindow
	auto win = new SubWindow(m_workspace->viewport(), windowFlags);
	connect(this, &MainWindow::detachAllSubWindows, win, &SubWindow::setDetached);
	win->setWidget(w);

	if (w)
	{
		// TODO: somehow make this work on any setWidget
		connect(w, &QWidget::destroyed, win, &SubWindow::deleteLater);

		if (w->sizeHint().isValid())
		{
			auto titleBarHeight = win->titleBarHeight();
			auto frameWidth = win->frameWidth();
			QSize delta(2* frameWidth, titleBarHeight + frameWidth);
			win->resize(delta + w->sizeHint());
		}
	}

	m_workspace->addSubWindow(win);
	return win;
}



void MainWindow::setAllSubWindowsDetached(bool detached)
{
	emit detachAllSubWindows(detached);
}


void MainWindow::resetWindowTitle()
{
	QString title(tr( "Untitled" ));

	if( Engine::getSong()->projectFileName() != "" )
	{
		title = QFileInfo( Engine::getSong()->projectFileName()
							).completeBaseName();
	}

	if( Engine::getSong()->isModified() )
	{
		title += '*';
	}

	if( getSession() == SessionState::Recover )
	{
		title += " - " + tr( "Recover session. Please save your work!" );
	}

	setWindowTitle( title + " - " + tr( "LMMS %1" ).arg( LMMS_VERSION ) );
}




bool MainWindow::mayChangeProject(bool stopPlayback)
{
	if( stopPlayback )
	{
		Engine::getSong()->stop();
	}

#ifdef __EMSCRIPTEN__
	return true;
#endif

	if( !Engine::getSong()->isModified() && getSession() != SessionState::Recover )
	{
		return( true );
	}

	// Separate message strings for modified and recovered files
	QString messageTitleRecovered = tr( "Recovered project not saved" );
	QString messageRecovered = tr( "This project was recovered from the "
					"previous session. It is currently "
					"unsaved and will be lost if you don't "
					"save it. Do you want to save it now?" );

	QString messageTitleUnsaved = tr( "Project not saved" );
	QString messageUnsaved = tr( "The current project was modified since "
					"last saving. Do you want to save it "
								"now?" );

	const auto& title = getSession() == SessionState::Recover
		? messageTitleRecovered
		: messageTitleUnsaved;

	const auto& text = getSession() == SessionState::Recover
		? messageRecovered
		: messageUnsaved;

	const auto buttons = QMessageBox::Save
		| QMessageBox::Discard
		| QMessageBox::Cancel;

	auto mb = QMessageBox{QMessageBox::Question, title, text, buttons, this};
	int answer = mb.exec();

	if( answer == QMessageBox::Save )
	{
		return( saveProject() );
	}
	else if( answer == QMessageBox::Discard )
	{
		if( getSession() == SessionState::Recover )
		{
			sessionCleanup();
		}
		return( true );
	}

	return( false );
}




void MainWindow::clearKeyModifiers()
{
	m_keyMods.m_ctrl = false;
	m_keyMods.m_shift = false;
	m_keyMods.m_alt = false;
}




void MainWindow::saveWidgetState(QWidget* w, QDomElement& de)
{
	// TODO: Only use one of these
	auto win = qobject_cast<SubWindow*>(w);
	if (!win)
	{
		// Fall back on parent
		win = qobject_cast<SubWindow*>(w->parentWidget());
		if (!win)
		{
			// Still could not find the window - soft fail
			return;
		}
	}

	de.setAttribute("visible", bool{win->widget() && win->widget()->isVisible()});
	de.setAttribute("maximized", win->isMaximized());

	QRect normalGeometry = win->getTrueNormalGeometry();
	de.setAttribute("x", normalGeometry.x());
	de.setAttribute("y", normalGeometry.y() );
	de.setAttribute("width", normalGeometry.width());
	de.setAttribute("height", normalGeometry.height());
}

void MainWindow::restoreWidgetState(QWidget* w, const QDomElement& de)
{
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	if (getGUI() && getGUI()->mainWindow() && getGUI()->mainWindow()->isPrimaryTabbedWindow(w))
	{
		return;
	}
#endif
	// TODO: Only use one of these
	auto win = qobject_cast<SubWindow*>(w);
	if (!win)
	{
		// Fall back on parent
		win = qobject_cast<SubWindow*>(w->parentWidget());

		// Still could not find the window - soft fail
		if (!win) { return; }
	}

	const auto normalGeometry = QRect{
		de.attribute("x").toInt(),
		de.attribute("y").toInt(),
		de.attribute("width").toInt(),
		de.attribute("height").toInt(),
	};

	// First restore the window, as attempting to resize a maximized window can cause graphical glitches.
	win->setWindowState(win->windowState() & ~(Qt::WindowMaximized | Qt::WindowMinimized));

	// Then resize it. `QWidget::setGeometry` adjusts the size if it is invalid / under the minimum size.
	win->setGeometry(normalGeometry);

	// Set the window to its correct "maximized?" state.
	auto winState = win->windowState();
	winState.setFlag(Qt::WindowMaximized, de.attribute("maximized").toInt());
	win->setWindowState(winState);

	if (const auto visible = de.attribute("visible"); !visible.isEmpty())
	{
		win->setVisible(visible.toInt());
	}
}

void MainWindow::emptySlot()
{
}



void MainWindow::createNewProject()
{
	if( mayChangeProject(true) )
	{
		Engine::getSong()->createNewProject();
	}
}




void MainWindow::openProject()
{
	if( mayChangeProject(false) )
	{
		FileDialog ofd( this, tr( "Open Project" ), "", tr( "LMMS (*.mmp *.mmpz)" ) );

		ofd.setDirectory( ConfigManager::inst()->userProjectsDir() );
		ofd.setFileMode( FileDialog::ExistingFiles );
		if( ofd.exec () == QDialog::Accepted &&
						!ofd.selectedFiles().isEmpty() )
		{
			Song *song = Engine::getSong();

			song->stop();
			setCursor( Qt::WaitCursor );
			song->loadProject( ofd.selectedFiles()[0] );
			setCursor( Qt::ArrowCursor );
		}
	}
}




bool MainWindow::saveProject()
{
	if( Engine::getSong()->projectFileName() == "" )
	{
		return( saveProjectAs() );
	}
	else if( this->guiSaveProject() )
	{
		if( getSession() == SessionState::Recover )
		{
			sessionCleanup();
		}
		return true;
	}
	return false;
}




bool MainWindow::saveProjectAs()
{
	bool useMmpz = (ConfigManager::inst()->value("app", "nommpz").toInt() == 0);

	auto optionsWidget = new SaveOptionsWidget(Engine::getSong()->getSaveOptions());

	QString sfdSaveTypes = QString();
	{
		QString mmpz = tr("LMMS Project") + " (*.mmpz);;";
		QString mmp = tr("LMMS Uncompressed Project") + " (*.mmp);;";

		if (useMmpz) // Default to compressed
		{
			sfdSaveTypes += mmpz + mmp;
		}
		else
		{
			sfdSaveTypes += mmp + mmpz;
		}

		sfdSaveTypes += tr("LMMS Project Template") + " (*.mpt)";
	}

	VersionedSaveDialog sfd(this, optionsWidget, tr("Save Project"), "", sfdSaveTypes);

	QString f = Engine::getSong()->projectFileName();
	if( f != "" )
	{
		sfd.setDirectory( QFileInfo( f ).absolutePath() );
		sfd.selectFile( QFileInfo( f ).fileName() );
	}
	else
	{
		sfd.setDirectory( ConfigManager::inst()->userProjectsDir() );
	}

	// Don't write over file with suffix if no suffix is provided.
	QString suffix = useMmpz ? "mmpz" : "mmp";
	sfd.setDefaultSuffix( suffix );

	if( sfd.exec () == FileDialog::Accepted &&
		!sfd.selectedFiles().isEmpty() && sfd.selectedFiles()[0] != "" )
	{
		QString fname = sfd.selectedFiles()[0] ;
		if( sfd.selectedNameFilter().contains( "(*.mpt)" ) )
		{
			// Remove the default suffix
			fname.remove( "." + suffix );
			if( !sfd.selectedFiles()[0].endsWith( ".mpt" ) )
			{
				if( VersionedSaveDialog::fileExistsQuery( fname + ".mpt",
						tr( "Save project template" ) ) )
				{
					fname += ".mpt";
				}
			}
		}
		if( this->guiSaveProjectAs( fname ) )
		{
			if( getSession() == SessionState::Recover )
			{
				sessionCleanup();
			}
			return true;
		}
	}
	return false;
}




bool MainWindow::saveProjectAsNewVersion()
{
	QString fileName = Engine::getSong()->projectFileName();
	if( fileName == "" )
	{
		return saveProjectAs();
	}
	else
	{
		do 		VersionedSaveDialog::changeFileNameVersion( fileName, true );
		while 	( QFile( fileName ).exists() );

		return this->guiSaveProjectAs( fileName );
	}
}




void MainWindow::saveProjectAsDefaultTemplate()
{
	QString defaultTemplate = ConfigManager::inst()->userTemplateDir() + "default.mpt";

	QFileInfo fileInfo(defaultTemplate);
	if (fileInfo.exists())
	{
		if (QMessageBox::warning(this,
					 tr("Overwrite default template?"),
					 tr("This will overwrite your current default template."),
					 QMessageBox::Ok,
					 QMessageBox::Cancel) != QMessageBox::Ok)
		{
			return;
		}
	}

	Engine::getSong()->saveProjectFile( defaultTemplate );
}




void MainWindow::showSettingsDialog()
{
	SetupDialog sd;
	sd.exec();
}




void MainWindow::aboutLMMS()
{
	AboutDialog(this).exec();
}




void MainWindow::help()
{
	QMessageBox::information( this, tr( "Help not available" ),
				  tr( "Currently there's no help "
						  "available in LMMS.\n"
						  "Please visit "
						  "http://lmms.sf.net/wiki "
						  "for documentation on LMMS." ),
				  QMessageBox::Ok );
}




void MainWindow::toggleWindow( QWidget *window, bool forceShow )
{
	// All "windows" should be inside a SubWindow, because the use of activeSubWindow() depends on it
	auto parent = dynamic_cast<QMdiSubWindow*>(window->parentWidget());
	if (parent == nullptr) { return; }

	if( forceShow ||
		m_workspace->activeSubWindow() != parent ||
		parent->isHidden() )
	{
		parent->show();
		window->show();
		if (window->isEnabled()) { window->setFocus(); }
		else { m_workspace->setActiveSubWindow(parent); }
	}
	else
	{
		parent->hide();
		refocus();
	}
}



void MainWindow::toggleFullscreen()
{
	if ( !isFullScreen() )
	{
		maximized = isMaximized();
		showFullScreen();
	}
	else
	{
		maximized ? showMaximized() : showNormal();
	}
}



/*
 * When an editor window with focus is toggled off, attempt to set focus
 * to the next visible editor window, or if none are visible, set focus
 * to the parent window.
 */
void MainWindow::refocus()
{
	const auto gui = getGUI();

	// Attempt to set the focus on the first of these editors that is not hidden...
	for (auto editorParent : { gui->songEditor()->parentWidget(), gui->patternEditor()->parentWidget(),
		gui->pianoRoll()->parentWidget(), gui->automationEditor()->parentWidget() })
	{
		if (!editorParent->isHidden())
		{
			editorParent->setFocus();
			return;
		}
	}

	// ... otherwise set the focus on the main window.
	this->setFocus();
}




void MainWindow::togglePatternEditorWin( bool forceShow )
{
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	Q_UNUSED(forceShow);
	activateWorkspaceTab(WorkspaceTab::Pattern);
#else
	toggleWindow( getGUI()->patternEditor(), forceShow );
#endif
}




void MainWindow::toggleSongEditorWin()
{
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	activateWorkspaceTab(WorkspaceTab::Song);
#else
	toggleWindow( getGUI()->songEditor() );
#endif
}




void MainWindow::toggleProjectNotesWin()
{
	toggleWindow( getGUI()->getProjectNotes() );
}




void MainWindow::togglePianoRollWin()
{
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	activateWorkspaceTab(WorkspaceTab::Piano);
#else
	toggleWindow( getGUI()->pianoRoll() );
#endif
}




void MainWindow::toggleAutomationEditorWin()
{
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	activateWorkspaceTab(WorkspaceTab::Automation);
#else
	toggleWindow( getGUI()->automationEditor() );
#endif
}




void MainWindow::toggleMixerWin()
{
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	activateWorkspaceTab(WorkspaceTab::Mixer);
#else
	toggleWindow( getGUI()->mixerView() );
#endif
}



void MainWindow::toggleMicrotunerWin()
{
	toggleWindow( getGUI()->getMicrotunerConfig() );
}




void MainWindow::updateViewMenu()
{
	m_viewMenu->clear();
	// TODO: get current visibility for these and indicate in menu?
	// Not that it's straight visible <-> invisible, more like
	// not on top -> top <-> invisible
	m_viewMenu->addAction(embed::getIconPixmap( "songeditor" ),
			      tr( "Song Editor" ) + "\tCtrl+1",
			      this, SLOT(toggleSongEditorWin())
		);
	m_viewMenu->addAction(embed::getIconPixmap("pattern_track"),
					tr("Pattern Editor") + "\tCtrl+2",
					this, SLOT(togglePatternEditorWin())
		);
	m_viewMenu->addAction(embed::getIconPixmap( "piano" ),
			      tr( "Piano Roll" ) + "\tCtrl+3",
			      this, SLOT(togglePianoRollWin())
		);
	m_viewMenu->addAction(embed::getIconPixmap( "automation" ),
			      tr( "Automation Editor" ) + "\tCtrl+4",
			      this,
			      SLOT(toggleAutomationEditorWin())
		);
	m_viewMenu->addAction(embed::getIconPixmap( "mixer" ),
			      tr( "Mixer" ) + "\tCtrl+5",
			      this, SLOT(toggleMixerWin())
		);
	m_viewMenu->addAction(embed::getIconPixmap( "controller" ),
			      tr( "Controller Rack" ) + "\tCtrl+6",
			      this, SLOT(toggleControllerRack())
		);
	m_viewMenu->addAction(embed::getIconPixmap( "project_notes" ),
			      tr( "Project Notes" ) + "\tCtrl+7",
			      this, SLOT(toggleProjectNotesWin())
		);

	m_viewMenu->addSeparator();
	
	m_viewMenu->addAction(embed::getIconPixmap( "fullscreen" ),
				tr( "Fullscreen" ) + "\tF11",
				this, SLOT(toggleFullscreen())
		);

	m_viewMenu->addSeparator();

	auto detachAllAction = m_viewMenu->addAction(embed::getIconPixmap("detach"),
		tr("Detach all subwindows"),
		this, [this](){ setAllSubWindowsDetached(true); },
		QKeySequence{Qt::CTRL | Qt::SHIFT | Qt::Key_D}
	);
	auto attachAllAction = m_viewMenu->addAction(embed::getIconPixmap("detach"),
		tr("Attach all subwindows"),
		this, [this](){ setAllSubWindowsDetached(false); },
		QKeySequence{Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_D}
	);

	detachAllAction->setShortcutContext(Qt::ApplicationShortcut);
	attachAllAction->setShortcutContext(Qt::ApplicationShortcut);

	m_viewMenu->addSeparator();

	// Here we should put all look&feel -stuff from configmanager
	// that is safe to change on the fly. There is probably some
	// more elegant way to do this.
	auto qa = new QAction(tr("Smooth scroll"), this);
	qa->setData("smoothscroll");
	qa->setCheckable( true );
	qa->setChecked( ConfigManager::inst()->value( "ui", "smoothscroll" ).toInt() );
	m_viewMenu->addAction(qa);

	// Not yet.
	/* qa = new QAction(tr( "One instrument track window" ), this);
	qa->setData("oneinstrument");
	qa->setCheckable( true );
	qa->setChecked( ConfigManager::inst()->value( "ui", "oneinstrumenttrackwindow" ).toInt() );
	m_viewMenu->addAction(qa);
	*/

	qa = new QAction(tr( "Enable note labels in piano roll" ), this);
	qa->setData("printnotelabels");
	qa->setCheckable( true );
	qa->setChecked( ConfigManager::inst()->value( "ui", "printnotelabels" ).toInt() );
	m_viewMenu->addAction(qa);

}




void MainWindow::updateConfig( QAction * _who )
{
	QString tag = _who->data().toString();
	bool checked = _who->isChecked();

	if (tag == "tooltips")
	{
		ConfigManager::inst()->setValue( "tooltips", "disabled",
						 QString::number(!checked) );

		if (checked) { qApp->removeEventFilter(this); }
		else { qApp->installEventFilter(this); }

	}
	else if ( tag == "smoothscroll" )
	{
		ConfigManager::inst()->setValue( "ui", "smoothscroll",
						 QString::number(checked) );
	}
	else if ( tag == "oneinstrument" )
	{
		ConfigManager::inst()->setValue( "ui", "oneinstrumenttrackwindow",
						 QString::number(checked) );
	}
	else if ( tag == "printnotelabels" )
	{
		ConfigManager::inst()->setValue( "ui", "printnotelabels",
						 QString::number(checked) );
	}
}



void MainWindow::onToggleMetronome()
{
	Engine::getSong()->metronome().setActive(m_metronomeToggle->isChecked());
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	wasmBridgeNotifyState();
#endif
}




void MainWindow::toggleControllerRack()
{
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	toggleSlideOverDrawer(DrawerPage::ControllerRack);
#else
	toggleWindow( getGUI()->getControllerRackView() );
#endif
}




void MainWindow::updatePlayPauseIcons()
{
	getGUI()->songEditor()->setPauseIcon( false );
	getGUI()->automationEditor()->setPauseIcon( false );
	getGUI()->patternEditor()->setPauseIcon( false );
	getGUI()->pianoRoll()->setPauseIcon( false );

	if( Engine::getSong()->isPlaying() )
	{
		switch( Engine::getSong()->playMode() )
		{
			case Song::PlayMode::Song:
				getGUI()->songEditor()->setPauseIcon( true );
				break;

			case Song::PlayMode::AutomationClip:
				getGUI()->automationEditor()->setPauseIcon( true );
				break;

			case Song::PlayMode::Pattern:
				getGUI()->patternEditor()->setPauseIcon( true );
				break;

			case Song::PlayMode::MidiClip:
				getGUI()->pianoRoll()->setPauseIcon( true );
				break;

			default:
				break;
		}
	}
}


void MainWindow::updateUndoRedoButtons()
{
	// when the edit menu is shown, grey out the undo/redo buttons if there's nothing to undo/redo
	// else, un-grey them
	m_undoAction->setEnabled(Engine::projectJournal()->canUndo());
	m_redoAction->setEnabled(Engine::projectJournal()->canRedo());
}



void MainWindow::undo()
{
	Engine::projectJournal()->undo();
}




void MainWindow::redo()
{
	Engine::projectJournal()->redo();
}




void MainWindow::closeEvent( QCloseEvent * _ce )
{
#ifdef __EMSCRIPTEN__
	_ce->ignore();
	return;
#endif
	if( mayChangeProject(true) )
	{
		// delete recovery file
		if( ConfigManager::inst()->
				value( "ui", "enableautosave" ).toInt() )
		{
			sessionCleanup();
			_ce->accept();
		}
	}
	else
	{
		_ce->ignore();
	}
}




void MainWindow::sessionCleanup()
{
	// delete recover session files
	QFile::remove( ConfigManager::inst()->recoveryFile() );
	setSession( SessionState::Normal );
}




bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	if (watched == m_drawerScrim && event->type() == QEvent::MouseButtonPress)
	{
		closeSlideOverDrawer();
		return true;
	}
	if (watched == m_workspaceHost && event->type() == QEvent::Resize)
	{
		layoutSlideOverDrawer();
	}

	// Suppress all synthesized/stray mouse events during 2-finger pan/zoom and
	// while transitioning 2 -> 1 fingers until all fingers lift.
	if (m_suppressTouchMouseUntilAllUp)
	{
		switch (event->type())
		{
		case QEvent::MouseButtonPress:
		case QEvent::MouseMove:
		case QEvent::MouseButtonRelease:
		case QEvent::MouseButtonDblClick:
			return true;
		default:
			break;
		}
	}
	else if (event->type() == QEvent::MouseButtonPress)
	{
		// Snapshot MixerView fader/knob value so a 2nd finger within 160ms rolls it back cleanly.
		if (auto* w = qobject_cast<QWidget*>(watched))
		{
			if (auto* gui = getGUI())
			{
				if (auto* mv = gui->mixerView(); mv && mv->isVisible() && (w == mv || mv->isAncestorOf(w)))
				{
					QWidget* cur = w;
					while (cur && cur != mv)
					{
						if (auto* amv = dynamic_cast<AutomatableModelView*>(cur))
						{
							if (auto* model = amv->modelUntyped())
							{
								mv->recordTouchModelPress(model);
							}
							break;
						}
						cur = cur->parentWidget();
					}
				}
			}
		}
	}

	// Intercept raw QTouchEvents at QWindow level so 2-finger pan+zoom works
	// everywhere — even when fingers land on child clips, tracks, faders, or knobs.
	if (watched && watched->isWindowType())
	{
		switch (event->type())
		{
		case QEvent::TouchBegin:
		case QEvent::TouchUpdate:
		case QEvent::TouchEnd:
		case QEvent::TouchCancel:
			if (handleGlobalTouchEvent(static_cast<QTouchEvent*>(event)))
			{
				return true;
			}
			break;
		default:
			break;
		}
	}
#endif

	const auto isWinDeactivate = [](QEvent* event) -> bool
	{
		if (event->type() == QEvent::WindowDeactivate) { return true; }

		if (event->type() == QEvent::FocusOut)
		{
			auto* fe = static_cast<QFocusEvent*>(event);
			switch (fe->reason())
			{
			case Qt::ActiveWindowFocusReason: [[fallthrough]];
			case Qt::PopupFocusReason: [[fallthrough]];
			case Qt::OtherFocusReason:
				return true;
			default:
				break;
			}
		}

		return false;
	};

	// Clear modifiers when the window has been unfocused (install event filter on the window itself)
	if (dynamic_cast<MainWindow*>(watched) != nullptr && isWinDeactivate(event))
	{
		clearKeyModifiers();
		return QObject::eventFilter(watched, event);
	}

	// Block tooltips globally when disabled in config
	if (event->type() == QEvent::ToolTip && ConfigManager::inst()->value("tooltips", "disabled").toInt())
	{
		return true;
	}

	return QObject::eventFilter(watched, event);
}


#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
void MainWindow::resolveTouchTargetAt(const QPoint& globalPos, TouchTargetKind& outKind, QWidget*& outWidget)
{
	outKind = TouchTargetKind::None;
	outWidget = nullptr;

	QWidget* hit = QApplication::widgetAt(globalPos);
	if (!hit) { return; }

	// Ignore gestures that start over toolbar, slide-over drawer, or menus.
	for (QWidget* cur = hit; cur != nullptr; cur = cur->parentWidget())
	{
		if (cur == m_drawerPanel || cur == m_drawerScrim || cur == m_toolBar || qobject_cast<QMenu*>(cur))
		{
			return;
		}
	}

	auto* gui = getGUI();
	if (!gui) { return; }

	auto checkTarget = [&](QWidget* candidate, TouchTargetKind kind) -> bool {
		if (candidate && candidate->isVisible() && (hit == candidate || candidate->isAncestorOf(hit)))
		{
			outKind = kind;
			outWidget = candidate;
			return true;
		}
		return false;
	};

	if (auto* prw = gui->pianoRoll(); prw && checkTarget(prw->currentEditor(), TouchTargetKind::PianoRoll)) { return; }
	if (auto* sew = gui->songEditor(); sew && checkTarget(sew->m_editor, TouchTargetKind::SongEditor)) { return; }
	if (auto* pew = gui->patternEditor(); pew && checkTarget(pew->m_editor, TouchTargetKind::PatternEditor)) { return; }
	if (auto* aew = gui->automationEditor(); aew && checkTarget(aew->m_editor, TouchTargetKind::AutomationEditor)) { return; }
	if (auto* mv = gui->mixerView(); mv && checkTarget(mv, TouchTargetKind::MixerView)) { return; }
}

void MainWindow::dispatchEndTwoFingerTouch()
{
	if (!m_touchTargetWidget)
	{
		m_touchTargetKind = TouchTargetKind::None;
		return;
	}
	switch (m_touchTargetKind)
	{
	case TouchTargetKind::PianoRoll:
		static_cast<PianoRoll*>(m_touchTargetWidget.data())->endTwoFingerTouch();
		break;
	case TouchTargetKind::SongEditor:
		static_cast<SongEditor*>(m_touchTargetWidget.data())->endTwoFingerTouch();
		break;
	case TouchTargetKind::PatternEditor:
		static_cast<PatternEditor*>(m_touchTargetWidget.data())->endTwoFingerTouch();
		break;
	case TouchTargetKind::AutomationEditor:
		static_cast<AutomationEditor*>(m_touchTargetWidget.data())->endTwoFingerTouch();
		break;
	case TouchTargetKind::MixerView:
		static_cast<MixerView*>(m_touchTargetWidget.data())->endTwoFingerTouch();
		break;
	default:
		break;
	}
}

bool MainWindow::handleGlobalTouchEvent(QTouchEvent* te)
{
	if (!te) { return false; }

	QList<QPointF> activePts;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
	for (const auto& pt : te->points())
	{
		if (pt.state() != QEventPoint::Released)
		{
			activePts.push_back(pt.globalPosition());
		}
	}
#else
	for (const auto& pt : te->touchPoints())
	{
		if (pt.state() != Qt::TouchPointReleased)
		{
			activePts.push_back(pt.screenPos());
		}
	}
#endif

	const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
	const auto type = te->type();

	if (type == QEvent::TouchBegin && activePts.size() == 1)
	{
		m_suppressTouchMouseUntilAllUp = false;
		m_twoFingerActive = false;
		m_touchTargetKind = TouchTargetKind::None;
		m_touchTargetWidget = nullptr;
		m_touchSingleDownMs = nowMs;
		return false;
	}

	if ((type == QEvent::TouchBegin || type == QEvent::TouchUpdate) && activePts.size() >= 2)
	{
		const QPointF p0Global = activePts.at(0);
		const QPointF p1Global = activePts.at(1);
		const QPointF midGlobal = (p0Global + p1Global) * 0.5;

		if (!m_twoFingerActive)
		{
			TouchTargetKind kind = TouchTargetKind::None;
			QWidget* target = nullptr;
			resolveTouchTargetAt(midGlobal.toPoint(), kind, target);
			if (!target)
			{
				resolveTouchTargetAt(p0Global.toPoint(), kind, target);
			}
			if (!target)
			{
				return false;
			}

			m_touchTargetKind = kind;
			m_touchTargetWidget = target;
			m_twoFingerActive = true;
			m_suppressTouchMouseUntilAllUp = true;

			if (QWidget* grabber = QWidget::mouseGrabber())
			{
				grabber->releaseMouse();
			}

			const bool allowRollback = (m_touchSingleDownMs > 0) && ((nowMs - m_touchSingleDownMs) <= 160);
			const QPointF p0Local = target->mapFromGlobal(p0Global);
			const QPointF p1Local = target->mapFromGlobal(p1Global);

			switch (m_touchTargetKind)
			{
			case TouchTargetKind::PianoRoll:
				static_cast<PianoRoll*>(target)->beginTwoFingerTouch(p0Local, p1Local, allowRollback);
				break;
			case TouchTargetKind::SongEditor:
				static_cast<SongEditor*>(target)->beginTwoFingerTouch(p0Local, p1Local, allowRollback);
				break;
			case TouchTargetKind::PatternEditor:
				static_cast<PatternEditor*>(target)->beginTwoFingerTouch(p0Local, p1Local, allowRollback);
				break;
			case TouchTargetKind::AutomationEditor:
				static_cast<AutomationEditor*>(target)->beginTwoFingerTouch(p0Local, p1Local, allowRollback);
				break;
			case TouchTargetKind::MixerView:
				static_cast<MixerView*>(target)->beginTwoFingerTouch(p0Local, p1Local, allowRollback);
				break;
			default:
				break;
			}
			te->accept();
			return true;
		}

		if (m_touchTargetWidget)
		{
			const QPointF p0Local = m_touchTargetWidget->mapFromGlobal(p0Global);
			const QPointF p1Local = m_touchTargetWidget->mapFromGlobal(p1Global);
			switch (m_touchTargetKind)
			{
			case TouchTargetKind::PianoRoll:
				static_cast<PianoRoll*>(m_touchTargetWidget.data())->updateTwoFingerTouch(p0Local, p1Local);
				break;
			case TouchTargetKind::SongEditor:
				static_cast<SongEditor*>(m_touchTargetWidget.data())->updateTwoFingerTouch(p0Local, p1Local);
				break;
			case TouchTargetKind::PatternEditor:
				static_cast<PatternEditor*>(m_touchTargetWidget.data())->updateTwoFingerTouch(p0Local, p1Local);
				break;
			case TouchTargetKind::AutomationEditor:
				static_cast<AutomationEditor*>(m_touchTargetWidget.data())->updateTwoFingerTouch(p0Local, p1Local);
				break;
			case TouchTargetKind::MixerView:
				static_cast<MixerView*>(m_touchTargetWidget.data())->updateTwoFingerTouch(p0Local, p1Local);
				break;
			default:
				break;
			}
			te->accept();
			return true;
		}
		return false;
	}

	if (type == QEvent::TouchUpdate && activePts.size() == 1 && m_suppressTouchMouseUntilAllUp)
	{
		if (m_twoFingerActive)
		{
			dispatchEndTwoFingerTouch();
			m_twoFingerActive = false;
		}
		te->accept();
		return true;
	}

	if (type == QEvent::TouchEnd || type == QEvent::TouchCancel || activePts.isEmpty())
	{
		if (m_twoFingerActive)
		{
			dispatchEndTwoFingerTouch();
			m_twoFingerActive = false;
		}
		m_touchTargetKind = TouchTargetKind::None;
		m_touchTargetWidget = nullptr;

		if (m_suppressTouchMouseUntilAllUp)
		{
			// Let Qt's internal synthesized mouse state reset while our mouse filter swallows cleanup events.
			te->ignore();
			QTimer::singleShot(0, this, [this]() {
				if (!m_twoFingerActive)
				{
					m_suppressTouchMouseUntilAllUp = false;
				}
			});
		}
		return false;
	}

	return false;
}
void MainWindow::resizeEvent(QResizeEvent* event)
{
	QMainWindow::resizeEvent(event);
	layoutSlideOverDrawer();
}

void MainWindow::layoutSlideOverDrawer()
{
	if (!m_workspaceHost || !m_drawerScrim || !m_drawerPanel) { return; }
	const QRect hostRect = m_workspaceHost->rect();
	m_drawerScrim->setGeometry(hostRect);
	const int drawerW = qBound(300, hostRect.width() * 34 / 100, 400);
	m_drawerPanel->setGeometry(0, 0, drawerW, hostRect.height());
	if (m_drawerPanel->isVisible())
	{
		m_drawerScrim->raise();
		m_drawerPanel->raise();
	}
}

void MainWindow::toggleSlideOverDrawer(DrawerPage page)
{
	if (!m_drawerPanel || !m_drawerScrim || !m_drawerStack) { return; }
	if (m_drawerPanel->isVisible() && m_activeDrawerPage == page)
	{
		closeSlideOverDrawer();
		return;
	}
	m_activeDrawerPage = page;
	const bool isAssets = (page == DrawerPage::Assets);
	m_drawerStack->setCurrentIndex(isAssets ? 0 : 1);
	if (m_drawerTabAssetsBtn) { m_drawerTabAssetsBtn->setChecked(isAssets); }
	if (m_drawerTabRackBtn) { m_drawerTabRackBtn->setChecked(!isAssets); }
	if (m_browserDrawerBtn) { m_browserDrawerBtn->setChecked(isAssets); }
	if (m_rackDrawerBtn) { m_rackDrawerBtn->setChecked(!isAssets); }
	if (isAssets && m_sideBar) { m_sideBar->ensureActiveTab(); }
	layoutSlideOverDrawer();
	m_drawerScrim->show();
	m_drawerPanel->show();
	m_drawerScrim->raise();
	m_drawerPanel->raise();
}

void MainWindow::closeSlideOverDrawer()
{
	if (m_drawerPanel) { m_drawerPanel->hide(); }
	if (m_drawerScrim) { m_drawerScrim->hide(); }
	if (m_browserDrawerBtn) { m_browserDrawerBtn->setChecked(false); }
	if (m_rackDrawerBtn) { m_rackDrawerBtn->setChecked(false); }
}

bool MainWindow::isPrimaryTabbedWindow(const QWidget* w) const
{
	if (!w || !getGUI()) { return false; }
	const QWidget* inner = w;
	if (const auto* sw = qobject_cast<const SubWindow*>(w))
	{
		inner = sw->widget();
	}
	return inner == getGUI()->songEditor()
		|| inner == getGUI()->patternEditor()
		|| inner == getGUI()->pianoRoll()
		|| inner == getGUI()->mixerView()
		|| inner == getGUI()->automationEditor();
}

void MainWindow::activateWorkspaceTab(WorkspaceTab tab)
{
	auto* gui = getGUI();
	if (!gui || !m_workspace) { return; }

	QWidget* targetWidget = nullptr;
	switch (tab)
	{
		case WorkspaceTab::Song: targetWidget = gui->songEditor(); break;
		case WorkspaceTab::Pattern: targetWidget = gui->patternEditor(); break;
		case WorkspaceTab::Piano: targetWidget = gui->pianoRoll(); break;
		case WorkspaceTab::Mixer: targetWidget = gui->mixerView(); break;
		case WorkspaceTab::Automation: targetWidget = gui->automationEditor(); break;
	}
	if (!targetWidget) { return; }

	QWidget* const primaryWidgets[] = {
		gui->songEditor(),
		gui->patternEditor(),
		gui->pianoRoll(),
		gui->mixerView(),
		gui->automationEditor()
	};

	SubWindow* targetSub = qobject_cast<SubWindow*>(targetWidget->parentWidget());
	for (QWidget* pw : primaryWidgets)
	{
		if (!pw || pw == targetWidget) { continue; }
		if (auto* sub = qobject_cast<SubWindow*>(pw->parentWidget()))
		{
			sub->hide();
		}
	}

	if (targetSub)
	{
		targetSub->show();
		targetSub->showMaximized();
		m_workspace->setActiveSubWindow(targetSub);
	}
	targetWidget->show();

	closeSlideOverDrawer();
	m_activeTab = tab;

	const struct { QPushButton* btn; WorkspaceTab tab; } tabButtons[] = {
		{ m_tabSongBtn, WorkspaceTab::Song },
		{ m_tabPatternBtn, WorkspaceTab::Pattern },
		{ m_tabPianoBtn, WorkspaceTab::Piano },
		{ m_tabMixerBtn, WorkspaceTab::Mixer },
		{ m_tabAutoBtn, WorkspaceTab::Automation }
	};
	for (const auto& entry : tabButtons)
	{
		if (entry.btn)
		{
			const QSignalBlocker blocker(entry.btn);
			entry.btn->setChecked(entry.tab == tab);
		}
	}
}

void MainWindow::syncCompactToolbarState()
{
	auto* song = Engine::getSong();
	auto* gui = getGUI();
	if (!song || !gui) { return; }
	auto* prw = gui->pianoRoll();

	if (m_compactPlayBtn)
	{
		const bool playing = song->isPlaying();
		m_compactPlayBtn->setText(playing ? QStringLiteral("\u23F8") : QStringLiteral("\u25B6"));
		if (m_compactPlayBtn->property("playing").toBool() != playing)
		{
			m_compactPlayBtn->setProperty("playing", playing);
			m_compactPlayBtn->style()->unpolish(m_compactPlayBtn);
			m_compactPlayBtn->style()->polish(m_compactPlayBtn);
		}
	}

	if (m_compactRecSnapBtn && prw)
	{
		const QSignalBlocker blocker(m_compactRecSnapBtn);
		const bool armed = prw->isRecordSnapEnabled();
		m_compactRecSnapBtn->setChecked(armed || prw->isCountingIn() || prw->isRecording());
		if (prw->isCountingIn())
		{
			m_compactRecSnapBtn->setText(tr("\u25CF Count: %1").arg(prw->countInRemainingBeats()));
		}
		else if (prw->isRecording())
		{
			m_compactRecSnapBtn->setText(tr("\u25CF REC"));
		}
		else
		{
			m_compactRecSnapBtn->setText(tr("\u25CF Rec+Snap"));
		}
	}

	if (m_compactSnapCombo && prw)
	{
		const QSignalBlocker blocker(m_compactSnapCombo);
		const int idx = m_compactSnapCombo->findData(prw->recordSnapDiv());
		if (idx >= 0) { m_compactSnapCombo->setCurrentIndex(idx); }
	}

	if (m_metronomeToggle)
	{
		const QSignalBlocker blocker(m_metronomeToggle);
		m_metronomeToggle->setChecked(song->metronome().active());
	}

	if (m_compactCountInBtn && prw)
	{
		const QSignalBlocker blocker(m_compactCountInBtn);
		m_compactCountInBtn->setChecked(prw->isCountInEnabled());
	}

	if (m_compactTempoBtn)
	{
		m_compactTempoBtn->setText(tr("%1 BPM").arg(song->getTempo()));
	}
}

void MainWindow::onCompactPlayClicked()
{
	auto* song = Engine::getSong();
	auto* gui = getGUI();
	if (!song || !gui) { return; }
	auto* prw = gui->pianoRoll();

	if (prw && prw->isCountingIn())
	{
		onCompactStopClicked();
		return;
	}

	if (song->isPlaying())
	{
		if (prw && prw->isRecording())
		{
			onCompactStopClicked();
			return;
		}
		song->togglePause();
	}
	else if (prw && prw->isRecordSnapEnabled())
	{
		prw->startRecordSnapPlayback();
	}
	else
	{
		song->playSong();
	}

	syncCompactToolbarState();
	wasmBridgeNotifyState();
}

void MainWindow::onCompactStopClicked()
{
	if (auto* gui = getGUI())
	{
		if (auto* prw = gui->pianoRoll())
		{
			prw->stop();
		}
		else if (auto* song = Engine::getSong())
		{
			song->stop();
		}
	}
	else if (auto* song = Engine::getSong())
	{
		song->stop();
	}
	syncCompactToolbarState();
	wasmBridgeNotifyState();
}

void MainWindow::onCompactRecSnapToggled(bool checked)
{
	if (auto* gui = getGUI())
	{
		if (auto* prw = gui->pianoRoll())
		{
			prw->setRecordSnapEnabled(checked);
		}
	}
	syncCompactToolbarState();
	wasmBridgeNotifyState();
}

void MainWindow::onCompactSnapChanged(int index)
{
	if (!m_compactSnapCombo) { return; }
	const int denom = m_compactSnapCombo->itemData(index).toInt();
	if (auto* gui = getGUI())
	{
		if (auto* prw = gui->pianoRoll())
		{
			prw->setRecordSnapDiv(denom);
		}
	}
	wasmBridgeNotifyState();
}

void MainWindow::onCompactCountInToggled(bool checked)
{
	if (auto* gui = getGUI())
	{
		if (auto* prw = gui->pianoRoll())
		{
			prw->setCountInEnabled(checked);
		}
	}
	syncCompactToolbarState();
	wasmBridgeNotifyState();
}
#endif




void MainWindow::keyPressEvent( QKeyEvent * _ke )
{
	switch( _ke->key() )
	{
		case Qt::Key_Control: m_keyMods.m_ctrl = true; break;
		case Qt::Key_Shift: m_keyMods.m_shift = true; break;
		case Qt::Key_Alt: m_keyMods.m_alt = true; break;
		case Qt::Key_Space:
		{
			if (Editor::lastPlayedEditor() != nullptr)
			{
				if (m_keyMods.m_shift) { Editor::lastPlayedEditor()->togglePause(); }
				else { Editor::lastPlayedEditor()->togglePlayStop(); }
			}
			break;
		}
		default:
		{
			InstrumentTrackWindow * w =
						InstrumentTrackView::topLevelInstrumentTrackWindow();
			if( w )
			{
				w->pianoView()->keyPressEvent( _ke );
			}
			if( !_ke->isAccepted() )
			{
				QMainWindow::keyPressEvent( _ke );
			}
		}
	}
}




void MainWindow::keyReleaseEvent( QKeyEvent * _ke )
{
	switch( _ke->key() )
	{
		case Qt::Key_Control: m_keyMods.m_ctrl = false; break;
		case Qt::Key_Shift: m_keyMods.m_shift = false; break;
		case Qt::Key_Alt: m_keyMods.m_alt = false; break;
		default:
			if( InstrumentTrackView::topLevelInstrumentTrackWindow() )
			{
				InstrumentTrackView::topLevelInstrumentTrackWindow()->
					pianoView()->keyReleaseEvent( _ke );
			}
			if( !_ke->isAccepted() )
			{
				QMainWindow::keyReleaseEvent( _ke );
			}
	}
}




void MainWindow::timerEvent( QTimerEvent * _te)
{
	emit periodicUpdate();
}





void MainWindow::showTool( QAction * _idx )
{
	PluginView * p = m_tools[m_toolsMenu->actions().indexOf( _idx )];
	p->show();
	p->parentWidget()->show();
	p->setFocus();
}




void MainWindow::browseHelp()
{
	// file:// alternative for offline help
	QString url = "https://lmms.io/documentation/";
	QDesktopServices::openUrl( url );
	// TODO: Handle error
}




void MainWindow::autoSave()
{
	if( !Engine::getSong()->isExporting() &&
		!Engine::getSong()->isLoadingProject() &&
		!RemotePluginBase::isMainThreadWaiting() &&
		!QApplication::mouseButtons() &&
		( ConfigManager::inst()->value( "ui",
				"enablerunningautosave" ).toInt() ||
			! Engine::getSong()->isPlaying() ) )
	{
		Engine::getSong()->saveProjectFile(ConfigManager::inst()->recoveryFile());
		autoSaveTimerReset();  // Reset timer
	}
	else
	{
		// try again in 10 seconds
		if( getAutoSaveTimerInterval() != m_autoSaveShortTime )
		{
			autoSaveTimerReset( m_autoSaveShortTime );
		}
	}
}

void MainWindow::onExportProjectMidi()
{
	FileDialog efd( this );

	efd.setFileMode( FileDialog::AnyFile );

	QStringList types;
	types << tr("MIDI File (*.mid)");
	efd.setNameFilters( types );
	QString base_filename;
	QString const & projectFileName = Engine::getSong()->projectFileName();
	if( !projectFileName.isEmpty() )
	{
		efd.setDirectory( QFileInfo( projectFileName ).absolutePath() );
		base_filename = QFileInfo( projectFileName ).completeBaseName();
	}
	else
	{
		efd.setDirectory( ConfigManager::inst()->userProjectsDir() );
		base_filename = tr( "untitled" );
	}
	efd.selectFile( base_filename + ".mid" );
	efd.setDefaultSuffix( "mid");
	efd.setWindowTitle( tr( "Select file for project-export..." ) );

	efd.setAcceptMode( FileDialog::AcceptSave );


	if( efd.exec() == QDialog::Accepted && !efd.selectedFiles().isEmpty() && !efd.selectedFiles()[0].isEmpty() )
	{
		const QString suffix = ".mid";

		QString export_filename = efd.selectedFiles()[0];
		if (!export_filename.endsWith(suffix)) export_filename += suffix;

		Engine::getSong()->exportProjectMidi(PathUtil::stringToPath(export_filename));
	}
}

void MainWindow::exportProject(bool multiExport)
{
	QString const & projectFileName = Engine::getSong()->projectFileName();

	FileDialog efd( getGUI()->mainWindow() );

	if ( multiExport )
	{
		efd.setFileMode( FileDialog::Directory);
		efd.setWindowTitle( tr( "Select directory for writing exported tracks..." ) );
		if( !projectFileName.isEmpty() )
		{
			efd.setDirectory( QFileInfo( projectFileName ).absolutePath() );
		}
	}
	else
	{
		efd.setFileMode( FileDialog::AnyFile );
		int idx = 0;
		QStringList types;
		while( ProjectRenderer::fileEncodeDevices[idx].m_fileFormat != ProjectRenderer::ExportFileFormat::Count)
		{
			if(ProjectRenderer::fileEncodeDevices[idx].isAvailable()) {
				types << tr(ProjectRenderer::fileEncodeDevices[idx].m_description);
			}
			++idx;
		}
		efd.setNameFilters( types );
		QString baseFilename;
		if( !projectFileName.isEmpty() )
		{
			efd.setDirectory( QFileInfo( projectFileName ).absolutePath() );
			baseFilename = QFileInfo( projectFileName ).completeBaseName();
		}
		else
		{
			efd.setDirectory( ConfigManager::inst()->userProjectsDir() );
			baseFilename = tr( "untitled" );
		}
		efd.selectFile( baseFilename + ProjectRenderer::fileEncodeDevices[0].m_extension );
		efd.setWindowTitle( tr( "Select file for project-export..." ) );
	}

	QString suffix = "wav";
	efd.setDefaultSuffix( suffix );
	efd.setAcceptMode( FileDialog::AcceptSave );

	if( efd.exec() == QDialog::Accepted && !efd.selectedFiles().isEmpty() &&
					 !efd.selectedFiles()[0].isEmpty() )
	{

		QString exportFileName = efd.selectedFiles()[0];
		if ( !multiExport )
		{
			int stx = efd.selectedNameFilter().indexOf( "(*." );
			int etx = efd.selectedNameFilter().indexOf( ")" );

			if ( stx > 0 && etx > stx )
			{
				// Get first extension from selected dropdown.
				// i.e. ".wav" from "WAV-File (*.wav), Dummy-File (*.dum)"
				suffix = efd.selectedNameFilter().mid( stx + 2, etx - stx - 2 ).split( " " )[0].trimmed();

				Qt::CaseSensitivity cs = Qt::CaseSensitive;
#if defined(LMMS_BUILD_APPLE) || defined(LMMS_BUILD_WIN32)
				cs = Qt::CaseInsensitive;
#endif
				exportFileName.remove( "." + suffix, cs );
				if ( efd.selectedFiles()[0].endsWith( suffix ) )
				{
					if( VersionedSaveDialog::fileExistsQuery( exportFileName + suffix,
							tr( "Save project" ) ) )
					{
						exportFileName += suffix;
					}
				}
			}
		}

		ExportProjectDialog epd(exportFileName,
			multiExport ? ExportProjectDialog::Mode::ExportTracks : ExportProjectDialog::Mode::ExportProject,
			getGUI()->mainWindow());
		epd.exec();
	}
}

void MainWindow::handleSaveResult(QString const & filename, bool songSavedSuccessfully)
{
	if (songSavedSuccessfully)
	{
		TextFloat::displayMessage( tr( "Project saved" ), tr( "The project %1 is now saved.").arg( filename ),
				embed::getIconPixmap( "project_save", 24, 24 ), 2000 );
		ConfigManager::inst()->addRecentlyOpenedProject(filename);
		resetWindowTitle();
	}
	else
	{
		TextFloat::displayMessage( tr( "Project NOT saved." ), tr( "The project %1 was not saved!" ).arg(filename),
				embed::getIconPixmap( "error" ), 4000 );
	}
}

bool MainWindow::guiSaveProject()
{
	Song * song = Engine::getSong();
	bool const songSaveResult = song->guiSaveProject();
	handleSaveResult(song->projectFileName(), songSaveResult);

	return songSaveResult;
}

bool MainWindow::guiSaveProjectAs( const QString & filename )
{
	Song * song = Engine::getSong();
	bool const songSaveResult = song->guiSaveProjectAs(filename);
	handleSaveResult(filename, songSaveResult);

	return songSaveResult;
}

void MainWindow::onExportProject()
{
	this->exportProject();
}

void MainWindow::onExportProjectTracks()
{
	this->exportProject(true);
}

void MainWindow::onImportProject()
{
	Song * song = Engine::getSong();

	if (song)
	{
		FileDialog ofd( nullptr, tr( "Import file" ),
				ConfigManager::inst()->userProjectsDir(),
				tr("MIDI sequences") +
				" (*.mid *.midi *.rmi);;" +
				tr("Hydrogen projects") +
				" (*.h2song);;" +
				tr("All file types") +
				" (*.*)");

		ofd.setFileMode( FileDialog::ExistingFiles );
		if( ofd.exec () == QDialog::Accepted && !ofd.selectedFiles().isEmpty() )
		{
			ImportFilter::import( ofd.selectedFiles()[0], song );
		}

		song->setLoadOnLaunch(false);
	}
}

void MainWindow::onSongModified()
{
	// Only update the window title if the code is executed from the GUI main thread.
	// The assumption seems to be that the Song can also be set as modified from other
	// threads. This is not a good design! Copied from the original implementation of
	// Song::setModified.
	if(QThread::currentThread() == this->thread())
	{
		this->resetWindowTitle();
	}
}

void MainWindow::onProjectFileNameChanged()
{
	this->resetWindowTitle();
}


MainWindow::MovableQMdiArea::MovableQMdiArea(QWidget* parent) :
	QMdiArea(parent),
	m_isBeingMoved(false),
	m_lastX(0),
	m_lastY(0)
{}

void MainWindow::MovableQMdiArea::mousePressEvent(QMouseEvent* event)
{
	const auto pos = position(event);
	m_lastX = pos.x();
	m_lastY = pos.y();
	m_isBeingMoved = true;
	setCursor(Qt::ClosedHandCursor);
}

void MainWindow::MovableQMdiArea::mouseMoveEvent(QMouseEvent* event)
{
	if (m_isBeingMoved == false) { return; }

	int minXBoundary = window()->width() - 100;
	int maxXBoundary = 100;
	int minYBoundary = window()->height() - 100;
	int maxYBoundary = 100;

	int minX = minXBoundary;
	int maxX = maxXBoundary;
	int minY = minYBoundary;
	int maxY = maxYBoundary;

	auto subWindows = subWindowList();
	for (auto* curWindow : subWindows)
	{
		if (curWindow->isVisible())
		{
			minX = std::min(minX, curWindow->x());
			maxX = std::max(maxX, curWindow->x() + curWindow->width());
			minY = std::min(minY, curWindow->y());
			maxY = std::max(maxY, curWindow->y() + curWindow->height());
		}
	}

	const auto pos = position(event);
	int scrollX = m_lastX - pos.x();
	int scrollY = m_lastY - pos.y();

	scrollX = scrollX < 0 && minX >= minXBoundary ? 0 : scrollX;
	scrollX = scrollX > 0 && maxX <= maxXBoundary ? 0 : scrollX;
	scrollY = scrollY < 0 && minY >= minYBoundary ? 0 : scrollY;
	scrollY = scrollY > 0 && maxY <= maxYBoundary ? 0 : scrollY;

	for (auto* curWindow : subWindows)
	{
		// if widgets are maximized, then they shouldn't be moved
		// moving a maximized window's normalGeometry is not implemented because of difficulties
		if (curWindow->isMaximized() == false)
		{
			curWindow->move(curWindow->x() - scrollX, curWindow->y() - scrollY);
		}
	}

	m_lastX = pos.x();
	m_lastY = pos.y();
}

void MainWindow::MovableQMdiArea::mouseReleaseEvent(QMouseEvent* event)
{
	setCursor(Qt::ArrowCursor);
	m_isBeingMoved = false;
}

} // namespace lmms::gui
