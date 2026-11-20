// ScintillaOT.cxx - Scintilla's editor in a NAppGUI View, on GemX
//
// This file is distributed under the GPL, version 2 or at your
// option any later version.  See doc/license.txt for details.
//
// ScintillaBase, Scintilla's editor, with what it leaves to its platform
// (as ScintillaGTK and ScintillaQt do theirs): a View with scroll bars
// (view_custom) that it paints in OnDraw, through the cairo context
// NAppGUI's view draws with (PlatGemX.cxx's Surface); the left button
// pressed, dragged and let go; the wheel; the keys -- a character
// (EvKey's ch, the bare-metal edition's, the keyboard's charset's byte made Unicode)
// typed as UTF-8, any other key Scintilla's (its key map: arrows, Home,
// Ctrl+arrows, Backspace, ...); the scroll bars: Scintilla's top line and
// x offset the view's scroll, a line the vertical bar's step.  The
// clipboard is GEM's scrap (otclip.c), the timers sciview_tick's, called
// by the program's update (osmain_sync).  No call tips, no context menu,
// no autocompletion list: NOTEPAD.PRG uses none.

#include <cassert>
#include <cstddef>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cmath>
#include <ctime>
#include <stdexcept>
#include <new>
#include <string>
#include <string_view>
#include <vector>
#include <map>
#include <set>
#include <optional>
#include <algorithm>
#include <memory>
#include <chrono>

#include <cairo.h>
#include <nappgui.h>
#include <draw2d/dctxh.h>

#include "ScintillaTypes.h"
#include "ScintillaMessages.h"
#include "ScintillaStructures.h"
#include "ILoader.h"
#include "ILexer.h"

#include "Debugging.h"
#include "Geometry.h"
#include "Platform.h"

#include "Scintilla.h"
#include "CharacterCategoryMap.h"
#include "Position.h"
#include "UniqueString.h"
#include "SplitVector.h"
#include "Partitioning.h"
#include "RunStyles.h"
#include "ContractionState.h"
#include "CellBuffer.h"
#include "CallTip.h"
#include "KeyMap.h"
#include "Indicator.h"
#include "LineMarker.h"
#include "Style.h"
#include "ViewStyle.h"
#include "CharClassify.h"
#include "Decoration.h"
#include "CaseFolder.h"
#include "Document.h"
#include "CaseConvert.h"
#include "UniConversion.h"
#include "Selection.h"
#include "PositionCache.h"
#include "EditModel.h"
#include "MarginView.h"
#include "EditView.h"
#include "Editor.h"
#include "AutoComplete.h"
#include "ScintillaBase.h"

#include "otplat.h"

// Scintilla's names first (its Window, Font, Menu, ListBox, not NAppGUI's,
// which are ::Window ...)
namespace Scintilla::Internal {

namespace {

unsigned int Now() noexcept {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return static_cast<unsigned int>(ts.tv_sec * 1000U + ts.tv_nsec / 1000000U);
}

KeyMod KeyModOf(uint32_t m) noexcept {
	return ModifierFlags((m & ekMKEY_SHIFT) != 0, (m & ekMKEY_CONTROL) != 0, (m & ekMKEY_ALT) != 0);
}

// NAppGUI's keys, Scintilla's: the keys its key map knows, the letters and
// digits as their capitals (Ctrl+letter)
int KeyOf(vkey_t key) noexcept {
	static const struct { vkey_t v; int k; } table[] = {
		{ekKEY_DOWN, static_cast<int>(Keys::Down)}, {ekKEY_UP, static_cast<int>(Keys::Up)},
		{ekKEY_LEFT, static_cast<int>(Keys::Left)}, {ekKEY_RIGHT, static_cast<int>(Keys::Right)},
		{ekKEY_HOME, static_cast<int>(Keys::Home)}, {ekKEY_END, static_cast<int>(Keys::End)},
		{ekKEY_PAGEUP, static_cast<int>(Keys::Prior)}, {ekKEY_PAGEDOWN, static_cast<int>(Keys::Next)},
		{ekKEY_SUPR, static_cast<int>(Keys::Delete)}, {ekKEY_INSERT, static_cast<int>(Keys::Insert)},
		{ekKEY_ESCAPE, static_cast<int>(Keys::Escape)}, {ekKEY_BACK, static_cast<int>(Keys::Back)},
		{ekKEY_TAB, static_cast<int>(Keys::Tab)}, {ekKEY_RETURN, static_cast<int>(Keys::Return)},
		{ekKEY_NUMRET, static_cast<int>(Keys::Return)}, {ekKEY_NUMADD, static_cast<int>(Keys::Add)},
		{ekKEY_NUMMINUS, static_cast<int>(Keys::Subtract)}, {ekKEY_NUMDIV, static_cast<int>(Keys::Divide)},
		{ekKEY_A, 'A'}, {ekKEY_B, 'B'}, {ekKEY_C, 'C'}, {ekKEY_D, 'D'}, {ekKEY_E, 'E'}, {ekKEY_F, 'F'},
		{ekKEY_G, 'G'}, {ekKEY_H, 'H'}, {ekKEY_I, 'I'}, {ekKEY_J, 'J'}, {ekKEY_K, 'K'}, {ekKEY_L, 'L'},
		{ekKEY_M, 'M'}, {ekKEY_N, 'N'}, {ekKEY_O, 'O'}, {ekKEY_P, 'P'}, {ekKEY_Q, 'Q'}, {ekKEY_R, 'R'},
		{ekKEY_S, 'S'}, {ekKEY_T, 'T'}, {ekKEY_U, 'U'}, {ekKEY_V, 'V'}, {ekKEY_W, 'W'}, {ekKEY_X, 'X'},
		{ekKEY_Y, 'Y'}, {ekKEY_Z, 'Z'}, {ekKEY_0, '0'}, {ekKEY_1, '1'}, {ekKEY_2, '2'}, {ekKEY_3, '3'},
		{ekKEY_4, '4'}, {ekKEY_5, '5'}, {ekKEY_6, '6'}, {ekKEY_7, '7'}, {ekKEY_8, '8'}, {ekKEY_9, '9'},
		{ekKEY_LCURLY, '['}, {ekKEY_RCURLY, ']'}, {ekKEY_MINUS, '-'}, {ekKEY_PLUS, '='},
	};
	for (const auto &e : table)
		if (e.v == key)
			return e.k;
	return 0;
}

}

class ScintillaOT : public ScintillaBase {
public:
	View *view = nullptr;
	SciView *owner = nullptr;
	void *notifyData = nullptr;
	FPtr_scinotify notifyFunc = nullptr;
	bool capture = false;
	bool scrolling = false;                 // the scroll bars being set by the editor itself
	bool drawing = false;                   // in OnDraw
	bool dueRedraw = false, dueBars = false; // what Flush has to do
	real32_t barsW = -1, barsH = -1, barsLine = 0, barsChar = 0, shownY = -1, shownX = -1;
	bool barsH_shown = true;
	real32_t clientW = 0, clientH = 0;      // the content, as the last OnDraw saw it
	unsigned int deadline[static_cast<int>(TickReason::platform) + 1] = {};
	unsigned int period[static_cast<int>(TickReason::platform) + 1] = {};

	explicit ScintillaOT(View *view_, SciView *owner_) : view(view_), owner(owner_) {
		wMain = view;
	}
	~ScintillaOT() override = default;

	// ---- what ScintillaBase leaves to its platform ----

	void Initialise() override {}

	// NAppGUI's view draws at once when told to (osgui/gemx: _oswindow_redraw_rect), its scroll bars too:
	// what Scintilla asks of them while it works or paints is noted, and done once its work is over (Flush)
	void SetVerticalScrollPos() override {
		dueBars = true;
	}
	void SetHorizontalScrollPos() override {
		dueBars = true;
	}
	bool ModifyScrollBars(Sci::Line nMax, Sci::Line nPage) override {
		(void)nPage;
		const real32_t lh = static_cast<real32_t>(vs.lineHeight);
		const real32_t height = static_cast<real32_t>(nMax + 1) * lh;
		const real32_t width = static_cast<real32_t>(Wrapping() ? 0 : std::max(scrollWidth, 0));
		const real32_t charWidth = static_cast<real32_t>(std::max(1.0, vs.styles[StyleDefault].aveCharWidth));
		const bool changed = width != barsW || height != barsH || lh != barsLine || charWidth != barsChar;
		barsW = width, barsH = height, barsLine = lh, barsChar = charWidth;
		dueBars = true;
		return changed;
	}
	void Invalidate() {
		dueRedraw = true;
	}
	// the scroll bars and the view brought to what the editor says, once it is done
	void Flush() {
		if (drawing)
			return;
		if (dueBars) {
			dueBars = false;
			const real32_t y = static_cast<real32_t>(topLine) * static_cast<real32_t>(vs.lineHeight);
			const real32_t x = static_cast<real32_t>(xOffset);
			scrolling = true;
			if (barsW >= 0)
				view_content_size(view, S2Df{barsW, barsH}, S2Df{barsChar, barsLine});
			if (barsH_shown == Wrapping()) {
				barsH_shown = !Wrapping();
				view_scroll_visible(view, barsH_shown, true);
			}
			view_scroll_y(view, y);
			view_scroll_x(view, x);
			scrolling = false;
			dueRedraw = true;
		}
		if (dueRedraw) {
			dueRedraw = false;
			view_update(view);
		}
	}
	void Copy() override {
		if (!sel.Empty()) {
			SelectionText st;
			CopySelectionRange(&st);
			CopyToClipboard(st);
		}
	}
	void Paste() override {
		size_t len = 0;
		char *text = otplat_clip_get(&len);
		if (!text)
			return;
		std::string s(text, len);
		std::free(text);
		// the scrap's line ends the document's, its bytes UTF-8 (the scrap is UTF-8, D20)
		s = Document::TransformLineEnds(s, pdoc->eolMode);
		UndoGroup ug(pdoc);
		ClearSelection(multiPasteMode == MultiPaste::Each);
		InsertPasteShape(s, PasteShape::stream);
		EnsureCaretVisible();
	}
	void ClaimSelection() override {}
	void NotifyChange() override {}
	void NotifyParent(NotificationData scn) override {
		scn.nmhdr.hwndFrom = view;
		scn.nmhdr.idFrom = GetCtrlID();
		if (notifyFunc)
			notifyFunc(notifyData, owner, reinterpret_cast<const SCNotification *>(&scn));
	}
	void CopyToClipboard(const SelectionText &selectedText) override {
		std::string s(selectedText.Data(), selectedText.Length());
		otplat_clip_put(s.data(), s.length());
	}
	void SetMouseCapture(bool on) override {
		capture = on;
	}
	bool HaveMouseCapture() override {
		return capture;
	}
	std::string UTF8FromEncoded(std::string_view encoded) const override {
		return std::string(encoded);
	}
	std::string EncodedFromUTF8(std::string_view utf8) const override {
		return std::string(utf8);
	}
	sptr_t DefWndProc(Message, uptr_t, sptr_t) override {
		return 0;
	}
	void CreateCallTipWindow(PRectangle) override {}
	void AddToPopUp(const char *, int, bool) override {}

	// the timers: a deadline each, sciview_tick looks
	bool FineTickerRunning(TickReason reason) override {
		return period[static_cast<int>(reason)] != 0;
	}
	void FineTickerStart(TickReason reason, int millis, int) override {
		const int r = static_cast<int>(reason);
		period[r] = millis > 0 ? static_cast<unsigned int>(millis) : 1;
		deadline[r] = Now() + period[r];
	}
	void FineTickerCancel(TickReason reason) override {
		period[static_cast<int>(reason)] = 0;
	}
	void Tick() {
		const unsigned int now = Now();
		for (int r = 0; r <= static_cast<int>(TickReason::platform); r++) {
			if (period[r] != 0 && static_cast<int>(now - deadline[r]) >= 0) {
				deadline[r] = now + period[r];
				TickFor(static_cast<TickReason>(r));
			}
		}
		if (idler.state)
			IdleWork();
		Flush();
	}

	sptr_t WndProc(Message iMessage, uptr_t wParam, sptr_t lParam) override {
		sptr_t r = 0;
		try {
			r = ScintillaBase::WndProc(iMessage, wParam, lParam);
		} catch (std::bad_alloc &) {
			errorStatus = Status::BadAlloc;
		} catch (...) {
			errorStatus = Status::Failure;
		}
		return r;
	}

	// ---- the view's events ----

	void Draw(const EvDraw *p) {
		cairo_t *cr = static_cast<cairo_t *>(dctx_native(p->ctx));
		if (!cr)
			return;
		// NAppGUI's context is the content's, scrolled: the editor scrolls itself
		drawing = true;
		cairo_save(cr);
		cairo_translate(cr, p->x, p->y);
		if (p->width != clientW || p->height != clientH) {
			clientW = p->width;
			clientH = p->height;
			ChangeSize();
		}
		paintState = PaintState::painting;
		double x1, y1, x2, y2;
		cairo_clip_extents(cr, &x1, &y1, &x2, &y2);
		rcPaint = PRectangle(x1, y1, x2, y2);
		const PRectangle rcClient = GetClientRectangle();
		paintingAllText = rcPaint.Contains(rcClient);
		std::unique_ptr<Surface> surface(Surface::Allocate(Technology::Default));
		surface->Init(cr, view);
		Paint(surface.get(), rcPaint);
		surface->Release();
		cairo_restore(cr);
		if (paintState == PaintState::abandoned)
			dueRedraw = true;               // the styling reached past what was painted: again, after
		paintState = PaintState::notPainting;
		drawing = false;
	}
	void Size() {
		real32_t w = 0, h = 0;
		otplat_client_size(view, &w, &h);
		if (w != clientW || h != clientH) {
			clientW = w;
			clientH = h;
			ChangeSize();
		}
	}
	Point PointOf(const EvMouse *p) const noexcept {
		// the content's coordinates, the scroll added: the client's
		V2Df pos;
		view_viewport(view, &pos, nullptr);
		return Point(p->x - pos.x, p->y - pos.y);
	}
	void Down(const EvMouse *p) {
		if (p->button != ekGUI_MOUSE_LEFT)
			return;
		ButtonDownWithModifiers(PointOf(p), Now(), KeyModOf(p->modifiers));
	}
	void Drag(const EvMouse *p) {
		ButtonMoveWithModifiers(PointOf(p), Now(), KeyModOf(p->modifiers));
	}
	void Up(const EvMouse *p) {
		ButtonUpWithModifiers(PointOf(p), Now(), KeyModOf(p->modifiers));
	}
	void Wheel(const EvWheel *p) {
		// NAppGUI's dy > 0: away from the user, towards the text's top
		const Sci::Line lines = p->dy > 0 ? -3 : 3;
		ScrollTo(topLine + lines);
	}
	void Key(const EvKey *p) {
		const bool ctrl = (p->modifiers & ekMKEY_CONTROL) != 0;
		const bool alt = (p->modifiers & ekMKEY_ALT) != 0;
		if (p->ch >= 32 && !ctrl && !alt && p->key != ekKEY_TAB && p->key != ekKEY_RETURN &&
		    p->key != ekKEY_NUMRET && p->key != ekKEY_BACK && p->key != ekKEY_ESCAPE) {
			char utf8[UTF8MaxBytes + 1];
			UTF8FromUTF32Character(static_cast<int>(p->ch), utf8);
			InsertCharacter(std::string_view(utf8, std::strlen(utf8)), CharacterSource::DirectInput);
			return;
		}
		const int key = KeyOf(p->key);
		if (key == 0)
			return;
		bool consumed = false;
		KeyDownWithModifiers(static_cast<Keys>(key), KeyModOf(p->modifiers), &consumed);
	}
	real32_t Scroll(const EvScroll *p, real32_t wanted) {
		if (scrolling)
			return wanted;
		if (p->orient == ekGUI_VERTICAL) {
			const real32_t lh = static_cast<real32_t>(std::max(1, vs.lineHeight));
			const Sci::Line line = static_cast<Sci::Line>(std::floor(wanted / lh + 0.5f));
			scrolling = true;
			ScrollTo(line, false);
			scrolling = false;
			return static_cast<real32_t>(topLine) * lh;
		}
		scrolling = true;
		HorizontalScrollTo(static_cast<int>(wanted));
		scrolling = false;
		return static_cast<real32_t>(xOffset);
	}
	void Focus(bool on) {
		SetFocusState(on);
	}
	void End() {
		Finalise();
	}
};

}

using namespace Scintilla;
using namespace Scintilla::Internal;

struct _sciview_t {
	View *view;
	ScintillaOT *sci;
};

namespace {

// the view's end, the editor's (the layout's view is the window's, destroyed with it)
void i_destroy(SciView **s) {
	if (s && *s) {
		(*s)->sci->End();
		delete (*s)->sci;
		delete *s;
		*s = nullptr;
	}
}

void i_OnDraw(SciView *s, Event *e) {
	s->sci->Draw(event_params(e, EvDraw));
}

void i_OnSize(SciView *s, Event *e) {
	(void)e;
	s->sci->Size();
	s->sci->Flush();
}

void i_OnDown(SciView *s, Event *e) {
	s->sci->Down(event_params(e, EvMouse));
	s->sci->Flush();
}

void i_OnDrag(SciView *s, Event *e) {
	s->sci->Drag(event_params(e, EvMouse));
	s->sci->Flush();
}

void i_OnUp(SciView *s, Event *e) {
	s->sci->Up(event_params(e, EvMouse));
	s->sci->Flush();
}

void i_OnWheel(SciView *s, Event *e) {
	s->sci->Wheel(event_params(e, EvWheel));
	s->sci->Flush();
}

void i_OnKeyDown(SciView *s, Event *e) {
	s->sci->Key(event_params(e, EvKey));
	s->sci->Flush();
}

void i_OnFocus(SciView *s, Event *e) {
	s->sci->Focus(*event_params(e, bool_t) == TRUE);
	s->sci->Flush();
}

void i_OnScroll(SciView *s, Event *e) {
	const EvScroll *p = event_params(e, EvScroll);
	real32_t *r = event_result(e, real32_t);
	*r = s->sci->Scroll(p, *r);
	s->sci->dueBars = false;                // the bar is where the person put it; the view drawn by NAppGUI
}

}

SciView *sciview_create(void) {
	SciView *s = new SciView;
	s->view = view_custom(TRUE, FALSE);
	s->sci = new ScintillaOT(s->view, s);
	SciView *d = s;
	view_data(s->view, &d, i_destroy, SciView);
	view_allow_tab(s->view, TRUE);
	view_OnDraw(s->view, listener(s, i_OnDraw, SciView));
	view_OnSize(s->view, listener(s, i_OnSize, SciView));
	view_OnDown(s->view, listener(s, i_OnDown, SciView));
	view_OnDrag(s->view, listener(s, i_OnDrag, SciView));
	view_OnUp(s->view, listener(s, i_OnUp, SciView));
	view_OnWheel(s->view, listener(s, i_OnWheel, SciView));
	view_OnKeyDown(s->view, listener(s, i_OnKeyDown, SciView));
	view_OnFocus(s->view, listener(s, i_OnFocus, SciView));
	view_OnScroll(s->view, listener(s, i_OnScroll, SciView));
	return s;
}

View *sciview_view(SciView *sci) {
	return sci->view;
}

intptr_t sciview_send(SciView *sci, unsigned int msg, uintptr_t wparam, intptr_t lparam) {
	// what it asks of the view done at the next tick, once for all the program's messages
	return sci->sci->WndProc(static_cast<Message>(msg), wparam, lparam);
}

void otplat_invalidate(View *view) {
	SciView *s = view_get_data(view, SciView);
	if (s && s->sci)
		s->sci->Invalidate();
}

void sciview_OnNotify(SciView *sci, void *data, FPtr_scinotify func) {
	sci->sci->notifyData = data;
	sci->sci->notifyFunc = func;
}

void sciview_tick(SciView *sci) {
	sci->sci->Tick();
}

void sciview_focus(SciView *sci, ::Window *window) {
	window_focus(window, guicontrol(sci->view));
}

void otplat_client_size(View *view, real32_t *width, real32_t *height) {
	// as the last OnDraw had it, else the view less its scroll bars
	const SciView *s = view_get_data(view, SciView);
	if (s && s->sci && s->sci->clientW > 0) {
		*width = s->sci->clientW;
		*height = s->sci->clientH;
		return;
	}
	S2Df size{0, 0};
	view_viewport(view, nullptr, &size);
	real32_t bw = 0, bh = 0;
	view_scroll_size(view, &bw, &bh);
	*width = size.width - bw;
	*height = size.height - bh;
	if (*width < 0)
		*width = 0;
	if (*height < 0)
		*height = 0;
}
