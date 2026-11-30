/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#ifndef POSTERFRAME_H
#define POSTERFRAME_H

#include <QImage>
#include <QtGlobal>

// Picks the poster of a video from its first decoded frames (see
// QMediaPoster::Grab): the first frame that is not (almost) black, else the
// brightest one within the first seconds or frames. Needs Qt Gui only, so it
// can be tested without Qt Multimedia.
class CPosterFramePicker
{
public:
	// look for a frame that is not black within the first seconds / frames
	static const qint64 c_nSearchUs = 3000000;
	static const int c_nSearchFrames = 120;
	// average gray level (0..255) below which a frame counts as black
	static const int c_nDarkLevel = 24;
	// larger frames are scaled down for the poster
	static const int c_nMaxSide = 1920;

	// A decoded frame and its start time in the video (microseconds).
	// Returns true when no further frame is needed.
	bool AddFrame(const QImage& image, qint64 nStartUs);

	// The chosen frame as it is saved (RGB, at most c_nMaxSide), null if no
	// frame was added.
	QImage Poster() const;

	// Average gray level of 32x32 samples spread over the image
	static int AverageGray(const QImage& image);

private:
	QImage m_oBest;
	int m_nBestGray = -1;
	int m_nFrames = 0;
};

#endif // POSTERFRAME_H
