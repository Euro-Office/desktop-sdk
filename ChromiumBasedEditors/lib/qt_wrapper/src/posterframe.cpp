/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include "posterframe.h"

bool CPosterFramePicker::AddFrame(const QImage& image, qint64 nStartUs)
{
	if (image.isNull())
		return false;

	++m_nFrames;
	int nGray = AverageGray(image);
	if (nGray > m_nBestGray)
	{
		m_nBestGray = nGray;
		m_oBest = image;
	}

	return nGray >= c_nDarkLevel || m_nFrames >= c_nSearchFrames || nStartUs >= c_nSearchUs;
}

QImage CPosterFramePicker::Poster() const
{
	if (m_oBest.isNull())
		return QImage();

	QImage image = m_oBest.convertToFormat(QImage::Format_RGB888);
	if (image.width() > c_nMaxSide || image.height() > c_nMaxSide)
		image = image.scaled(c_nMaxSide, c_nMaxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	return image;
}

int CPosterFramePicker::AverageGray(const QImage& image)
{
	const int nSteps = 32;
	int nW = image.width();
	int nH = image.height();
	qint64 nSum = 0;
	int nCount = 0;
	for (int j = 0; j < nSteps; ++j)
	{
		int y = (int)(((qint64)(2 * j + 1) * nH) / (2 * nSteps));
		for (int i = 0; i < nSteps; ++i)
		{
			int x = (int)(((qint64)(2 * i + 1) * nW) / (2 * nSteps));
			nSum += qGray(image.pixel(x, y));
			++nCount;
		}
	}
	return nCount ? (int)(nSum / nCount) : 0;
}
