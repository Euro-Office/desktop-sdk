/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#ifndef CEF_FRAME_PAINT_H
#define CEF_FRAME_PAINT_H

#include <QtGlobal>

class QPainter;
class QImage;
class QSize;
class QColor;

// Paints a CEF off-screen frame (physical pixels, rendered for
// (int)(logical size * dpr)) into a widget of the given logical size, for
// QCefView and its GL overlay on Wayland. Every pixel of the widget is
// painted opaque: before CEF delivers its first frame (frame is null) the
// widget is filled with the background, and a stale frame during a resize
// is drawn unscaled over the background. Painting nothing would leave the
// widget transparent, and in the translucent main window the desktop would
// show through.
void PaintCefFrame(QPainter& painter, const QImage& frame, const QSize& size, qreal dpr, const QColor& background);

#endif // CEF_FRAME_PAINT_H
