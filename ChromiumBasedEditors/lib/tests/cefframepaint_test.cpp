/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include <gtest/gtest.h>
#include <QColor>
#include <QImage>
#include <QPainter>
#include <QSize>
#include "../qt_wrapper/src/cefframepaint.h"

// How QCefView and its GL overlay paint CEF's off-screen frames on Wayland
// (qt_wrapper/src/cefframepaint.cpp). The widget is stood in for by a
// transparent QImage of its physical size, so a pixel that isn't painted
// stays transparent, as it would let the desktop show through.

namespace {

const QColor background(0x20, 0x40, 0x60);
const QColor content(0xc0, 0x10, 0x10);

// The widget of logical size after painting frame into it
QImage paint(const QImage& frame, const QSize& size, qreal dpr)
{
	QImage widget(size * dpr, QImage::Format_ARGB32_Premultiplied);
	widget.setDevicePixelRatio(dpr);
	widget.fill(Qt::transparent);
	QPainter painter(&widget);
	PaintCefFrame(painter, frame, size, dpr, background);
	painter.end();
	return widget;
}

// A frame of physical size the way CEF delivers it
QImage frameOf(int width, int height)
{
	QImage frame(width, height, QImage::Format_ARGB32_Premultiplied);
	frame.fill(content);
	return frame;
}

int countPixels(const QImage& image, const QColor& color)
{
	int count = 0;
	for (int y = 0; y < image.height(); ++y)
		for (int x = 0; x < image.width(); ++x)
			if (image.pixelColor(x, y) == color)
				++count;
	return count;
}

int pixelCount(const QImage& image)
{
	return image.width() * image.height();
}

} // namespace

// A new editor tab before CEF has delivered its first frame: the widget must
// be opaque, or the desktop shows through the translucent main window.
TEST(PaintCefFrame, NoFrameYetFillsWithBackground)
{
	for (qreal dpr : {1.0, 2.0}) {
		QImage widget = paint(QImage(), QSize(40, 30), dpr);
		EXPECT_EQ(countPixels(widget, background), pixelCount(widget)) << "dpr " << dpr;
	}
}

TEST(PaintCefFrame, FittingFrameCoversWidget)
{
	QImage widget = paint(frameOf(40, 30), QSize(40, 30), 1.0);
	EXPECT_EQ(countPixels(widget, content), pixelCount(widget));

	QImage hiDpi = paint(frameOf(80, 60), QSize(40, 30), 2.0);
	EXPECT_EQ(countPixels(hiDpi, content), pixelCount(hiDpi));
}

// While the window grows CEF still delivers the frame for the old size: it
// is drawn unscaled, and the rest of the widget gets the background.
TEST(PaintCefFrame, StaleSmallerFrameLeavesNoTransparentPixels)
{
	QImage widget = paint(frameOf(30, 20), QSize(40, 30), 1.0);
	EXPECT_EQ(countPixels(widget, content), 30 * 20);
	EXPECT_EQ(countPixels(widget, background), pixelCount(widget) - 30 * 20);
	EXPECT_EQ(widget.pixelColor(0, 0), content);
	EXPECT_EQ(widget.pixelColor(39, 29), background);
}

TEST(PaintCefFrame, StaleFrameIsNotStretchedAtHighDpi)
{
	// 60x40 physical pixels at dpr 2 cover 30x20 logical pixels
	QImage widget = paint(frameOf(60, 40), QSize(40, 30), 2.0);
	EXPECT_EQ(countPixels(widget, content), 60 * 40);
	EXPECT_EQ(countPixels(widget, background), pixelCount(widget) - 60 * 40);
}
