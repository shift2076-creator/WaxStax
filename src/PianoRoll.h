#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Edit.h"
#include "Slide.h"
#include "StaffView.h"
#include "Tab.h"
#include "Views.h"
#include "Zoom.h"

// One lane per track on a shared timeline. Each lane shows a piano roll,
// staff notation, guitar tab, bass tab, or several of them stacked.
class PianoRoll final : public juce::Component
{
public:
    static constexpr int headerWidth = 72;
    static constexpr int keyWidth = 44;
    static constexpr int leftWidth = headerWidth + keyWidth;

    explicit PianoRoll (Song& songToShow) : song (songToShow) {}

    // Runs a change to the song while nothing else is reading it.
    std::function<void (const std::function<void()>&)> withSongLocked = [] (const std::function<void()>& change) { change(); };

    // Called after each edit with the notes as they were before it.
    std::function<void (std::vector<Note>)> onEdited;

    bool editable = true; // off during playback

    // Scales the tracks so that they all show at once.
    void setFitTracks (bool on)
    {
        fitTracks = on;
        fit (areaWidth, areaHeight);
    }

    bool fittingTracks() const { return fitTracks; }

    // Called when the timeline scrolls, zooms or changes.
    std::function<void()> onViewChanged = [] {};

    // Called as the handle on the playing line is dragged.
    std::function<void()> onDragStart, onDragEnd;
    std::function<void (double beat)> onDrag;

    bool isDragging() const { return dragging; }

    // Ctrl + wheel zooms the timeline about the cursor, Alt + wheel changes the
    // height of the track under it; a plain wheel scrolls.
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        auto* viewport = findParentComponentOfClass<juce::Viewport>();

        if (viewport != nullptr && e.mods.isAltDown())
        {
            zoomTrack (e.getEventRelativeTo (this).position.y, wheel.deltaY, *viewport);
            return;
        }

        if (viewport == nullptr || ! e.mods.isCtrlDown())
        {
            Component::mouseWheelMove (e, wheel);
            return;
        }

        const auto oldScale = (double) pixelsPerBeat;
        const auto newScale = zoomedScale (oldScale, wheel.deltaY);
        const auto mouseX = e.getEventRelativeTo (viewport).position.x;
        const auto scroll = zoomedScroll (viewport->getViewPositionX(), mouseX, leftWidth, oldScale, newScale);

        pixelsPerBeat = (float) newScale;
        fit (areaWidth, areaHeight);
        viewport->setViewPosition (juce::roundToInt (scroll), viewport->getViewPositionY());
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto hit = noteAt (e.position);
        setMouseCursor (overHandle (e.position) || (hit && overEnd (*hit, e.position.x))
                            ? juce::MouseCursor::LeftRightResizeCursor
                            : juce::MouseCursor::NormalCursor);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = overHandle (e.position);

        if (dragging && onDragStart != nullptr)
            onDragStart();

        if (! dragging)
            startEdit (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging && ! ghost)
            return;

        // Scroll when the mouse nears the edge of the window.
        if (auto* viewport = findParentComponentOfClass<juce::Viewport>())
        {
            const auto inView = e.getEventRelativeTo (viewport).getPosition();
            viewport->autoScroll (inView.x, viewport->getViewHeight() / 2, 40, 16);
        }

        const auto x = getMouseXYRelative().x;
        if (ghost)
        {
            dragNote (beatAtX ((float) x), (float) getMouseXYRelative().y);
            return;
        }

        const auto beat = juce::jlimit (0.0, song.lengthBeats, beatAtX ((float) x));
        setPlayhead (beat);

        if (onDrag != nullptr)
            onDrag (beat);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (std::exchange (dragging, false) && onDragEnd != nullptr)
            onDragEnd();

        finishEdit();
    }

    // Removes the selected note, if there is one.
    void removeSelected()
    {
        if (const auto index = selected ? indexOf (song, *selected) : std::nullopt; index && editable)
            edit ([this, i = *index] { removeNote (song, i); return true; });
    }

    // Redraws from the song after its notes change, keeping views and heights.
    void notesChanged()
    {
        addNewLanes();

        for (auto& lane : lanes)
            lane.notes.clear();

        for (const auto& note : song.notes)
            lanes[(size_t) note.lane].notes.push_back (note);

        for (size_t i = 0; i < lanes.size(); ++i)
            arrange (lanes[i], i);

        fit (areaWidth, areaHeight);
    }

    // Call after the song is replaced: each lane opens by its track name.
    void songChanged()
    {
        lanes.clear();
        viewButtons.clear();
        selected.reset();
        ghost.reset();
        addNewLanes();

        for (const auto& note : song.notes)
            lanes[(size_t) note.lane].notes.push_back (note);

        for (size_t i = 0; i < lanes.size(); ++i)
        {
            lanes[i].views = defaultViews (song.lanes[i], song.laneSources[i].second == 10);
            arrange (lanes[i], i);
        }
    }

    // In play mode only tracks with notes in the visible timeline are shown.
    // Through a stretch where none has any, the last set stays. Otherwise
    // every track is shown.
    void showPlayingLanes (bool playing)
    {
        auto* viewport = findParentComponentOfClass<juce::Viewport>();

        if (viewport == nullptr)
            return;

        const auto from = viewport->getViewPositionX() / (double) pixelsPerBeat;
        const auto to = from + juce::jmax (0, viewport->getViewWidth() - leftWidth) / (double) pixelsPerBeat;
        if (playing)
        {
            std::vector<bool> hide (lanes.size(), false);
            bool any = false;

            for (size_t i = 0; i < lanes.size(); ++i)
            {
                hide[i] = ! hasNotesBetween (lanes[i].notes, from, to);
                any = any || ! hide[i];
            }

            for (size_t i = 0; any && i < lanes.size(); ++i)
                lanes[i].hidden = hide[i];
        }
        else
        {
            for (auto& lane : lanes)
                lane.hidden = false;
        }

        // Called on every timer tick, which also moves the slide along.
        bool moving = false;

        for (auto& lane : lanes)
        {
            const auto next = slideStep (lane.open, lane.hidden);
            moving = moving || ! juce::exactlyEqual (next, lane.open);
            lane.open = next;
        }

        if (moving)
            fit (areaWidth, areaHeight);
    }

    // Sizes the view to the song, filling at least the given area.
    void fit (int minWidth, int minHeight)
    {
        areaWidth = minWidth;
        areaHeight = minHeight;

        for (auto& lane : lanes)
        {
            // The range only grows, so rows stay put while editing. The spare
            // rows above and below are room to place new notes.
            for (const auto& note : lane.notes)
            {
                lane.lowest = juce::jmax (0, juce::jmin (lane.lowest, note.pitch - sparePitches));
                lane.highest = juce::jmin (127, juce::jmax (lane.highest, note.pitch + sparePitches));
            }
        }

        // Sets every lane's size at the given scale and returns the total.
        const auto arrangeAt = [this] (float scale)
        {
            int total = 0;

            for (auto& lane : lanes)
            {
                lane.scale = lane.zoom * scale;
                lane.rowHeight = juce::jmax (1, juce::roundToInt ((float) defaultRowHeight * lane.scale));
                lane.stringGap = juce::jmax (1, juce::roundToInt ((float) defaultStringGap * lane.scale));
                lane.top = total;
                lane.rollHeight = lane.views.roll ? (lane.highest - lane.lowest + 1) * lane.rowHeight : 0;
                const auto content = lane.rollHeight + (lane.views.staff ? staffHeight (lane) : 0)
                                     + (lane.views.guitarTab ? tabHeight (lane, guitarTuning) : 0)
                                     + (lane.views.bassTab ? tabHeight (lane, bassTuning) : 0);
                lane.height = juce::jmax (minLaneHeight, content);
                lane.shown = juce::roundToInt (slideEase (lane.open) * (float) (lane.height + laneGap));
                total += lane.shown;
            }

            return total;
        };

        // A lane is never shorter than its name column, so many tracks can
        // still run past the window.
        const auto height = arrangeAt (fitTracks ? fittedScale (arrangeAt, minHeight) : 1.0f);

        // Two spare bars after the last note, to write into.
        setSize (juce::jmax (minWidth, juce::roundToInt (xFor (song.lengthBeats + 2.0 * song.beatsPerBar))),
                 juce::jmax (minHeight, height));
        placeButtons();
        repaint();
        onViewChanged();
    }

    void moved() override
    {
        placeButtons();
        onViewChanged();
    }

    float xFor (double beat) const { return (float) leftWidth + (float) beat * pixelsPerBeat; }

    void setPlayhead (double beat)
    {
        playhead = beat;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff1d2027));

        for (const auto& lane : lanes)
        {
            const juce::Graphics::ScopedSaveState state (g);

            if (! clipToLane (g, lane))
                continue;

            for (int pitch = lane.lowest; lane.views.roll && pitch <= lane.highest; ++pitch)
            {
                if (juce::MidiMessage::isMidiNoteBlack (pitch))
                {
                    g.setColour (juce::Colour (0xff171a20));
                    g.fillRect (0, yFor (lane, pitch), getWidth(), lane.rowHeight);
                }
            }
        }

        const auto bar = juce::jmax (1.0, song.beatsPerBar);

        for (int beat = 0; xFor (beat) < (float) getWidth(); ++beat)
        {
            const auto isBar = std::fmod ((double) beat, bar) < 0.001;
            g.setColour (juce::Colour (isBar ? 0xff565e6e : 0xff2b303a));
            g.fillRect (xFor (beat), 0.0f, 1.0f, (float) getHeight());
        }

        for (size_t i = 0; i < lanes.size(); ++i)
        {
            const juce::Graphics::ScopedSaveState state (g);

            if (! clipToLane (g, lanes[i]))
                continue;

            paintNotes (g, lanes[i], colourFor ((int) i));
            paintEditing (g, (int) i);
            g.setColour (juce::Colour (0xff0e1014));
            g.fillRect (0, lanes[i].top + lanes[i].height, getWidth(), laneGap);
        }

        g.setColour (juce::Colour (0xffffb84d));
        g.fillRect (xFor (playhead), 0.0f, 2.0f, (float) getHeight());

        paintLeft (g);
        paintHandle (g);
    }

private:
    struct Lane
    {
        std::vector<Note> notes;
        std::vector<TabPosition> guitar, bass;
        Views views;
        bool hidden = false;
        float open = 1.0f; // slides towards 0 while hidden
        float zoom = 1.0f; // height, 1 being the default for what it shows
        float scale = 1.0f; // zoom, adjusted to fit the window; set by fit()
        int rowHeight = 10, stringGap = 13; // piano roll and tab, set by fit()
        int shown = 0;     // pixels of height on screen, gap included
        StaffView staff;
        int lowest = 127, highest = 0, top = 0, height = 0, rollHeight = 0;
    };

    static constexpr int laneGap = 3;
    static constexpr int minLaneHeight = 76; // room for the name, type and View
    static constexpr int sparePitches = 3;
    static constexpr int defaultRowHeight = 10; // piano roll, per pitch
    static constexpr juce::uint32 defaultHoldMs = 400;
    static constexpr int defaultStringGap = 13; // tab, between strings
    static constexpr float handleSize = 16.0f;

    static void arrangeStaff (Lane& lane, const juce::String& name)
    {
        // Guitar and bass music is written an octave above how it sounds.
        const auto fretted = lane.views.guitarTab || lane.views.bassTab;
        lane.staff.layout (lane.notes, name.containsIgnoreCase ("piano"), fretted ? 12 : 0);
    }

    void arrange (Lane& lane, size_t index)
    {
        arrangeStaff (lane, song.lanes[index]);
        lane.guitar = arrangeTab (lane.notes, guitarTuning);
        lane.bass = arrangeTab (lane.notes, bassTuning);
    }

    // Gives any track added to the song its own lane and View button.
    void addNewLanes()
    {
        while (lanes.size() < song.lanes.size())
        {
            const auto i = lanes.size();
            lanes.emplace_back();
            lanes[i].views = defaultViews (song.lanes[i], song.laneSources[i].second == 10);
            auto* button = viewButtons.add (new juce::TextButton ("View"));
            button->onClick = [this, i] { showViewMenu (i); };
            addAndMakeVisible (button);
        }
    }

    double beatAtX (float x) const { return (double) (x - (float) leftWidth) / pixelsPerBeat; }

    // The lane whose piano roll is under the point, or -1.
    int rollAt (juce::Point<float> p) const
    {
        const auto x = p.x + (float) getX(); // from the left of the window

        for (size_t i = 0; i < lanes.size(); ++i)
        {
            const auto& lane = lanes[i];

            if (editable && x >= (float) leftWidth && lane.views.roll && lane.shown == lane.height + laneGap
                && p.y >= (float) lane.top && p.y < (float) (lane.top + lane.rollHeight))
                return (int) i;
        }

        return -1;
    }

    static int pitchAt (const Lane& lane, float y)
    {
        const auto row = (int) std::floor ((y - (float) lane.top) / (float) lane.rowHeight);
        return juce::jlimit (lane.lowest, lane.highest, lane.highest - row);
    }

    std::optional<Note> noteAt (juce::Point<float> p) const
    {
        const auto index = rollAt (p);

        if (index < 0)
            return {};

        const auto pitch = pitchAt (lanes[(size_t) index], p.y);

        for (const auto& note : song.notes)
            if (note.lane == index && note.pitch == pitch && p.x >= xFor (note.startBeat) && p.x < xFor (note.endBeat))
                return note;

        return {};
    }

    // Dragging a note's right end changes its length.
    bool overEnd (const Note& note, float x) const
    {
        const auto end = xFor (note.endBeat);
        return x >= end - juce::jmin (6.0f, (end - xFor (note.startBeat)) / 3.0f);
    }

    // Right-click removes; left starts moving, resizing or adding a note.
    void startEdit (const juce::MouseEvent& e)
    {
        const auto lane = rollAt (e.position);

        if (lane < 0)
            return;

        selected = noteAt (e.position);
        original = selected;

        if (e.mods.isPopupMenu())
        {
            removeSelected();
            return;
        }

        if (selected)
        {
            ghost = selected;
            resizing = overEnd (*selected, e.position.x);
            grabbed = beatAtX (e.position.x);
        }
        else
        {
            // A new note starts on the grid line to the left and lasts a beat.
            const auto start = std::floor (juce::jmax (0.0, beatAtX (e.position.x)) / minNoteBeats) * minNoteBeats;
            const auto pitch = pitchAt (lanes[(size_t) lane], e.position.y);
            ghost = Note { pitch, 1, 0.8f, start, start + 1.0, 0.0, 0.0, lane };
            resizing = true;
            grabbed = beatAtX (e.position.x);

            // Stop short of the next note of the same pitch.
            for (const auto& note : song.notes)
                if (note.lane == lane && note.pitch == pitch && note.startBeat > start)
                    ghost->endBeat = juce::jmin (ghost->endBeat, note.startBeat);
        }

        repaint();
    }

    void dragNote (double beat, float y)
    {
        if (resizing)
        {
            // A new note keeps its length until the mouse really moves.
            if (original || std::abs (beat - grabbed) * pixelsPerBeat > 3.0)
                ghost->endBeat = juce::jmax (ghost->startBeat + minNoteBeats, snapped (beat));
        }
        else
        {
            const auto shift = juce::jmax (-original->startBeat, snapped (beat - grabbed));
            ghost->startBeat = original->startBeat + shift;
            ghost->endBeat = original->endBeat + shift;
            ghost->pitch = pitchAt (lanes[(size_t) ghost->lane], y);
        }

        repaint();
    }

    void finishEdit()
    {
        if (! ghost)
            return;

        const auto wanted = *ghost;
        ghost.reset();
        repaint();

        if (! editable)
            return;

        if (! original)
        {
            edit ([this, &wanted]
            {
                const auto added = addNote (song, wanted.lane, wanted.pitch, wanted.startBeat,
                                            wanted.endBeat - wanted.startBeat);

                if (added)
                    selected = song.notes[*added];

                return added.has_value();
            });
        }
        else if (wanted.pitch != original->pitch || ! juce::exactlyEqual (wanted.startBeat, original->startBeat)
                 || ! juce::exactlyEqual (wanted.endBeat, original->endBeat))
        {
            if (const auto index = indexOf (song, *original))
            {
                edit ([this, &wanted, i = *index]
                {
                    const auto changed = changeNote (song, i, wanted.pitch, wanted.startBeat, wanted.endBeat);

                    if (changed)
                        selected = song.notes[*changed];

                    return changed.has_value();
                });
            }
        }
    }

    // `change` returns false if it did nothing.
    void edit (const std::function<bool()>& change)
    {
        const auto before = song.notes;
        bool done = false;
        withSongLocked ([&] { done = change(); });

        if (! done)
            return;

        notesChanged();

        if (onEdited != nullptr)
            onEdited (before);
    }

    // The selected note is outlined; a note being placed follows the mouse.
    void paintEditing (juce::Graphics& g, int index) const
    {
        const auto& lane = lanes[(size_t) index];
        const auto box = [this, &lane] (const Note& note)
        {
            return juce::Rectangle<float> (xFor (note.startBeat), (float) yFor (lane, note.pitch) + 1.0f,
                                           juce::jmax (2.0f, (float) (note.endBeat - note.startBeat) * pixelsPerBeat - 1.0f),
                                           (float) lane.rowHeight - 1.0f);
        };

        if (! lane.views.roll)
            return;

        g.setColour (juce::Colours::white);

        if (selected && selected->lane == index)
            if (const auto i = indexOf (song, *selected))
                g.drawRoundedRectangle (box (song.notes[*i]), 2.0f, 1.5f);

        if (ghost && ghost->lane == index)
        {
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.fillRoundedRectangle (box (*ghost), 2.0f);
        }
    }

    // A closing lane slides up under the one above, and comes back out of it.
    static int slideOffset (const Lane& lane) { return lane.shown - (lane.height + laneGap); }

    // Limits painting to the lane's place. False if none of it is on screen.
    bool clipToLane (juce::Graphics& g, const Lane& lane) const
    {
        if (lane.shown <= 0 || ! g.reduceClipRegion (0, lane.top, getWidth(), lane.shown))
            return false;

        g.setOrigin (0, slideOffset (lane));
        return true;
    }

    // The handle stays at the top of the visible area.
    bool overHandle (juce::Point<float> p) const
    {
        const auto top = (float) -getY();
        return ! song.notes.empty() && std::abs (p.x - xFor (playhead)) <= handleSize * 0.75f
               && p.y >= top && p.y <= top + handleSize + 4.0f;
    }

    void paintHandle (juce::Graphics& g) const
    {
        const auto x = xFor (playhead) + 1.0f;

        if (song.notes.empty() || x < (float) (-getX() + leftWidth))
            return;

        const auto top = (float) -getY();
        juce::Path handle;
        handle.addTriangle (x - handleSize / 2, top, x + handleSize / 2, top, x, top + handleSize);
        g.setColour (juce::Colour (0xffffb84d));
        g.fillPath (handle);
    }

    static int tabHeight (const Lane& lane, const std::vector<int>& tuning)
    {
        return (int) tuning.size() * lane.stringGap + 8;
    }

    static int stringY (const Lane& lane, int tabTop, int string)
    {
        return tabTop + 4 + lane.stringGap / 2 + string * lane.stringGap;
    }

    static int staffHeight (const Lane& lane) { return juce::roundToInt ((float) lane.staff.height * lane.scale); }

    // Text in tabs follows the height, within readable limits.
    static float textScale (const Lane& lane) { return juce::jlimit (0.7f, 1.6f, lane.scale); }

    // Keeps the spot under the cursor where it is.
    void zoomTrack (float y, float wheel, juce::Viewport& viewport)
    {
        for (auto& lane : lanes)
        {
            if (lane.shown <= 0 || y < (float) lane.top || y >= (float) (lane.top + lane.shown))
                continue;

            const auto within = (y - (float) lane.top) / (float) lane.shown;
            const auto inView = y - (float) viewport.getViewPositionY();

            const auto now = juce::Time::getMillisecondCounter();

            if (now < holdUntil)
                return;

            const auto next = zoomedTrack (lane.zoom, wheel);

            // Pause on reaching the default height, so it is easy to find.
            if (juce::exactlyEqual (next, 1.0f) && ! juce::exactlyEqual (lane.zoom, 1.0f))
                holdUntil = now + defaultHoldMs;

            lane.zoom = next;
            fit (areaWidth, areaHeight);
            viewport.setViewPosition (viewport.getViewPositionX(),
                                      juce::roundToInt ((float) lane.top + within * (float) lane.shown - inView));
            return;
        }
    }

    void placeButtons()
    {
        for (int i = 0; i < viewButtons.size(); ++i)
        {
            const auto& lane = lanes[(size_t) i];
            const auto y = 52 + slideOffset (lane);
            viewButtons[i]->setVisible (y >= 0); // never over the lane above
            viewButtons[i]->setBounds (-getX() + headerWidth - 52, lane.top + y, 46, 20);
        }
    }

    void showViewMenu (size_t index)
    {
        const auto& lane = lanes[index];
        const auto& views = lane.views;
        const auto shown = (int) views.roll + (int) views.staff + (int) views.guitarTab + (int) views.bassTab;

        // The last view shown cannot be unticked.
        juce::PopupMenu menu;
        const auto add = [&menu, shown] (int id, const char* label, bool ticked)
        {
            menu.addItem (id, label, ! (ticked && shown == 1), ticked);
        };

        add (1, "Piano roll", views.roll);
        add (2, "Sheet music", views.staff);
        add (3, "Guitar tab", views.guitarTab);
        add (4, "Bass tab", views.bassTab);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (viewButtons[(int) index]),
                            [safe = juce::Component::SafePointer<PianoRoll> (this), index] (int choice)
                            {
                                if (safe == nullptr || choice == 0 || index >= safe->lanes.size())
                                    return;

                                auto& chosen = safe->lanes[index].views;
                                auto& flag = choice == 1 ? chosen.roll
                                             : choice == 2 ? chosen.staff
                                             : choice == 3 ? chosen.guitarTab
                                                           : chosen.bassTab;
                                flag = ! flag;
                                safe->fit (safe->areaWidth, safe->areaHeight);
                            });
    }

    void paintNotes (juce::Graphics& g, const Lane& lane, juce::Colour colour) const
    {
        int tabTop = lane.top;

        if (lane.views.roll)
        {
            g.setColour (colour);

            for (const auto& note : lane.notes)
                g.fillRoundedRectangle (xFor (note.startBeat), (float) yFor (lane, note.pitch) + 1.0f,
                                        juce::jmax (2.0f, (float) (note.endBeat - note.startBeat) * pixelsPerBeat - 1.0f),
                                        (float) lane.rowHeight - 1.0f, 2.0f);

            tabTop += lane.rollHeight;
        }

        if (lane.views.staff)
        {
            // Drawn at its natural size, then scaled, so the glyphs keep their shape.
            const juce::Graphics::ScopedSaveState state (g);
            const auto zoom = lane.scale;
            g.addTransform (juce::AffineTransform::scale (zoom).translated (0.0f, (float) tabTop));
            lane.staff.paint (g, lane.notes, 0, juce::roundToInt ((float) leftWidth / zoom),
                              juce::roundToInt ((float) getWidth() / zoom), song.beatsPerBar,
                              [this, zoom] (double beat) { return xFor (beat) / zoom; }, colour);
            tabTop += staffHeight (lane);
        }

        if (lane.views.guitarTab)
        {
            paintTab (g, lane, lane.guitar, guitarTuning, tabTop, colour);
            tabTop += tabHeight (lane, guitarTuning);
        }

        if (lane.views.bassTab)
            paintTab (g, lane, lane.bass, bassTuning, tabTop, colour);
    }

    void paintTab (juce::Graphics& g, const Lane& lane, const std::vector<TabPosition>& positions,
                   const std::vector<int>& tuning, int tabTop, juce::Colour colour) const
    {
        g.setColour (juce::Colour (0xff6b7385));

        for (int string = 0; string < (int) tuning.size(); ++string)
            g.fillRect (leftWidth, stringY (lane, tabTop, string), getWidth() - leftWidth, 1);

        const auto scale = textScale (lane);
        const auto boxHeight = juce::roundToInt (12.0f * scale);
        g.setFont (juce::FontOptions (12.0f * scale, juce::Font::bold));

        for (size_t i = 0; i < lane.notes.size(); ++i)
        {
            if (positions[i].string < 0)
                continue;

            const auto x = juce::roundToInt (xFor (lane.notes[i].startBeat)) + 2;
            const auto y = stringY (lane, tabTop, positions[i].string) - boxHeight / 2;
            const auto width = juce::roundToInt ((positions[i].fret > 9 ? 16.0f : 10.0f) * scale);

            g.setColour (juce::Colour (0xff1d2027));
            g.fillRect (x, y, width, boxHeight);
            g.setColour (colour);
            g.drawText (juce::String (positions[i].fret), x, y, width, boxHeight, juce::Justification::centred);
        }
    }

    // String names sit where the keys would be.
    void paintStringNames (juce::Graphics& g, const Lane& lane, const std::vector<int>& tuning, int tabTop) const
    {
        g.setColour (juce::Colour (0xffc3c8d3));
        g.setFont (juce::FontOptions (11.0f * juce::jmin (1.3f, textScale (lane))));

        for (int string = 0; string < (int) tuning.size(); ++string)
        {
            auto name = juce::MidiMessage::getMidiNoteName (tuning[(size_t) string], true, false, 4);

            if (string == 0 && tuning.size() == 6)
                name = name.toLowerCase();

            g.drawText (name, -getX() + headerWidth, stringY (lane, tabTop, string) - 8,
                        keyWidth - 6, 16, juce::Justification::centredRight);
        }
    }

    int yFor (const Lane& lane, int pitch) const { return lane.top + (lane.highest - pitch) * lane.rowHeight; }

    static juce::Colour colourFor (int lane)
    {
        static const juce::uint32 colours[] { 0xff6fb7ff, 0xffc3a0ff, 0xff6ee0b0, 0xffff9d8a };
        return juce::Colour (colours[lane % 4]);
    }

    // Scaled with the staff, but never wider than the key column.
    void paintClefs (juce::Graphics& g, const Lane& lane, int top, int x) const
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (x, top, keyWidth, staffHeight (lane));

        // Shift left as it grows, to keep the clefs (14 to 36) in the column.
        const auto across = juce::jmin (lane.scale, 1.8f);
        const auto shift = (float) x + (float) keyWidth / 2.0f - 25.0f * across;
        g.addTransform (juce::AffineTransform::scale (across, lane.scale).translated (shift, (float) top));
        lane.staff.paintClefs (g, 0, 0);
    }

    // Names and keys stay at the left edge of the visible area while scrolling.
    void paintLeft (juce::Graphics& g) const
    {
        const auto left = -getX();

        for (size_t i = 0; i < lanes.size(); ++i)
        {
            const auto& lane = lanes[i];

            const juce::Graphics::ScopedSaveState state (g);

            if (! clipToLane (g, lane))
                continue;

            g.setColour (juce::Colour (0xff1d2027));
            g.fillRect (left, lane.top, leftWidth, lane.height); // hides what scrolls under

            g.setColour (colourFor ((int) i));
            g.fillRoundedRectangle ((float) left + 6.0f, (float) lane.top + 39.0f, 8.0f, 8.0f, 2.0f);

            // Name and type stacked, to keep the column narrow. Long names wrap.
            g.setColour (juce::Colour (0xffe8eaf0));
            g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
            g.drawFittedText (song.lanes[i], left + 4, lane.top + 4, headerWidth - 10, 30,
                              juce::Justification::topRight, 2, 0.7f);

            g.setColour (juce::Colour (0xffa7adba));
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText ("MIDI", left + 18, lane.top + 36, headerWidth - 24, 14, juce::Justification::centredRight);

            g.setFont (juce::FontOptions (10.0f));

            for (int pitch = lane.lowest; lane.views.roll && pitch <= lane.highest; ++pitch)
            {
                const auto black = juce::MidiMessage::isMidiNoteBlack (pitch);
                g.setColour (juce::Colour (black ? 0xff2b303a : 0xffd5d9e2));
                g.fillRect (left + headerWidth, yFor (lane, pitch), keyWidth, lane.rowHeight - 1);

                if (pitch % 12 == 0 && lane.rowHeight >= 7)
                {
                    g.setColour (juce::Colour (0xff15171c));
                    g.drawText (juce::MidiMessage::getMidiNoteName (pitch, true, true, 4),
                                left + headerWidth, yFor (lane, pitch) - 2, keyWidth - 4, lane.rowHeight + 4,
                                juce::Justification::centredRight);
                }
            }

            auto tabTop = lane.top + lane.rollHeight;

            if (lane.views.staff)
            {
                paintClefs (g, lane, tabTop, left + headerWidth);
                tabTop += staffHeight (lane);
            }

            if (lane.views.guitarTab)
            {
                paintStringNames (g, lane, guitarTuning, tabTop);
                tabTop += tabHeight (lane, guitarTuning);
            }

            if (lane.views.bassTab)
                paintStringNames (g, lane, bassTuning, tabTop);
        }
    }

    Song& song;
    std::vector<Lane> lanes;
    std::optional<Note> selected, original, ghost; // `original` is what is being dragged
    bool resizing = false;
    double grabbed = 0.0;
    juce::OwnedArray<juce::TextButton> viewButtons;
    int areaWidth = 0, areaHeight = 0;
    juce::uint32 holdUntil = 0;
    double playhead = 0.0;
    float pixelsPerBeat = 48.0f;
    bool dragging = false;
    bool fitTracks = false;
};
