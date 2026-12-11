/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include "cefframepaint.h"
#include "cefframefit.h"

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QRectF>
#include <QSize>

void PaintCefFrame(QPainter& painter, const QImage& frame, const QSize& size, qreal dpr, const QColor& background)
{
	QRectF target(0, 0, size.width(), size.height());

	// No frame yet (a new editor tab while the editor loads)
	if (frame.isNull()) {
		painter.fillRect(target, background);
		return;
	}

	QRectF source(0, 0, frame.width(), frame.height());

	// A frame that fits the widget is stretched over all of it, so no edge
	// column stays unpainted at fractional scales. During a resize CEF lags
	// behind by a frame or more; draw that stale frame unscaled and fill the
	// rest, instead of stretching it to the new size.
	if (!CefFrameFitsWidget(frame.width(), frame.height(), size.width(), size.height(), dpr)) {
		painter.fillRect(target, background);
		target.setSize(QSizeF(frame.width() / dpr, frame.height() / dpr));
	}
	painter.drawImage(target, frame, source);
}
