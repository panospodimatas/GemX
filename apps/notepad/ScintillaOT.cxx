// ScintillaOT.cxx - Scintilla's editor in an AESXCL paint box, on GemX
//
// This file is distributed under the GPL, version 2 or at your
// option any later version.  See doc/license.txt for details.
//
// ScintillaBase, Scintilla's editor, with what it leaves to its platform
// (as ScintillaGTK and ScintillaQt do theirs), on AESXCL's components (X22):
// a TPaintBox it draws -- Scintilla paints with cairo (PlatGemX.cxx's
// Surface) into a picture of the paint box's size, the part it said was to
// be drawn again, and the paint box's OnPaint puts that picture on its
// canvas (ax_cv_pixels); the left button pressed, dragged and let go (the
// paint box's OnMouseDown, OnMouseMove, OnMouseUp; a double click by
// ax_mouse_clicks), the wheel (OnMouseWheel); the keys the program's
// form gives it (its KeyPreview: sciview_key, a key of Scintilla's key map --
// arrows, Home, Ctrl+arrows, Backspace ...; sciview_char, a character typed
// as UTF-8); the window's own sliders (AESXCL's ax_form_scrollbar: the GEM
// window's arrows and sliders; two TScrollBars beside it where the AES's
// windows have none, X11's and the web's), Scintilla's top line and x offset;
// the clipboard AESXCL's (otclip.c); the timers sciview_tick's, called by
// the program's TTimer (which runs on while a button is held: the scroll
// past an edge while selecting).  What Scintilla asks of the screen while
// it works is noted and done once its work is over (Flush).  No call tips,
// no context menu, no autocompletion list: NOTEPAD.PRG uses none.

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

namespace Scintilla::Internal {

namespace {

unsigned int Now() noexcept {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return static_cast<unsigned int>(ts.tv_sec * 1000U + ts.tv_nsec / 1000000U);
}

KeyMod KeyModOf(unsigned shift, bool ctrl = false) noexcept {
	return ModifierFlags((shift & AX_SSSHIFT) != 0, ctrl || (shift & AX_SSCTRL) != 0, (shift & AX_SSALT) != 0);
}

// GEM's keys (the PC's scan codes, as GemX's AES gives them), Scintilla's: 0 none; *ctrl the ST's own codes of
// keys with Control (gem/server/keyb.c, as TOS has them: Ctrl+Left 73h, Ctrl+Right 74h, Ctrl+End 75h, Ctrl+PgDn
// 76h, Ctrl+Home 77h, Ctrl+PgUp 84h, Ctrl+Up 8Dh, Ctrl+Down 91h)
int KeyOf(unsigned scan, unsigned shift, bool *ctrl) noexcept {
	*ctrl = false;
	switch (scan) {
	case 0x48: return static_cast<int>(Keys::Up);
	case 0x50: return static_cast<int>(Keys::Down);
	case 0x4B: return static_cast<int>(Keys::Left);
	case 0x4D: return static_cast<int>(Keys::Right);
	case 0x47: return static_cast<int>(Keys::Home);
	case 0x4F: case 0x61: return static_cast<int>(Keys::End);   // (61h: the ST's Undo, a PC's End on GemX)
	case 0x49: return static_cast<int>(Keys::Prior);
	case 0x51: return static_cast<int>(Keys::Next);
	case 0x53: return static_cast<int>(Keys::Delete);
	case 0x52: return static_cast<int>(Keys::Insert);
	case 0x01: return static_cast<int>(Keys::Escape);
	case 0x0E: return static_cast<int>(Keys::Back);
	case 0x0F: return (shift & AX_SSCTRL) ? 0 : static_cast<int>(Keys::Tab);    // (Ctrl+Tab: the menu's)
	case 0x1C: case 0x72: return static_cast<int>(Keys::Return);
	case 0x73: *ctrl = true; return static_cast<int>(Keys::Left);
	case 0x74: *ctrl = true; return static_cast<int>(Keys::Right);
	case 0x75: *ctrl = true; return static_cast<int>(Keys::End);
	case 0x76: *ctrl = true; return static_cast<int>(Keys::Next);
	case 0x77: *ctrl = true; return static_cast<int>(Keys::Home);
	case 0x84: *ctrl = true; return static_cast<int>(Keys::Prior);
	case 0x8D: *ctrl = true; return static_cast<int>(Keys::Up);
	case 0x91: *ctrl = true; return static_cast<int>(Keys::Down);
	default: return 0;
	}
}

}

class ScintillaOT : public ScintillaBase {
public:
	SciView *owner = nullptr;
	AxControl *pb = nullptr, *vbar = nullptr, *hbar = nullptr;
	void *notifyData = nullptr;
	FPtr_scinotify notifyFunc = nullptr;
	void *paintData = nullptr;
	FPtr_scipaint paintFunc = nullptr;      // the program's, before each paint (sciview_OnPaint)
	bool capture = false;
	int busy = 0;                           // in Scintilla's own work: nothing drawn now
	bool dueBars = false;                   // the scroll bars to be set (Flush)
	int barsMax = -1, barsPage = -1, barsWidth = -1;
	bool ownBars = false;                   // TScrollBars of its own (the window has no sliders)
	bool hShown = true;
	int clientW = 0, clientH = 0;           // the paint box's size, as Scintilla was last told it
	cairo_surface_t *back = nullptr;        // Scintilla's picture, the paint box's size
	int backW = 0, backH = 0;
	bool dirty = false;                     // a part of it to be drawn again
	PRectangle rcDirty;
	unsigned int deadline[static_cast<int>(TickReason::platform) + 1] = {};
	unsigned int period[static_cast<int>(TickReason::platform) + 1] = {};

	explicit ScintillaOT(SciView *owner_) : owner(owner_) {
		wMain = static_cast<WindowID>(owner_);
	}
	~ScintillaOT() override {
		if (back)
			cairo_surface_destroy(back);
	}

	// ---- what ScintillaBase leaves to its platform ----

	void Initialise() override {}
	void SetVerticalScrollPos() override {
		dueBars = true;
	}
	void SetHorizontalScrollPos() override {
		dueBars = true;
	}
	bool ModifyScrollBars(Sci::Line nMax, Sci::Line nPage) override {
		const int m = static_cast<int>(nMax), p = static_cast<int>(nPage);
		const int w = Wrapping() ? 0 : std::max(scrollWidth, 0);
		const bool changed = m != barsMax || p != barsPage || w != barsWidth;
		barsMax = m, barsPage = p, barsWidth = w;
		dueBars = true;
		return changed;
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
		// the clipboard's line ends the document's, its bytes UTF-8 (D20)
		s = Document::TransformLineEnds(s, pdoc->eolMode);
		UndoGroup ug(pdoc);
		ClearSelection(multiPasteMode == MultiPaste::Each);
		InsertPasteShape(s, PasteShape::stream);
		EnsureCaretVisible();
	}
	void ClaimSelection() override {}
	void NotifyChange() override {}
	void NotifyParent(NotificationData scn) override {
		scn.nmhdr.hwndFrom = wMain.GetID();
		scn.nmhdr.idFrom = GetCtrlID();
		if (notifyFunc)
			notifyFunc(notifyData, owner, reinterpret_cast<const SCNotification *>(&scn));
	}
	void CopyToClipboard(const SelectionText &selectedText) override {
		otplat_clip_put(selectedText.Data(), selectedText.Length());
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

	// the timers: a deadline each, Tick looks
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

	sptr_t WndProc(Message iMessage, uptr_t wParam, sptr_t lParam) override {
		sptr_t r = 0;
		busy++;
		try {
			r = ScintillaBase::WndProc(iMessage, wParam, lParam);
		} catch (std::bad_alloc &) {
			errorStatus = Status::BadAlloc;
		} catch (...) {
			errorStatus = Status::Failure;
		}
		busy--;
		return r;
	}

	// ---- the picture: what is to be drawn again, drawn once the work is done ----

	void Invalidate(PRectangle rc) {
		if (!dirty) {
			rcDirty = rc;
			dirty = true;
			return;
		}
		rcDirty.left = std::min(rcDirty.left, rc.left);
		rcDirty.top = std::min(rcDirty.top, rc.top);
		rcDirty.right = std::max(rcDirty.right, rc.right);
		rcDirty.bottom = std::max(rcDirty.bottom, rc.bottom);
	}
	void InvalidateAll() {
		Invalidate(PRectangle(0, 0, static_cast<XYPOSITION>(std::max(clientW, 1)),
				      static_cast<XYPOSITION>(std::max(clientH, 1))));
	}
	// the paint box's size Scintilla's: told when it changed (the form laid out, the window sized)
	void CheckSize() {
		const int w = ax_width(pb), h = ax_height(pb);
		if (w == clientW && h == clientH)
			return;
		clientW = w, clientH = h;
		busy++;
		ChangeSize();
		busy--;
		InvalidateAll();
	}
	// the default style's ground, 0xAARRGGBB: where Scintilla has not painted yet
	uint32_t Ground() const {
		const ColourRGBA c = vs.styles[StyleDefault].back;
		return 0xFF000000u | (static_cast<uint32_t>(c.GetRed()) << 16) |
		       (static_cast<uint32_t>(c.GetGreen()) << 8) | c.GetBlue();
	}
	// Scintilla paints the part to be drawn again into its picture
	void PaintBack() {
		if (clientW <= 0 || clientH <= 0)
			return;
		if (!back || backW != clientW || backH != clientH) {
			if (back)
				cairo_surface_destroy(back);
			back = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, clientW, clientH);
			backW = clientW, backH = clientH;
			const uint32_t g = Ground();
			cairo_t *cr = cairo_create(back);
			cairo_set_source_rgb(cr, ((g >> 16) & 0xFF) / 255.0, ((g >> 8) & 0xFF) / 255.0, (g & 0xFF) / 255.0);
			cairo_paint(cr);
			cairo_destroy(cr);
			InvalidateAll();
		}
		for (int pass = 0; pass < 3 && dirty; pass++) {
			const PRectangle rc = rcDirty;
			dirty = false;
			busy++;
			cairo_t *cr = cairo_create(back);
			cairo_rectangle(cr, rc.left, rc.top, rc.Width(), rc.Height());
			cairo_clip(cr);
			paintState = PaintState::painting;
			rcPaint = rc;
			const PRectangle rcClient = GetClientRectangle();
			paintingAllText = rcPaint.Contains(rcClient);
			try {
				std::unique_ptr<Surface> surface(Surface::Allocate(Technology::Default));
				surface->Init(cr, wMain.GetID());
				Paint(surface.get(), rcPaint);
				surface->Release();
			} catch (...) {
				errorStatus = Status::Failure;
			}
			if (paintState == PaintState::abandoned)
				InvalidateAll();        // the styling reached past what was painted: again
			paintState = PaintState::notPainting;
			cairo_destroy(cr);
			busy--;
		}
		cairo_surface_flush(back);
	}
	// the paint box's OnPaint: the picture on its canvas
	void PaintTo(uint32_t *px, int w, int h) {
		if (!busy) {
			if (paintFunc)
				paintFunc(paintData, owner);
			CheckSize();
			PaintBack();
		}
		if (!px || w <= 0 || h <= 0)
			return;
		const uint32_t ground = Ground();
		if (!back) {
			for (size_t i = 0; i < static_cast<size_t>(w) * static_cast<size_t>(h); i++)
				px[i] = ground;
			return;
		}
		const unsigned char *data = cairo_image_surface_get_data(back);
		const int stride = cairo_image_surface_get_stride(back);
		const int cw = std::min(w, backW), ch = std::min(h, backH);
		for (int y = 0; y < h; y++) {
			uint32_t *row = px + static_cast<size_t>(y) * static_cast<size_t>(w);
			if (y < ch)
				std::memcpy(row, data + static_cast<size_t>(y) * static_cast<size_t>(stride),
					    static_cast<size_t>(cw) * 4);
			for (int x = y < ch ? cw : 0; x < w; x++)
				row[x] = ground;
		}
	}
	// the scroll bars brought to what the editor says
	void SetBars() {
		const int top = static_cast<int>(topLine);
		if (barsMax >= 0) {
			ax_set_min(vbar, 0);
			ax_set_page_size(vbar, std::max(barsPage, 1));
			ax_set_max(vbar, std::max(barsMax, 0));
			ax_set_large_change(vbar, std::max(barsPage - 1, 1));
		}
		ax_set_position(vbar, top);
		if (ownBars && hShown == Wrapping()) {
			hShown = !Wrapping();
			ax_set_visible(hbar, hShown);
		}
		if (Wrapping()) {               // nothing across: the window's slider all of its track
			ax_set_min(hbar, 0);
			ax_set_max(hbar, 0);
			ax_set_page_size(hbar, 1);
			ax_set_position(hbar, 0);
		} else {
			const PRectangle rcText = GetTextRectangle();
			const int page = std::max(static_cast<int>(rcText.Width()), 1);
			const int charW = std::max(1, static_cast<int>(vs.styles[StyleDefault].aveCharWidth));
			ax_set_min(hbar, 0);
			ax_set_page_size(hbar, page);
			ax_set_max(hbar, std::max(barsWidth, page) - 1);
			ax_set_small_change(hbar, charW);
			ax_set_large_change(hbar, std::max(page - charW, charW));
			ax_set_position(hbar, xOffset);
		}
	}
	// what the editor's work left to do: the bars set, the picture drawn and shown
	void Flush() {
		if (busy)
			return;
		CheckSize();
		if (dueBars) {
			dueBars = false;
			SetBars();
		}
		if (dirty && ax_visible(pb)) {
			PaintBack();
			ax_repaint(pb);
		}
	}
	void Tick() {
		const unsigned int now = Now();
		busy++;
		for (int r = 0; r <= static_cast<int>(TickReason::platform); r++) {
			if (period[r] != 0 && static_cast<int>(now - deadline[r]) >= 0) {
				deadline[r] = now + period[r];
				TickFor(static_cast<TickReason>(r));
			}
		}
		if (idler.state)
			IdleWork();
		busy--;
		Flush();
	}

	// ---- the paint box's mouse, the form's keys, the bars ----

	// GEM's double click comes as one press (clicks 2, at once, the first press not told); a press of one
	// click comes once the double click's time has run out (gem/server/gem.c: 150 + (4 - speed) * 80 ms,
	// evnt_dclick's speed).  Scintilla counts its double and triple clicks by the presses' times
	// (ButtonDownWithModifiers: within Platform::DoubleClickTime of the last, near it): a double click is given to it
	// as its two presses, and a press of one click at the time it was made.
	void Mouse(int what, int button, unsigned shift, int x, int y) {
		if (button != AX_MBLEFT)
			return;
		const Point pt(static_cast<XYPOSITION>(x), static_cast<XYPOSITION>(y));
		const unsigned int now = Now();
		busy++;
		try {
			if (what == 0) {
				SetFocusState(true);
				if (ax_mouse_clicks() >= 2) {
					ButtonDownWithModifiers(pt, now - 1, KeyModOf(shift));      // (its first press)
					ButtonUpWithModifiers(pt, now - 1, KeyModOf(shift));
					ButtonDownWithModifiers(pt, now, KeyModOf(shift));
				} else {
					ButtonDownWithModifiers(pt, now - otplat_dclick_ms(), KeyModOf(shift));
				}
			} else if (what == 1) {
				ButtonMoveWithModifiers(pt, now, KeyModOf(shift));
			} else {
				ButtonUpWithModifiers(pt, now, KeyModOf(shift));
			}
		} catch (...) {
			errorStatus = Status::Failure;
		}
		busy--;
		Flush();
	}
	// the wheel: Scintilla's lines (SCI_LINESCROLL), 3 a notch (as its Windows platform has them by default); the
	// horizontal wheel 3 columns a notch
	void Wheel(unsigned shift, int lines) {
		if (shift & AX_SSHWHEEL)
			WndProc(Message::LineScroll, static_cast<uptr_t>(static_cast<sptr_t>(lines) * 3), 0);
		else
			WndProc(Message::LineScroll, 0, static_cast<sptr_t>(lines) * 3);
		Flush();
	}
	int Key(uint16_t key, unsigned shift) {
		bool ctrl = false;
		const int k = KeyOf(key >> 8, shift, &ctrl);
		if (k == 0)
			return 0;
		bool consumed = false;
		busy++;
		try {
			KeyDownWithModifiers(static_cast<Keys>(k), KeyModOf(shift, ctrl), &consumed);
		} catch (...) {
			errorStatus = Status::Failure;
		}
		busy--;
		Flush();
		return 1;
	}
	int Char(uint32_t ch) {
		if (ch < 0x20 || ch == 0x7F || ch > 0x10FFFF)
			return 0;
		char utf8[UTF8MaxBytes + 1];
		UTF8FromUTF32Character(static_cast<int>(ch), utf8);
		busy++;
		try {
			InsertCharacter(std::string_view(utf8, std::strlen(utf8)), CharacterSource::DirectInput);
		} catch (...) {
			errorStatus = Status::Failure;
		}
		busy--;
		Flush();
		return 1;
	}
	void Scrolled(bool vertical, int pos) {
		busy++;
		if (vertical)
			ScrollTo(pos, false);
		else
			HorizontalScrollTo(pos);
		busy--;
		dueBars = false;                // the bar is where the person put it
		Flush();
	}
	void Focus(bool on) {
		busy++;
		SetFocusState(on);
		busy--;
		Flush();
	}
	void End() {
		Finalise();
	}
};

}

using namespace Scintilla;
using namespace Scintilla::Internal;

struct _sciview_t {
	ScintillaOT *sci;
};

namespace {

ScintillaOT *Of(void *data) noexcept {
	return static_cast<SciView *>(data)->sci;
}

void i_OnPaint(AxControl *c, void *data) {
	int w = 0, h = 0;
	uint32_t *px = ax_cv_pixels(ax_canvas(c), &w, &h);
	Of(data)->PaintTo(px, w, h);
}

void i_OnDown(AxControl *, int button, unsigned shift, int x, int y, void *data) {
	Of(data)->Mouse(0, button, shift, x, y);
}

void i_OnMove(AxControl *, int button, unsigned shift, int x, int y, void *data) {
	Of(data)->Mouse(1, button, shift, x, y);
}

void i_OnUp(AxControl *, int button, unsigned shift, int x, int y, void *data) {
	Of(data)->Mouse(2, button, shift, x, y);
}

void i_OnWheel(AxControl *, unsigned shift, int lines, int, int, int *, void *data) {
	Of(data)->Wheel(shift, lines);
}

void i_OnVScroll(AxControl *c, void *data) {
	Of(data)->Scrolled(true, ax_position(c));
}

void i_OnHScroll(AxControl *c, void *data) {
	Of(data)->Scrolled(false, ax_position(c));
}

AxControl *i_named(AxKind kind, AxControl *parent, const char *name, const char *suffix) {
	char n[64];
	std::snprintf(n, sizeof(n), "%s%s", name, suffix);
	return ax_create(kind, parent, n);
}

}

// the editor's scroll bars the window's own sliders (the form's, before it is shown): one editor to a window.
// Where the AES's windows have none, two TScrollBars beside it
SciView *sciview_create(AxControl *parent, const char *name) {
	SciView *s = new SciView;
	ScintillaOT *sci = s->sci = new ScintillaOT(s);
	AxControl *form = ax_form_of(parent);
	sci->hbar = ax_form_scrollbar(form, AX_SBHORIZONTAL);
	sci->vbar = ax_form_scrollbar(form, AX_SBVERTICAL);
	if (!sci->hbar || !sci->vbar) {
		sci->ownBars = true;
		sci->hbar = i_named(AX_SCROLLBAR, parent, name, "HBar");
		ax_set_sb_kind(sci->hbar, AX_SBHORIZONTAL);
		ax_set_align(sci->hbar, AX_ALBOTTOM);
		ax_set_tab_stop(sci->hbar, 0);
		sci->vbar = i_named(AX_SCROLLBAR, parent, name, "VBar");
		ax_set_sb_kind(sci->vbar, AX_SBVERTICAL);
		ax_set_align(sci->vbar, AX_ALRIGHT);
		ax_set_tab_stop(sci->vbar, 0);
	}
	ax_on_scroll(sci->hbar, i_OnHScroll, s);
	ax_on_scroll(sci->vbar, i_OnVScroll, s);
	sci->pb = ax_create(AX_PAINTBOX, parent, name);
	ax_set_align(sci->pb, AX_ALCLIENT);
	ax_set_tab_stop(sci->pb, 1);
	ax_on_paint(sci->pb, i_OnPaint, s);
	ax_on_mouse_down(sci->pb, i_OnDown, s);
	ax_on_mouse_move(sci->pb, i_OnMove, s);
	ax_on_mouse_up(sci->pb, i_OnUp, s);
	ax_on_mouse_wheel(sci->pb, i_OnWheel, s);
	sci->clientW = ax_width(sci->pb);
	sci->clientH = ax_height(sci->pb);
	return s;
}

void sciview_destroy(SciView *sci) {
	if (!sci)
		return;
	sci->sci->End();
	delete sci->sci;
	delete sci;
}

AxControl *sciview_control(SciView *sci) {
	return sci->sci->pb;
}

intptr_t sciview_send(SciView *sci, unsigned int msg, uintptr_t wparam, intptr_t lparam) {
	// what it asks of the screen done at the next tick, once for all the program's messages
	return sci->sci->WndProc(static_cast<Message>(msg), wparam, lparam);
}

void sciview_OnNotify(SciView *sci, void *data, FPtr_scinotify func) {
	sci->sci->notifyData = data;
	sci->sci->notifyFunc = func;
}

void sciview_OnPaint(SciView *sci, void *data, FPtr_scipaint func) {
	sci->sci->paintData = data;
	sci->sci->paintFunc = func;
}

void sciview_tick(SciView *sci) {
	sci->sci->Tick();
}

void sciview_focus(SciView *sci, int on) {
	sci->sci->Focus(on != 0);
}

int sciview_key(SciView *sci, uint16_t key, unsigned shift) {
	return sci->sci->Key(key, shift);
}

int sciview_char(SciView *sci, uint32_t ch) {
	return sci->sci->Char(ch);
}

void otplat_client_size(void *wid, double *width, double *height) {
	const ScintillaOT *s = wid ? Of(wid) : nullptr;
	*width = s ? std::max(s->clientW, 0) : 0;
	*height = s ? std::max(s->clientH, 0) : 0;
}

void otplat_invalidate(void *wid) {
	if (wid)
		Of(wid)->InvalidateAll();
}

void otplat_invalidate_rect(void *wid, double left, double top, double right, double bottom) {
	if (wid)
		Of(wid)->Invalidate(PRectangle(left, top, right, bottom));
}
