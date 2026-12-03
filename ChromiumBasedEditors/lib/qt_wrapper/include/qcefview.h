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

#ifndef QCEFWEBVIEW_H
#define QCEFWEBVIEW_H

#include <QWindow>
#include <QWidget>
#include <QStyleOption>
#include <QCloseEvent>
#include <QDebug>
#include <QPointer>

#include <QImage>
#include <QGuiApplication>
#include <QScreen>
#include <QTimer>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QTouchEvent>
#include <QAtomicInt>
#include <QList>
#include <QOpenGLWidget>


#include "./../../include/cefview.h"
#include "./../../include/applicationmanager.h"
#include "./../src/touchtracker.h"

class QCefViewProps;

// Wayland-only presenter for the CEF off-screen buffer. Rendering through a GL
// surface makes the swap itself the wl_surface_commit, which participates in
// the compositor's frame-callback / vsync loop natively -- so the raster
// backing-store "commit never completes until input" deadlock cannot occur.
// It is a mouse-transparent, non-focusable child that fully overlays its
// QCefView parent; all input continues to be handled by QCefView.
class QCefGLWidget : public QOpenGLWidget
{
	Q_OBJECT
public:
	explicit QCefGLWidget(QWidget* parent);
	// Stage a new frame (deep-copied by the caller) and schedule a GL repaint.
	void SetFrame(const QImage& image);

protected:
	virtual void paintGL() override;

private:
	QImage m_frame;
};

class DESKTOP_DECL QCefView : public QWidget, public CCefViewWidgetImpl
{
	Q_OBJECT

Q_SIGNALS:
	void onDropFiles(QList<QString> files);

public:
	QCefView(QWidget* parent, const QSize& initial_size = QSize());
	virtual ~QCefView();

	// focus
	virtual void focusInEvent(QFocusEvent* e) override;
	virtual void focusOutEvent(QFocusEvent* e) override;
	virtual bool focusNextPrevChild(bool next) override;

	// move/resize
	virtual void resizeEvent(QResizeEvent* e) override;
	virtual void moveEvent(QMoveEvent* e) override;
	virtual void showEvent(QShowEvent* e) override;

	// input events for OSR
	virtual void mousePressEvent(QMouseEvent *event) override;
	virtual void mouseReleaseEvent(QMouseEvent *event) override;
	virtual void mouseDoubleClickEvent(QMouseEvent *event) override;
	virtual void mouseMoveEvent(QMouseEvent *event) override;
	virtual void wheelEvent(QWheelEvent *event) override;
	virtual void keyPressEvent(QKeyEvent *event) override;
	virtual void keyReleaseEvent(QKeyEvent *event) override;
	virtual void inputMethodEvent(QInputMethodEvent *event) override;
	// Wayland: inserts the system clipboard text into the focused field
	void PasteClipboardText();
	virtual QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
	// Wayland: touch screen input goes to CEF as touch (see ForwardTouchEvent)
	virtual bool event(QEvent* e) override;

	// drag'n'drop
#if defined (_LINUX) && !defined(_MAC)
	virtual void dragEnterEvent(QDragEnterEvent *e) override;
	virtual void dragLeaveEvent(QDragLeaveEvent *e) override;
	virtual void dropEvent(QDropEvent *e) override;
	NSEditorApi::CAscLocalDragDropData* convertMimeData(const QMimeData *pMimeData);
#endif

	virtual void UpdateSize() override;

	// After create
	virtual void AfterCreate() override;

	// close
	virtual void closeEvent(QCloseEvent *e) override;

	// work with cefview
	CCefView* GetCefView();
	void Create(CAscApplicationManager* pManager, CefViewWrapperType eType);
	void CreateReporter(CAscApplicationManager* pManager, CAscReporterData* data);

	// multimedia
	virtual void OnMediaStart(NSEditorApi::CAscExternalMedia* data);
	virtual void OnMediaEnd(bool isFromResize = false);
	virtual void OnMediaPlayerCommand(NSEditorApi::CAscExternalMediaPlayerCommand* data);

	// events
	virtual void OnLoaded() override;
	virtual void OnRelease() override;

	// get natural view
	QWidget* GetViewWidget();

	// background color
	void SetBackgroundCefColor(unsigned char r, unsigned char g, unsigned char b);
	virtual void paintEvent(QPaintEvent *event) override;

	virtual double GetDeviceScaleFactor() override;
	virtual double GetUIScalePercentage() override;
	virtual bool IsWayland() override;
	virtual void OnPaint(const void* buffer, int width, int height) override;
	virtual void GetWidgetScreenPosition(int& screenX, int& screenY) override;
	virtual void SetClipboardData(const std::wstring& sJson) override;
	virtual std::wstring GetClipboardData() override;
	virtual void SetCursorType(int cursorType) override;
	virtual void SetCursorCustom(const void* buffer, int width, int height, int hotspotX, int hotspotY) override;
	virtual void OnVirtualKeyboardRequested(bool show) override;

	// Wayland: called from the external message loop poller (top of loop,
	// non-reentrant) after CEF is pumped. Repaints any view whose OnPaint
	// staged a new frame and drives the frame-callback handshake so the
	// commit is synchronized to the compositor. Must never be called from
	// inside a CEF callback (e.g. OnPaint).
	static void FlushDirtyWaylandViews();

	// check support z-index
	static bool IsSupportLayers();
	void SetCaptionMaskSize(int);

	virtual bool eventFilter(QObject *watched, QEvent *event) override;

	bool setFocusToCef();

protected:
	CCefView* m_pCefView;
	QPointer<QWidget> m_pOverride;
	QCefViewProps* m_pProperties;
	
	QImage m_imageBuffer;
	bool m_isWayland;

	// Wayland click-count tracking (mirrors Qt's own multi-click detection,
	// which native OSR input forwarding bypasses). Needed because Qt's
	// Wayland backend delivers an ordinary mousePressEvent for every
	// physical click -- including the second click of a double-click --
	// so the correct click count must be computed here and forwarded to
	// CEF on both press and release; it cannot be inferred from Qt event
	// type alone (see mouseDoubleClickEvent).
	qint64 m_lastClickTimeMs = 0;
	QPoint m_lastClickPos;
	int m_clickCount = 0;

	// Wayland: touch points CEF currently knows as pressed (see ForwardTouchEvent)
	CTouchTracker m_touchTracker;
	bool ForwardTouchEvent(QTouchEvent* event);
	void CancelTouchPoints();
	void SendTouchEvents(const std::vector<CTouchTracker::Event>& events, int modifiers);

	// Wayland: whether CEF has an input method composition (preedit) in
	// progress (see inputMethodEvent).
	bool m_imeComposing = false;
	void FinishImeComposition();

	// Wayland: GL presenter overlaying this view (see QCefGLWidget). null on
	// other platforms and until Init() runs.
	QCefGLWidget* m_pGLView = nullptr;
	// Top-level window m_pGLView was created for (see showEvent).
	QPointer<QWidget> m_pGLViewWindow;

	// Set by OnPaint when a new frame is staged; cleared by the poller.
	QAtomicInt m_dirty;

	// Registry of live Wayland views, so the message-loop poller can find
	// dirty views to drive the frame-callback handshake. Populated only on
	// Wayland; single-threaded access (main/UI thread).
	static QList<QCefView*> s_waylandViews;

	void Init();

	// Polls for a live desktop display-scale change. Neither moveEvent nor
	// resizeEvent fire on a pure OS-level scale change (confirmed live: no
	// re-injection occurred when the scale was changed in KDE's display
	// settings), so there is no Qt signal this code found to hook directly
	// -- poll and re-inject every tick instead; UpdateUIScalePercentage()
	// itself debounces against transient devicePixelRatio() misreads.
	QTimer* m_pUIScalePollTimer = nullptr;

	// Wayland only. A freshly created surface reports the compositor's
	// rounded integer scale (2.0 for a real 1.25 output) until the
	// fractional-scale protocol answers, ~90ms in. Applying a zoom derived
	// from that first reading makes the editor visibly jump 200% -> 125%
	// once it corrects. Started when the view is constructed; scale reads
	// are withheld until it passes, by which point the page is normally
	// still loading, so the correct zoom is the first one ever applied.
	QElapsedTimer m_uiScaleSettleClock;

Q_SIGNALS:
	void closeWidget(QCloseEvent *);
	void _loaded();
	void _closed();


protected Q_SLOTS:
	void _loadedSlot();
	void _closedSlot();

};

#if defined (_LINUX) && !defined(_MAC)

class DESKTOP_DECL QCefEmbedWindow : public QWindow
{
	Q_OBJECT

private:
	int m_nCaptionSize;

public:
	explicit QCefEmbedWindow(QPointer<QCefView> _qcef_parent, QWindow* _parent = NULL);
	void SetCaptionMaskSize(int);

protected:
	virtual void moveEvent(QMoveEvent*) override;
	virtual void resizeEvent(QResizeEvent*) override;
	virtual bool eventFilter(QObject *watched, QEvent *event) override;

private:
	QPointer<QCefView> qcef_parent;
};

#endif

#endif  // QCEFWEBVIEW_H
