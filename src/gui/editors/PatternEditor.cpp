/*
 * PatternEditor.cpp - basic main-window for editing patterns
 *
 * Copyright (c) 2004-2008 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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

#include "PatternEditor.h"

#include <QAction>
#include <QDomElement>
#include <QVBoxLayout>
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
#include <QScrollBar>
#include <QTouchEvent>
#include "GuiApplication.h"
#include "PianoRoll.h"
#endif

#include "ClipView.h"
#include "ComboBox.h"
#include "DataFile.h"
#include "embed.h"
#include "MainWindow.h"
#include "PatternStore.h"
#include "PatternTrack.h"
#include "Song.h"
#include "StringPairDrag.h"
#include "TimeLineWidget.h"
#include "TrackView.h"

#include "MidiClip.h"


namespace lmms::gui
{


PatternEditor::PatternEditor(PatternStore* ps) :
	TrackContainerView(ps),
	m_ps(ps),
	m_maxClipLength(TimePos::ticksPerBar())
{
	setModel(ps);

	m_timeLine = new TimeLineWidget(trackHeadWidth(), 32, pixelsPerBar(),
		Engine::getSong()->getTimeline(Song::PlayMode::Pattern),
		m_currentPosition, this
	);
	connect(m_timeLine->timeline(), &Timeline::positionChanged, this, &PatternEditor::updatePosition);
	connect(this, &TrackContainerView::trackHeadWidthChanged, m_timeLine, [this](int width){ 
		m_timeLine->setXOffset(width); 
		updatePixelsPerBar();
	});
	static_cast<QVBoxLayout*>(layout())->insertWidget(0, m_timeLine);

	connect(m_ps, &PatternStore::trackUpdated,
		this, &PatternEditor::updateMaxSteps);

	setFocusPolicy(Qt::StrongFocus);
	setFocus();
#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
	setAttribute(Qt::WA_AcceptTouchEvents, true);
#endif
}

#if defined(__EMSCRIPTEN__) || defined(LMMS_TOUCH_UI)
void PatternEditor::recordTouchStepToggle(MidiClip* clip, int step, bool wasPresent, const Note& savedNote)
{
	m_touchStepClip = clip;
	m_touchStepIndex = step;
	m_touchStepWasPresent = wasPresent;
	m_touchSavedStepNote = savedNote;
	m_touchCanRollback = (clip != nullptr && step >= 0);
}

void PatternEditor::beginTwoFingerTouch(const QPointF& p0, const QPointF& p1, bool allowRollback)
{
	if (allowRollback && m_touchCanRollback && m_touchStepClip && m_touchStepIndex >= 0)
	{
		MidiClip* clip = m_touchStepClip.data();
		clip->saveJournallingState(false);
		if (!m_touchStepWasPresent)
		{
			clip->setStep(m_touchStepIndex, false);
		}
		else
		{
			if (Note* restored = clip->addStepNote(m_touchStepIndex))
			{
				restored->setVolume(m_touchSavedStepNote.getVolume());
				restored->setPanning(m_touchSavedStepNote.getPanning());
			}
		}
		clip->restoreJournallingState();
		update();
		if (auto* prw = getGUI()->pianoRoll(); prw && prw->currentMidiClip() == clip)
		{
			prw->update();
		}
	}

	m_touchStepClip = nullptr;
	m_touchStepIndex = -1;
	m_touchCanRollback = false;

	m_twoFingerPanning = true;
	m_touchLastMidpoint = (p0 + p1) * 0.5;
	m_touchHorizAccum = 0.0;
	m_touchVertAccum = 0.0;
}

void PatternEditor::updateTwoFingerTouch(const QPointF& p0, const QPointF& p1)
{
	if (!m_twoFingerPanning) { return; }

	const QPointF mid = (p0 + p1) * 0.5;
	const qreal dx = mid.x() - m_touchLastMidpoint.x();
	const qreal dy = mid.y() - m_touchLastMidpoint.y();
	m_touchLastMidpoint = mid;

	if (auto* hbar = contentWidget()->horizontalScrollBar())
	{
		m_touchHorizAccum += dx;
		const int xStep = static_cast<int>(m_touchHorizAccum);
		if (xStep != 0)
		{
			m_touchHorizAccum -= xStep;
			hbar->setValue(hbar->value() - xStep);
		}
	}

	if (auto* vbar = contentWidget()->verticalScrollBar())
	{
		m_touchVertAccum += dy;
		const int yStep = static_cast<int>(m_touchVertAccum);
		if (yStep != 0)
		{
			m_touchVertAccum -= yStep;
			vbar->setValue(vbar->value() - yStep);
		}
	}
}

void PatternEditor::endTwoFingerTouch()
{
	m_twoFingerPanning = false;
}

bool PatternEditor::event(QEvent* e)
{
	return TrackContainerView::event(e);
}
#endif




void PatternEditor::addSteps()
{
	makeSteps( false );
}

void PatternEditor::cloneSteps()
{
	makeSteps( true );
}




void PatternEditor::removeSteps()
{
	const TrackContainer::TrackList& tl = model()->tracks();

	for (const auto& track : tl)
	{
		if (track->type() == Track::Type::Instrument)
		{
			auto p = static_cast<MidiClip*>(track->getClip(m_ps->currentPattern()));
			p->removeSteps();
		}
	}
	updateMaxSteps();
}




void PatternEditor::addSampleTrack()
{
	(void) Track::create( Track::Type::Sample, model() );
}




void PatternEditor::addAutomationTrack()
{
	(void) Track::create( Track::Type::Automation, model() );
}




void PatternEditor::removeViewsForPattern(int pattern)
{
	for( TrackView* view : trackViews() )
	{
		view->getTrackContentWidget()->removeClipView(pattern);
	}
}



void PatternEditor::saveSettings(QDomDocument& doc, QDomElement& element)
{
	MainWindow::saveWidgetState( parentWidget(), element );
	element.setAttribute("trackheadwidth", trackHeadWidth());
}

void PatternEditor::loadSettings(const QDomElement& element)
{
	MainWindow::restoreWidgetState(parentWidget(), element);
	setTrackHeadWidth(element.attribute("trackheadwidth", QString::number(trackHeadWidth())).toInt());
	updateMaxSteps();
}




void PatternEditor::dropEvent(QDropEvent* de)
{
	QString type = StringPairDrag::decodeKey( de );
	QString value = StringPairDrag::decodeValue( de );

	if( type.left( 6 ) == "track_" )
	{
		DataFile dataFile( value.toUtf8() );
		Track * t = Track::create( dataFile.content().firstChild().toElement(), model() );

		// Ensure pattern clips exist
		bool hasValidPatternClips = false;
		if (t->getClips().size() == static_cast<std::size_t>(m_ps->numOfPatterns()))
		{
			hasValidPatternClips = true;
			for (auto i = std::size_t{0}; i < t->getClips().size(); ++i)
			{
				if (t->getClips()[i]->startPosition() != TimePos(i, 0))
				{
					hasValidPatternClips = false;
					break;
				}
			}
		}
		if (!hasValidPatternClips)
		{
			t->deleteClips();
			t->createClipsForPattern(m_ps->numOfPatterns() - 1);
		}
		m_ps->updateAfterTrackAdd();

		de->accept();
	}
	else
	{
		TrackContainerView::dropEvent( de );
	}
	updateMaxSteps();
}


void PatternEditor::resizeEvent(QResizeEvent* re)
{
	updatePixelsPerBar();
	setMaxTrackHeadWidth(width() - MinPatternWidthPixels - 2 * ClipView::BORDER_WIDTH);
}


void PatternEditor::updatePosition()
{
	//realignTracks();
	for (const auto& trackView : trackViews())
	{
		trackView->update();
	}
	emit positionChanged(m_currentPosition);
}

void PatternEditor::updatePixelsPerBar()
{
	setPixelsPerBar(m_maxClipLength != 0
		? (width() - trackHeadWidth()) * TimePos::ticksPerBar() / m_maxClipLength
		: (width() - trackHeadWidth()));
	m_timeLine->setPixelsPerBar(pixelsPerBar());
}

void PatternEditor::updateMaxSteps()
{
	const TrackContainer::TrackList& tl = model()->tracks();

	m_maxClipLength = 0;
	for (const auto& track : tl)
	{
		auto clip = track->getClip(m_ps->currentPattern());
		if (track->type() == Track::Type::Automation || track->type() == Track::Type::Sample)
		{
			// The length of automation and sample clips is updated to match the pattern length.
			clip->updateLength();
		}
		m_maxClipLength = std::max(m_maxClipLength, static_cast<tick_t>(clip->length()));
	}
	updatePixelsPerBar();
}


void PatternEditor::makeSteps( bool clone )
{
	const TrackContainer::TrackList& tl = model()->tracks();

	for (const auto& track : tl)
	{
		if (track->type() == Track::Type::Instrument)
		{
			auto p = static_cast<MidiClip*>(track->getClip(m_ps->currentPattern()));
			if( clone )
			{
				p->cloneSteps();
			} else
			{
				p->addSteps();
			}
		}
	}
	updateMaxSteps();
}

// Creates a clone of the current pattern track with the same content, but no clips in the song editor
// TODO: Avoid repeated code from cloneTrack and clearTrack in TrackOperationsWidget somehow
void PatternEditor::cloneClip()
{
	// Get the current PatternTrack id
	auto ps = static_cast<PatternStore*>(model());
	const int currentPattern = ps->currentPattern();

	PatternTrack* pt = PatternTrack::findPatternTrack(currentPattern);

	if (pt)
	{
		// Clone the track
		Track* newTrack = pt->clone();
		ps->setCurrentPattern(static_cast<PatternTrack*>(newTrack)->patternIndex());

		// Track still have the clips which is undesirable in this case, clear the track
		newTrack->lock();
		newTrack->deleteClips();
		newTrack->unlock();
	}
}




PatternEditorWindow::PatternEditorWindow(PatternStore* ps) :
	Editor(false),
	m_editor(new PatternEditor(ps))
{
	setWindowIcon(embed::getIconPixmap("pattern_track_btn"));
	setWindowTitle(tr("Pattern Editor"));
	setCentralWidget(m_editor);

	setAcceptDrops(true);
	m_toolBar->setAcceptDrops(true);
	connect(m_toolBar, SIGNAL(dragEntered(QDragEnterEvent*)), m_editor, SLOT(dragEnterEvent(QDragEnterEvent*)));
	connect(m_toolBar, SIGNAL(dropped(QDropEvent*)), m_editor, SLOT(dropEvent(QDropEvent*)));

	setMinimumWidth(MINIMUM_TRACK_WIDTH + 2 * ClipView::BORDER_WIDTH + PatternEditor::MinPatternWidthPixels);

	m_playAction->setToolTip(tr("Play/pause current pattern (Space)"));
	m_stopAction->setToolTip(tr("Stop playback of current pattern (Space)"));


	// Pattern selector
	DropToolBar* patternSelectionToolBar = addDropToolBarToTop(tr("Pattern selector"));

	m_patternComboBox = new ComboBox(m_toolBar);
	m_patternComboBox->setFixedSize(200, ComboBox::DEFAULT_HEIGHT);
	m_patternComboBox->setModel(&ps->m_patternComboBoxModel);

	patternSelectionToolBar->addWidget(m_patternComboBox);


	// Track actions
	DropToolBar *trackAndStepActionsToolBar = addDropToolBarToTop(tr("Track and step actions"));


	trackAndStepActionsToolBar->addAction(embed::getIconPixmap("add_pattern_track"), tr("New pattern"),
						Engine::getSong(), SLOT(addPatternTrack()));
	trackAndStepActionsToolBar->addAction(embed::getIconPixmap("clone_pattern_track_clip"), tr("Clone pattern"),
						m_editor, SLOT(cloneClip()));
	trackAndStepActionsToolBar->addAction(embed::getIconPixmap("add_sample_track"),	tr("Add sample-track"),
						m_editor, SLOT(addSampleTrack()));
	trackAndStepActionsToolBar->addAction(embed::getIconPixmap("add_automation"), tr("Add automation-track"),
						m_editor, SLOT(addAutomationTrack()));

	auto stretch = new QWidget(m_toolBar);
	stretch->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	trackAndStepActionsToolBar->addWidget(stretch);


	// Step actions
	trackAndStepActionsToolBar->addAction(embed::getIconPixmap("step_btn_remove"), tr("Remove steps"),
						m_editor, SLOT(removeSteps()));
	trackAndStepActionsToolBar->addAction(embed::getIconPixmap("step_btn_add"), tr("Add steps"),
						m_editor, SLOT(addSteps()));
	trackAndStepActionsToolBar->addAction( embed::getIconPixmap("step_btn_duplicate"), tr("Clone Steps"),
						m_editor, SLOT(cloneSteps()));

	connect(&ps->m_patternComboBoxModel, SIGNAL(dataChanged()),
			m_editor, SLOT(updatePosition()));
	connect(&ps->m_patternComboBoxModel, &ComboBoxModel::dataChanged, m_editor, &PatternEditor::updateMaxSteps);

	auto viewNext = new QAction(this);
	connect(viewNext, SIGNAL(triggered()), m_patternComboBox, SLOT(selectNext()));
	viewNext->setShortcut(Qt::Key_Plus);
	addAction(viewNext);

	auto viewPrevious = new QAction(this);
	connect(viewPrevious, SIGNAL(triggered()), m_patternComboBox, SLOT(selectPrevious()));
	viewPrevious->setShortcut(Qt::Key_Minus);
	addAction(viewPrevious);
}


QSize PatternEditorWindow::sizeHint() const
{
	return {m_editor->trackHeadWidth() + 2 * ClipView::BORDER_WIDTH + PatternEditor::MinPatternWidthPixels, 300};
}


void PatternEditorWindow::play()
{
	if (Engine::getSong()->playMode() != Song::PlayMode::Pattern)
	{
		Engine::getSong()->playPattern();
	}
	else
	{
		Engine::getSong()->togglePause();
	}
}


void PatternEditorWindow::stop()
{
	Engine::getSong()->stop();
}


} // namespace lmms::gui
