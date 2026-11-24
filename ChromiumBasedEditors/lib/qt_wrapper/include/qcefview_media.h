/*
 * Copyright (C) Ascensio System SIA, 2009-2026
 *
 * This program is a free software product. You can redistribute it and/or
 * modify it under the terms of the GNU Affero General Public License (AGPL)
 * version 3 as published by the Free Software Foundation, together with the
 * additional terms provided in the LICENSE file.
 *
 * This program is distributed WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. For
 * details, see the GNU AGPL at: https://www.gnu.org/licenses/agpl-3.0.html
 *
 * You can contact Ascensio System SIA by email at info@onlyoffice.com
 * or by postal mail at 20A-6 Ernesta Birznieka-Upisha Street, Riga,
 * LV-1050, Latvia, European Union.
 *
 * The interactive user interfaces in modified versions of the Program
 * are required to display Appropriate Legal Notices in accordance with
 * Section 5 of the GNU AGPL version 3.
 *
 * No trademark rights are granted under this License.
 *
 * All non-code elements of the Product, including illustrations,
 * icon sets, and technical writing content, are licensed under the
 * Creative Commons Attribution-ShareAlike 4.0 International License:
 * https://creativecommons.org/licenses/by-sa/4.0/legalcode
 *
 * This license applies only to such non-code elements and does not
 * modify or replace the licensing terms applicable to the Program's
 * source code, which remains licensed under the GNU Affero General
 * Public License v3.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 */

/*
 * SPDX-FileCopyrightText: Euro-Office contributors
 * Modified by Euro-Office contributors, see MODIFICATIONS.txt
 */

#ifndef QCEFWEBVIEW_MEDIA_H
#define QCEFWEBVIEW_MEDIA_H

#include "./qcefview.h"
#include "../../../videoplayerlib/qascvideoview.h"

class DESKTOP_DECL QCefView_Media : public QCefView
{
	Q_OBJECT

public:
	QCefView_Media(QWidget* parent, const QSize& size = QSize());
	virtual ~QCefView_Media();

	virtual void OnMediaStart(NSEditorApi::CAscExternalMedia* data);
	virtual void OnMediaEnd(bool isFromResize = false);
	virtual void OnMediaPlayerCommand(NSEditorApi::CAscExternalMediaPlayerCommand* data);

	void showMediaControl(NSEditorApi::CAscExternalMediaPlayerCommand* data);
	void hideMediaControl();
	void updateGeometry(NSEditorApi::CAscExternalMediaPlayerCommand* data);
	void setMediaGeometry(NSEditorApi::CAscExternalMediaPlayerCommand* data, int xOffset, int yOffset);
	void grabPosterFrame(const std::wstring& sVideoFile);

protected:
	virtual void hideEvent(QHideEvent* e) override;
	virtual void showEvent(QShowEvent* e) override;

	QAscVideoView* m_pMediaView;
	// visibility of the player and its footer before this view was hidden
	bool m_bMediaViewWasVisible;
	bool m_bFooterWasVisible;

protected Q_SLOTS:
	void onMediaKeyDown(int key, Qt::KeyboardModifiers mods);
};

#endif  // QCEFWEBVIEW_MEDIA_H
