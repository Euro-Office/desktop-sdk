/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <vector>
#include "touchtracker.h"

// The CEF touch events QCefView sends for Qt touch events on Wayland
// (qt_wrapper/src/touchtracker.h, QCefView::ForwardTouchEvent).

namespace {

using Tracker = CTouchTracker;

Tracker::Point P(int id, Tracker::PointState state, float x = 10, float y = 20, float pressure = 1)
{
    return {id, state, x, y, pressure};
}

void ExpectEvent(const Tracker::Event& e, int id, Tracker::EventType type, float x, float y)
{
    EXPECT_EQ(e.id, id);
    EXPECT_EQ(e.type, type);
    EXPECT_FLOAT_EQ(e.x, x);
    EXPECT_FLOAT_EQ(e.y, y);
}

}

// CEF's cef_touch_event_type_t values
TEST(TouchTracker, UsesCefEventTypes)
{
    EXPECT_EQ(Tracker::Released, 0);
    EXPECT_EQ(Tracker::Pressed, 1);
    EXPECT_EQ(Tracker::Moved, 2);
    EXPECT_EQ(Tracker::Cancelled, 3);
}

// A tap: press, then release, at the position Qt reports
TEST(TouchTracker, TapIsPressedThenReleased)
{
    Tracker tracker;
    std::vector<Tracker::Event> down = tracker.Update({P(7, Tracker::PointPressed, 100, 50, 0.5f)}, true);
    ASSERT_EQ(down.size(), 1u);
    ExpectEvent(down[0], 7, Tracker::Pressed, 100, 50);
    EXPECT_FLOAT_EQ(down[0].pressure, 0.5f);
    EXPECT_FALSE(tracker.IsEmpty());

    std::vector<Tracker::Event> up = tracker.Update({P(7, Tracker::PointReleased, 101, 51)}, false);
    ASSERT_EQ(up.size(), 1u);
    ExpectEvent(up[0], 7, Tracker::Released, 101, 51);
    EXPECT_TRUE(tracker.IsEmpty());
}

// A long press or drag moves the point; a second finger that doesn't move
// (pinch with one finger still) is not sent again.
TEST(TouchTracker, StationaryPointsAreNotSent)
{
    Tracker tracker;
    tracker.Update({P(1, Tracker::PointPressed), P(2, Tracker::PointPressed)}, true);

    std::vector<Tracker::Event> events = tracker.Update({P(1, Tracker::PointMoved, 30, 40), P(2, Tracker::PointStationary)}, false);
    ASSERT_EQ(events.size(), 1u);
    ExpectEvent(events[0], 1, Tracker::Moved, 30, 40);
}

// TouchCancel (e.g. the compositor takes over a gesture) cancels every
// pressed point at its last position.
TEST(TouchTracker, CancelCancelsPressedPoints)
{
    Tracker tracker;
    tracker.Update({P(1, Tracker::PointPressed, 1, 2), P(2, Tracker::PointPressed, 3, 4)}, true);
    tracker.Update({P(2, Tracker::PointMoved, 5, 6)}, false);

    std::vector<Tracker::Event> events = tracker.Cancel();
    ASSERT_EQ(events.size(), 2u);
    ExpectEvent(events[0], 1, Tracker::Cancelled, 1, 2);
    ExpectEvent(events[1], 2, Tracker::Cancelled, 5, 6);
    EXPECT_TRUE(tracker.IsEmpty());
    EXPECT_TRUE(tracker.Cancel().empty());
}

// A sequence that never ended (no release reached the view) would make CEF
// ignore the next one: a new sequence cancels its points first.
TEST(TouchTracker, NewSequenceCancelsUnfinishedOne)
{
    Tracker tracker;
    tracker.Update({P(1, Tracker::PointPressed, 1, 2)}, true);

    std::vector<Tracker::Event> events = tracker.Update({P(5, Tracker::PointPressed, 7, 8)}, true);
    ASSERT_EQ(events.size(), 2u);
    ExpectEvent(events[0], 1, Tracker::Cancelled, 1, 2);
    ExpectEvent(events[1], 5, Tracker::Pressed, 7, 8);
}

// Released points are forgotten, so a later sequence cancels nothing.
TEST(TouchTracker, FinishedSequenceLeavesNothingToCancel)
{
    Tracker tracker;
    tracker.Update({P(1, Tracker::PointPressed)}, true);
    tracker.Update({P(1, Tracker::PointReleased)}, false);

    std::vector<Tracker::Event> events = tracker.Update({P(2, Tracker::PointPressed)}, true);
    ASSERT_EQ(events.size(), 1u);
    EXPECT_EQ(events[0].type, Tracker::Pressed);
}
