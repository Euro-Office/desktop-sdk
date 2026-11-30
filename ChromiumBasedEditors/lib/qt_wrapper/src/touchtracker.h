/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#ifndef TOUCH_TRACKER_H
#define TOUCH_TRACKER_H

#include <map>
#include <vector>

// Turns the touch screen points of Qt's touch events into CEF touch events
// for QCefView on Wayland (see QCefView::ForwardTouchEvent), and remembers
// which points CEF knows as pressed. Free of Qt and CEF so it can be tested
// alone.
class CTouchTracker
{
public:
	// cef_touch_event_type_t values (include/internal/cef_types.h)
	enum EventType { Released = 0, Pressed = 1, Moved = 2, Cancelled = 3 };

	enum PointState { PointPressed, PointMoved, PointReleased, PointStationary };

	struct Point
	{
		int id;
		PointState state;
		float x;
		float y;
		float pressure;
	};

	struct Event
	{
		int id;
		EventType type;
		float x;
		float y;
		float pressure;
	};

	// The points of one Qt touch event, in CEF coordinates. A new sequence
	// (TouchBegin) first cancels points of an earlier one that never ended,
	// which would make CEF ignore the new one.
	std::vector<Event> Update(const std::vector<Point>& points, bool isBegin)
	{
		std::vector<Event> events;
		if (isBegin)
			events = Cancel();

		for (const Point& point : points)
		{
			EventType type;
			switch (point.state)
			{
			case PointPressed:  type = Pressed; break;
			case PointMoved:    type = Moved; break;
			case PointReleased: type = Released; break;
			default: continue; // stationary: nothing to tell CEF
			}

			if (type == Released)
				m_points.erase(point.id);
			else
				m_points[point.id] = {point.x, point.y};
			events.push_back({point.id, type, point.x, point.y, point.pressure});
		}
		return events;
	}

	// TouchCancel, or the view goes away: CEF drops all pressed points.
	std::vector<Event> Cancel()
	{
		std::vector<Event> events;
		for (const auto& it : m_points)
			events.push_back({it.first, Cancelled, it.second.x, it.second.y, 0});
		m_points.clear();
		return events;
	}

	bool IsEmpty() const { return m_points.empty(); }

private:
	struct Position
	{
		float x;
		float y;
	};
	std::map<int, Position> m_points;
};

#endif // TOUCH_TRACKER_H
