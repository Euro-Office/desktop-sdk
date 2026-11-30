/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include "qmediaposter.h"
#include "posterframe.h"

#include <QtGlobal>

#if !defined(USE_VLC_LIBRARY) && QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)

#include <QImage>
#include <QMediaPlayer>
#include <QSaveFile>
#include <QTimer>
#include <QUrl>
#include <QVideoFrame>
#include <QVideoSink>

namespace
{
	// give up when the video cannot be opened or played in this time
	const int c_nTimeoutMs = 10000;

	class CPosterGrabber : public QObject
	{
	public:
		CPosterGrabber(const QString& sVideoFile, const QString& sPosterFile, QObject* context, std::function<void(bool)> onDone)
			: QObject(context), m_sPosterFile(sPosterFile), m_fOnDone(std::move(onDone))
		{
			m_pPlayer = new QMediaPlayer(this);
			m_pSink = new QVideoSink(this);
			// no audio output: the video is decoded silently
			m_pPlayer->setVideoSink(m_pSink);

			QObject::connect(m_pSink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame& frame) {
				onFrame(frame);
			});
			QObject::connect(m_pPlayer, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
				switch (status)
				{
				case QMediaPlayer::LoadedMedia:
					if (m_pPlayer->hasVideo())
						m_pPlayer->play();
					else
						finish();
					break;
				case QMediaPlayer::EndOfMedia:
				case QMediaPlayer::InvalidMedia:
					finish();
					break;
				default:
					break;
				}
			});
			QObject::connect(m_pPlayer, &QMediaPlayer::errorOccurred, this, [this]() {
				finish();
			});

			m_oTimer.setSingleShot(true);
			QObject::connect(&m_oTimer, &QTimer::timeout, this, [this]() {
				finish();
			});
			m_oTimer.start(c_nTimeoutMs);

			m_pPlayer->setSource(QUrl::fromLocalFile(sVideoFile));
		}

	private:
		void onFrame(const QVideoFrame& frame)
		{
			if (m_bFinished || !frame.isValid())
				return;

			if (m_oPicker.AddFrame(frame.toImage(), frame.startTime()))
				finish();
		}

		void finish()
		{
			if (m_bFinished)
				return;
			m_bFinished = true;
			m_oTimer.stop();
			QObject::disconnect(m_pSink, nullptr, this, nullptr);
			QObject::disconnect(m_pPlayer, nullptr, this, nullptr);
			m_pPlayer->stop();

			bool bSaved = false;
			QImage image = m_oPicker.Poster();
			if (!image.isNull())
			{
				// replace the placeholder poster only with a complete file
				QSaveFile oFile(m_sPosterFile);
				if (oFile.open(QIODevice::WriteOnly) && image.save(&oFile, "PNG"))
					bSaved = oFile.commit();
				else
					oFile.cancelWriting();
			}

			if (m_fOnDone)
				m_fOnDone(bSaved);
			deleteLater();
		}

		QMediaPlayer* m_pPlayer = nullptr;
		QVideoSink* m_pSink = nullptr;
		QTimer m_oTimer;
		QString m_sPosterFile;
		std::function<void(bool)> m_fOnDone;
		CPosterFramePicker m_oPicker;
		bool m_bFinished = false;
	};
}

void QMediaPoster::Grab(const QString& sVideoFile, const QString& sPosterFile, QObject* context, std::function<void(bool)> onDone)
{
	new CPosterGrabber(sVideoFile, sPosterFile, context, std::move(onDone));
}

#else

void QMediaPoster::Grab(const QString& sVideoFile, const QString& sPosterFile, QObject* context, std::function<void(bool)> onDone)
{
	Q_UNUSED(sVideoFile);
	Q_UNUSED(sPosterFile);
	Q_UNUSED(context);
	if (onDone)
		onDone(false);
}

#endif
