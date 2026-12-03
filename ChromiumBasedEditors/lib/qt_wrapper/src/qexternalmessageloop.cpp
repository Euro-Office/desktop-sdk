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

#include "./../include/qexternalmessageloop.h"
#include "./../include/qcefview.h"
#include <QGuiApplication>

QExternalMessageLoop::QExternalMessageLoop(CAscApplicationManager* manager)
{
	m_manager = manager;
	m_timer.setSingleShot(true);
	QObject::connect(&m_timer, SIGNAL(timeout()), this, SLOT(slot_onTimeout()), Qt::QueuedConnection);
	QObject::connect(this, SIGNAL(onExecuteCommand(void*)), this, SLOT(slot_onExecuteCommand(void*)), Qt::QueuedConnection);

	if (QGuiApplication::platformName() == "wayland") {
		// On Wayland, the Qt event dispatcher can go into deep sleep when there is no user input,
		// stalling QueuedConnection events and starving the CEF message pump.
		// A 16ms heartbeat timer forces the event loop to wake up and process CEF queues at 60Hz.
		m_wayland_poller = new QTimer(this);
		m_wayland_poller->setInterval(16);
		QObject::connect(m_wayland_poller, &QTimer::timeout, this, [manager](){
			manager->ExternalMessageLoop_OnTimeout();   // pump CEF (may stage frames)
			// Repaint any view whose OnPaint staged a frame and drive the
			// Wayland frame-callback handshake. Runs at the top of the loop
			// (non-reentrant), never from inside a CEF callback.
			QCefView::FlushDirtyWaylandViews();
		});
		m_wayland_poller->start();
	}
}
QExternalMessageLoop::~QExternalMessageLoop()
{
	m_timer.stop();
	if (m_wayland_poller) {
		m_wayland_poller->stop();
	}
}

void QExternalMessageLoop::Run()
{
	QApplication::instance()->exec();
}
void QExternalMessageLoop::Execute(void* message)
{
	emit onExecuteCommand(message);
}
void QExternalMessageLoop::SetTimer(long delay)
{
	m_timer.start((int)delay);
}
void QExternalMessageLoop::KillTimer()
{
	m_timer.stop();
}
void QExternalMessageLoop::Exit()
{
	QApplication::instance()->quit();
}

void QExternalMessageLoop::slot_onExecuteCommand(void* message)
{
	m_manager->ExternalMessageLoop_OnExecute(message);
}
void QExternalMessageLoop::slot_onTimeout()
{
	m_manager->ExternalMessageLoop_OnTimeout();
}
