// PlatGemX.cxx - Scintilla's platform on GemX: drawing, fonts, windows
//
// Scintilla's Platform.h made of what a GemX program has: a Surface is
// a cairo context -- the one over the editor's picture, which its AESXCL
// paint box shows (ScintillaOT.cxx, X22) -- or an image of its own for a pixmap -- and
// a Font is cairo's scaled font of one of the system's faces, found by
// fontconfig (D19: one text stack, as Pango finds them; the bare-metal edition
// read C:\SYSTEM\FONTS): Fira Code, the monospace one, unless Noto Sans
// is asked for by name.
// Text is measured and drawn glyph by glyph, each character's advance
// kept, so that what Scintilla measures is where it draws.  A Window is
// the editor (ScintillaOT.cxx's SciView); the list box (autocompletion) and the pop-up menu are
// there, empty: NOTEPAD.PRG uses neither.
//
// The cairo drawing (lines, polygons, rounded and alpha rectangles, the
// stadium, gradients, images, pixmaps) is PlatGTK.cxx's, Scintilla's own,
// Copyright 1998-2004 by Neil Hodgson <neilh@scintilla.org>, under
// Scintilla's licence (scintilla/License.txt); the rest is GemX's,
// under the same licence.

#include <cstddef>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cmath>
#include <ctime>
#include <string>
#include <string_view>
#include <vector>
#include <map>
#include <unordered_map>
#include <optional>
#include <algorithm>
#include <memory>

#include <cairo.h>
#include <cairo-ft.h>
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#include "ScintillaTypes.h"
#include "ScintillaMessages.h"
#include "Debugging.h"
#include "Geometry.h"
#include "Platform.h"
#include "Scintilla.h"
#include "XPM.h"
#include "UniConversion.h"

#include "otplat.h"


using namespace Scintilla;
using namespace Scintilla::Internal;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double degrees = kPi / 180.0;
constexpr XYPOSITION maxCoordinate = 32000.0;

// ---- the faces --------------------------------------------------------------------

FT_Library ftLibrary = nullptr;
// a family's faces, [regular, bold], as they are first asked for (B14b: any family -- the theme's font.mono, the
// person's mono-font; before it Noto Sans and Fira Code alone)
struct FacePair {
	cairo_font_face_t *face[2] = {nullptr, nullptr};
};
std::map<std::string, FacePair> faces;
const cairo_user_data_key_t ftKey = {0};

// a face's file, as fontconfig chooses it for the family and weight (D19); false if none
bool FaceFile(const std::string &family, int bold, std::string &file, int &index) {
	FcPattern *pat = FcPatternCreate();
	if (!pat)
		return false;
	FcPatternAddString(pat, FC_FAMILY, reinterpret_cast<const FcChar8 *>(family.c_str()));
	FcPatternAddInteger(pat, FC_WEIGHT, bold ? FC_WEIGHT_BOLD : FC_WEIGHT_REGULAR);
	FcConfigSubstitute(nullptr, pat, FcMatchPattern);
	FcDefaultSubstitute(pat);
	FcResult result = FcResultNoMatch;
	FcPattern *match = FcFontMatch(nullptr, pat, &result);
	FcPatternDestroy(pat);
	FcChar8 *path = nullptr;
	const bool found = match && FcPatternGetString(match, FC_FILE, 0, &path) == FcResultMatch && path;
	if (found) {
		file = reinterpret_cast<const char *>(path);
		if (FcPatternGetInteger(match, FC_INDEX, 0, &index) != FcResultMatch)
			index = 0;
	}
	if (match)
		FcPatternDestroy(match);
	return found;
}

void FaceDone(void *face) noexcept {
	FT_Done_Face(static_cast<FT_Face>(face));
}

cairo_font_face_t *LoadFace(const std::string &family, int bold, bool oblique) {
	if (!ftLibrary && FT_Init_FreeType(&ftLibrary) != 0)
		return nullptr;
	FT_Face ft = nullptr;
	std::string file;
	int index = 0;
	if (!FaceFile(family, bold, file, index) || FT_New_Face(ftLibrary, file.c_str(), index, &ft) != 0) {
		if (bold == 0 || !FaceFile(family, 0, file, index) || FT_New_Face(ftLibrary, file.c_str(), index, &ft) != 0)
			return nullptr;
	}
	cairo_font_face_t *face = cairo_ft_font_face_create_for_ft_face(ft, 0);
	cairo_font_face_set_user_data(face, &ftKey, ft, FaceDone);
	if (oblique)
		cairo_ft_font_face_set_synthesize(face, CAIRO_FT_SYNTHESIZE_OBLIQUE);
	return face;
}

// ---- a font: a scaled font, its metrics, its characters' glyphs and advances --------

struct Glyph {
	unsigned long index;
	double advance;
};

class FontOT : public Font {
public:
	cairo_scaled_font_t *scaled = nullptr;
	cairo_font_face_t *obliqueFace = nullptr;
	double ascent = 0, descent = 0, height = 0, aveWidth = 0;
	std::unordered_map<unsigned int, Glyph> glyphs;

	explicit FontOT(const FontParameters &fp) {
		const std::string family = fp.faceName && *fp.faceName ? fp.faceName : "Fira Code";
		const int bold = (static_cast<int>(fp.weight) >= static_cast<int>(FontWeight::SemiBold)) ? 1 : 0;
		cairo_font_face_t *face = nullptr;
		if (fp.italic) {
			face = obliqueFace = LoadFace(family, bold, true);
		} else {
			FacePair &pair = faces[family];
			if (!pair.face[bold])
				pair.face[bold] = LoadFace(family, bold, false);
			face = pair.face[bold];
		}
		if (!face)
			return;
		// the size in points, at 96 pixels an inch (13 pixels for 10 points)
		const double px = fp.size * 96.0 / 72.0;
		cairo_matrix_t fm, ctm;
		cairo_matrix_init_scale(&fm, px, px);
		cairo_matrix_init_identity(&ctm);
		cairo_font_options_t *opts = cairo_font_options_create();
		cairo_font_options_set_hint_metrics(opts, CAIRO_HINT_METRICS_ON);
		cairo_font_options_set_antialias(opts, CAIRO_ANTIALIAS_GRAY);
		scaled = cairo_scaled_font_create(face, &fm, &ctm, opts);
		cairo_font_options_destroy(opts);
		if (cairo_scaled_font_status(scaled) != CAIRO_STATUS_SUCCESS) {
			cairo_scaled_font_destroy(scaled);
			scaled = nullptr;
			return;
		}
		cairo_font_extents_t fe;
		cairo_scaled_font_extents(scaled, &fe);
		ascent = std::ceil(fe.ascent);
		descent = std::ceil(fe.descent);
		height = ascent + descent;
		aveWidth = GlyphOf('n').advance;
		if (aveWidth <= 0)
			aveWidth = px / 2;
	}
	~FontOT() noexcept override {
		if (scaled)
			cairo_scaled_font_destroy(scaled);
		if (obliqueFace)
			cairo_font_face_destroy(obliqueFace);
	}

	const Glyph &GlyphOf(unsigned int ch) {
		auto it = glyphs.find(ch);
		if (it != glyphs.end())
			return it->second;
		Glyph g{0, 0};
		if (scaled) {
			char utf8[UTF8MaxBytes + 1];
			UTF8FromUTF32Character(static_cast<int>(ch), utf8);
			const size_t n = std::strlen(utf8);
			cairo_glyph_t *gl = nullptr;
			int ng = 0;
			if (cairo_scaled_font_text_to_glyphs(scaled, 0, 0, utf8, static_cast<int>(n), &gl, &ng,
							     nullptr, nullptr, nullptr) == CAIRO_STATUS_SUCCESS && ng > 0) {
				cairo_text_extents_t te;
				cairo_scaled_font_glyph_extents(scaled, gl, ng, &te);
				g.index = gl[0].index;
				g.advance = te.x_advance;
			}
			cairo_glyph_free(gl);
		}
		return glyphs.emplace(ch, g).first->second;
	}
};

const FontOT *AsFont(const Font *f) noexcept {
	return static_cast<const FontOT *>(f);
}

// UTF-8 decoded a character at a time: its code point and its length (a
// byte that begins no character is one character, U+FFFD)
unsigned int NextChar(std::string_view text, size_t i, size_t *len) noexcept {
	const unsigned char *us = reinterpret_cast<const unsigned char *>(text.data());
	const int w = UTF8Classify(us + i, text.length() - i);
	if (w & UTF8MaskInvalid) {
		*len = 1;
		return 0xFFFD;
	}
	*len = w & UTF8MaskWidth;
	return UnicodeFromUTF8(us + i);
}

}

namespace Scintilla::Internal {

// ---- Font ---------------------------------------------------------------------------

std::shared_ptr<Font> Font::Allocate(const FontParameters &fp) {
	return std::make_shared<FontOT>(fp);
}

// ---- Surface ------------------------------------------------------------------------

class SurfaceOT : public Surface {
	cairo_t *context = nullptr;
	cairo_surface_t *surf = nullptr;            // a pixmap's own image, or the one-pixel measuring one
	bool owned = false;
	SurfaceMode mode;
	void *wid = nullptr;

	void PenColourAlpha(ColourRGBA fore) noexcept {
		if (context)
			cairo_set_source_rgba(context, fore.GetRedComponent(), fore.GetGreenComponent(),
					      fore.GetBlueComponent(), fore.GetAlphaComponent());
	}
	void CairoRectangle(PRectangle rc) noexcept {
		cairo_rectangle(context, rc.left, rc.top, rc.Width(), rc.Height());
	}
	void DrawGlyphs(PRectangle rc, const Font *font_, XYPOSITION ybase, std::string_view text, ColourRGBA fore);
	std::string Utf8(std::string_view text) const;

public:
	SurfaceOT() noexcept = default;
	SurfaceOT(int width, int height, SurfaceMode mode_, void *wid_) : mode(mode_), wid(wid_) {
		surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width > 0 ? width : 1, height > 0 ? height : 1);
		context = cairo_create(surf);
		owned = true;
		cairo_set_line_width(context, 1);
	}
	~SurfaceOT() noexcept override {
		Release();
	}

	void Init(WindowID wid_) override {
		Release();
		wid = wid_;
		surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
		context = cairo_create(surf);
		owned = true;
	}
	void Init(SurfaceID sid, WindowID wid_) override {
		Release();
		wid = wid_;
		context = cairo_reference(static_cast<cairo_t *>(sid));
		owned = false;
		cairo_set_line_width(context, 1);
	}
	std::unique_ptr<Surface> AllocatePixMap(int width, int height) override {
		return std::make_unique<SurfaceOT>(width, height, mode, wid);
	}
	void SetMode(SurfaceMode mode_) override {
		mode = mode_;
	}
	void Release() noexcept override {
		if (context)
			cairo_destroy(context);
		context = nullptr;
		if (surf)
			cairo_surface_destroy(surf);
		surf = nullptr;
		owned = false;
	}
	int SupportsFeature(Supports feature) noexcept override {
		switch (feature) {
		case Supports::LineDrawsFinal:
		case Supports::FractionalStrokeWidth:
		case Supports::TranslucentStroke:
		case Supports::PixelModification:
			return 1;
		default:
			return 0;
		}
	}
	bool Initialised() override {
		return context != nullptr;
	}
	int LogPixelsY() override {
		return 96;
	}
	int PixelDivisions() override {
		return 1;
	}
	int DeviceHeightFont(int points) override {
		return (points * 96 + 36) / 72;
	}

	void LineDraw(Point start, Point end, Stroke stroke) override {
		if (!context)
			return;
		PenColourAlpha(stroke.colour);
		cairo_set_line_width(context, stroke.width);
		cairo_move_to(context, start.x, start.y);
		cairo_line_to(context, end.x, end.y);
		cairo_stroke(context);
	}
	void PolyLine(const Point *pts, size_t npts, Stroke stroke) override {
		if (!context || npts < 2)
			return;
		PenColourAlpha(stroke.colour);
		cairo_set_line_width(context, stroke.width);
		cairo_move_to(context, pts[0].x, pts[0].y);
		for (size_t i = 1; i < npts; i++)
			cairo_line_to(context, pts[i].x, pts[i].y);
		cairo_stroke(context);
	}
	void Polygon(const Point *pts, size_t npts, FillStroke fillStroke) override {
		if (!context || npts < 1)
			return;
		PenColourAlpha(fillStroke.fill.colour);
		cairo_move_to(context, pts[0].x, pts[0].y);
		for (size_t i = 1; i < npts; i++)
			cairo_line_to(context, pts[i].x, pts[i].y);
		cairo_close_path(context);
		cairo_fill_preserve(context);
		PenColourAlpha(fillStroke.stroke.colour);
		cairo_set_line_width(context, fillStroke.stroke.width);
		cairo_stroke(context);
	}
	void RectangleDraw(PRectangle rc, FillStroke fillStroke) override {
		if (!context)
			return;
		CairoRectangle(rc.Inset(fillStroke.stroke.width / 2));
		PenColourAlpha(fillStroke.fill.colour);
		cairo_fill_preserve(context);
		PenColourAlpha(fillStroke.stroke.colour);
		cairo_set_line_width(context, fillStroke.stroke.width);
		cairo_stroke(context);
	}
	void RectangleFrame(PRectangle rc, Stroke stroke) override {
		if (!context)
			return;
		CairoRectangle(rc.Inset(stroke.width / 2));
		PenColourAlpha(stroke.colour);
		cairo_set_line_width(context, stroke.width);
		cairo_stroke(context);
	}
	void FillRectangle(PRectangle rc, Fill fill) override {
		if (!context || rc.left >= maxCoordinate)
			return;
		PenColourAlpha(fill.colour);
		CairoRectangle(rc);
		cairo_fill(context);
	}
	void FillRectangleAligned(PRectangle rc, Fill fill) override {
		FillRectangle(PixelAlign(rc, 1), fill);
	}
	void FillRectangle(PRectangle rc, Surface &surfacePattern) override {
		SurfaceOT &pattern = static_cast<SurfaceOT &>(surfacePattern);
		if (!context || !pattern.surf)
			return;
		cairo_set_source_surface(context, pattern.surf, rc.left, rc.top);
		cairo_pattern_set_extend(cairo_get_source(context), CAIRO_EXTEND_REPEAT);
		CairoRectangle(rc);
		cairo_fill(context);
	}
	void RoundedRectangle(PRectangle rc, FillStroke fillStroke) override {
		if (((rc.right - rc.left) > 4) && ((rc.bottom - rc.top) > 4)) {
			const Point pts[] = {
				Point(rc.left + 2, rc.top), Point(rc.right - 2, rc.top),
				Point(rc.right, rc.top + 2), Point(rc.right, rc.bottom - 2),
				Point(rc.right - 2, rc.bottom), Point(rc.left + 2, rc.bottom),
				Point(rc.left, rc.bottom - 2), Point(rc.left, rc.top + 2),
			};
			Polygon(pts, std::size(pts), fillStroke);
		} else {
			RectangleDraw(rc, fillStroke);
		}
	}
	void AlphaRectangle(PRectangle rc, XYPOSITION cornerSize, FillStroke fillStroke) override;
	void GradientRectangle(PRectangle rc, const std::vector<ColourStop> &stops, GradientOptions options) override;
	void DrawRGBAImage(PRectangle rc, int width, int height, const unsigned char *pixelsImage) override;
	void Ellipse(PRectangle rc, FillStroke fillStroke) override {
		if (!context)
			return;
		PenColourAlpha(fillStroke.fill.colour);
		cairo_arc(context, (rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2,
			  (std::min(rc.Width(), rc.Height()) - fillStroke.stroke.width) / 2, 0, 2 * kPi);
		cairo_fill_preserve(context);
		PenColourAlpha(fillStroke.stroke.colour);
		cairo_set_line_width(context, fillStroke.stroke.width);
		cairo_stroke(context);
	}
	void Stadium(PRectangle rc, FillStroke fillStroke, Ends ends) override;
	void Copy(PRectangle rc, Point from, Surface &surfaceSource) override {
		SurfaceOT &source = static_cast<SurfaceOT &>(surfaceSource);
		if (!context || !source.surf)
			return;
		cairo_surface_flush(source.surf);
		cairo_set_source_surface(context, source.surf, rc.left - from.x, rc.top - from.y);
		CairoRectangle(rc);
		cairo_fill(context);
	}

	std::unique_ptr<IScreenLineLayout> Layout(const IScreenLine *) override {
		return {};
	}

	void DrawTextNoClip(PRectangle rc, const Font *font_, XYPOSITION ybase, std::string_view text, ColourRGBA fore, ColourRGBA back) override {
		DrawTextNoClipUTF8(rc, font_, ybase, Utf8(text), fore, back);
	}
	void DrawTextClipped(PRectangle rc, const Font *font_, XYPOSITION ybase, std::string_view text, ColourRGBA fore, ColourRGBA back) override {
		DrawTextClippedUTF8(rc, font_, ybase, Utf8(text), fore, back);
	}
	void DrawTextTransparent(PRectangle rc, const Font *font_, XYPOSITION ybase, std::string_view text, ColourRGBA fore) override {
		DrawTextTransparentUTF8(rc, font_, ybase, Utf8(text), fore);
	}
	void MeasureWidths(const Font *font_, std::string_view text, XYPOSITION *positions) override;
	XYPOSITION WidthText(const Font *font_, std::string_view text) override {
		return WidthTextUTF8(font_, Utf8(text));
	}

	void DrawTextNoClipUTF8(PRectangle rc, const Font *font_, XYPOSITION ybase, std::string_view text, ColourRGBA fore, ColourRGBA back) override {
		FillRectangleAligned(rc, Fill(back));
		DrawGlyphs(rc, font_, ybase, text, fore);
	}
	void DrawTextClippedUTF8(PRectangle rc, const Font *font_, XYPOSITION ybase, std::string_view text, ColourRGBA fore, ColourRGBA back) override {
		if (!context)
			return;
		FillRectangleAligned(rc, Fill(back));
		cairo_save(context);
		CairoRectangle(rc);
		cairo_clip(context);
		DrawGlyphs(rc, font_, ybase, text, fore);
		cairo_restore(context);
	}
	void DrawTextTransparentUTF8(PRectangle rc, const Font *font_, XYPOSITION ybase, std::string_view text, ColourRGBA fore) override {
		DrawGlyphs(rc, font_, ybase, text, fore);
	}
	void MeasureWidthsUTF8(const Font *font_, std::string_view text, XYPOSITION *positions) override;
	XYPOSITION WidthTextUTF8(const Font *font_, std::string_view text) override;

	XYPOSITION Ascent(const Font *font_) override {
		return AsFont(font_)->ascent;
	}
	XYPOSITION Descent(const Font *font_) override {
		return AsFont(font_)->descent;
	}
	XYPOSITION InternalLeading(const Font *) override {
		return 0;
	}
	XYPOSITION Height(const Font *font_) override {
		return AsFont(font_)->height;
	}
	XYPOSITION AverageCharWidth(const Font *font_) override {
		return AsFont(font_)->aveWidth;
	}

	void SetClip(PRectangle rc) override {
		if (!context)
			return;
		cairo_save(context);
		CairoRectangle(rc);
		cairo_clip(context);
	}
	void PopClip() override {
		if (context)
			cairo_restore(context);
	}
	void FlushCachedState() override {}
	void FlushDrawing() override {
		if (surf)
			cairo_surface_flush(surf);
	}
};

// text in the document's encoding as UTF-8: UTF-8 itself, else Latin-1
std::string SurfaceOT::Utf8(std::string_view text) const {
	if (mode.codePage == SC_CP_UTF8)
		return std::string(text);
	std::string s;
	s.reserve(text.length() * 2);
	for (const char c : text) {
		const unsigned char u = c;
		if (u < 0x80) {
			s.push_back(c);
		} else {
			s.push_back(static_cast<char>(0xC0 | (u >> 6)));
			s.push_back(static_cast<char>(0x80 | (u & 0x3F)));
		}
	}
	return s;
}

void SurfaceOT::DrawGlyphs(PRectangle rc, const Font *font_, XYPOSITION ybase, std::string_view text, ColourRGBA fore) {
	FontOT *font = const_cast<FontOT *>(AsFont(font_));
	if (!context || !font->scaled || text.empty())
		return;
	std::vector<cairo_glyph_t> gl;
	gl.reserve(text.length());
	double x = rc.left;
	for (size_t i = 0; i < text.length();) {
		size_t len = 1;
		const unsigned int ch = NextChar(text, i, &len);
		const Glyph &g = font->GlyphOf(ch);
		gl.push_back(cairo_glyph_t{g.index, x, ybase});
		x += g.advance;
		i += len;
	}
	PenColourAlpha(fore);
	cairo_set_scaled_font(context, font->scaled);
	cairo_show_glyphs(context, gl.data(), static_cast<int>(gl.size()));
}

void SurfaceOT::MeasureWidthsUTF8(const Font *font_, std::string_view text, XYPOSITION *positions) {
	FontOT *font = const_cast<FontOT *>(AsFont(font_));
	double x = 0;
	for (size_t i = 0; i < text.length();) {
		size_t len = 1;
		const unsigned int ch = NextChar(text, i, &len);
		x += font->GlyphOf(ch).advance;
		for (size_t k = 0; k < len && i + k < text.length(); k++)
			positions[i + k] = x;
		i += len;
	}
}

void SurfaceOT::MeasureWidths(const Font *font_, std::string_view text, XYPOSITION *positions) {
	if (mode.codePage == SC_CP_UTF8) {
		MeasureWidthsUTF8(font_, text, positions);
		return;
	}
	FontOT *font = const_cast<FontOT *>(AsFont(font_));
	double x = 0;
	for (size_t i = 0; i < text.length(); i++) {
		x += font->GlyphOf(static_cast<unsigned char>(text[i])).advance;
		positions[i] = x;
	}
}

XYPOSITION SurfaceOT::WidthTextUTF8(const Font *font_, std::string_view text) {
	FontOT *font = const_cast<FontOT *>(AsFont(font_));
	double x = 0;
	for (size_t i = 0; i < text.length();) {
		size_t len = 1;
		x += font->GlyphOf(NextChar(text, i, &len)).advance;
		i += len;
	}
	return x;
}

static void PathRoundRectangle(cairo_t *context, double left, double top, double width, double height, double radius) noexcept {
	cairo_new_sub_path(context);
	cairo_arc(context, left + width - radius, top + radius, radius, -90 * degrees, 0 * degrees);
	cairo_arc(context, left + width - radius, top + height - radius, radius, 0 * degrees, 90 * degrees);
	cairo_arc(context, left + radius, top + height - radius, radius, 90 * degrees, 180 * degrees);
	cairo_arc(context, left + radius, top + radius, radius, 180 * degrees, 270 * degrees);
	cairo_close_path(context);
}

void SurfaceOT::AlphaRectangle(PRectangle rc, XYPOSITION cornerSize, FillStroke fillStroke) {
	if (!context || rc.Width() <= 0)
		return;
	const XYPOSITION halfStroke = fillStroke.stroke.width / 2.0;
	const XYPOSITION doubleStroke = fillStroke.stroke.width * 2.0;
	PenColourAlpha(fillStroke.fill.colour);
	if (cornerSize > 0)
		PathRoundRectangle(context, rc.left + fillStroke.stroke.width, rc.top + fillStroke.stroke.width,
				   rc.Width() - doubleStroke, rc.Height() - doubleStroke, cornerSize);
	else
		cairo_rectangle(context, rc.left + fillStroke.stroke.width, rc.top + fillStroke.stroke.width,
				rc.Width() - doubleStroke, rc.Height() - doubleStroke);
	cairo_fill(context);

	PenColourAlpha(fillStroke.stroke.colour);
	if (cornerSize > 0)
		PathRoundRectangle(context, rc.left + halfStroke, rc.top + halfStroke,
				   rc.Width() - fillStroke.stroke.width, rc.Height() - fillStroke.stroke.width, cornerSize);
	else
		cairo_rectangle(context, rc.left + halfStroke, rc.top + halfStroke,
				rc.Width() - fillStroke.stroke.width, rc.Height() - fillStroke.stroke.width);
	cairo_set_line_width(context, fillStroke.stroke.width);
	cairo_stroke(context);
}

void SurfaceOT::GradientRectangle(PRectangle rc, const std::vector<ColourStop> &stops, GradientOptions options) {
	if (!context)
		return;
	cairo_pattern_t *pattern = options == GradientOptions::leftToRight
		? cairo_pattern_create_linear(rc.left, rc.top, rc.right, rc.top)
		: cairo_pattern_create_linear(rc.left, rc.top, rc.left, rc.bottom);
	for (const ColourStop &stop : stops)
		cairo_pattern_add_color_stop_rgba(pattern, stop.position, stop.colour.GetRedComponent(),
						  stop.colour.GetGreenComponent(), stop.colour.GetBlueComponent(),
						  stop.colour.GetAlphaComponent());
	CairoRectangle(rc);
	cairo_set_source(context, pattern);
	cairo_fill(context);
	cairo_pattern_destroy(pattern);
}

void SurfaceOT::DrawRGBAImage(PRectangle rc, int width, int height, const unsigned char *pixelsImage) {
	if (!context || width == 0)
		return;
	if (rc.Width() > width)
		rc.left += (rc.Width() - width) / 2;
	rc.right = rc.left + width;
	if (rc.Height() > height)
		rc.top += (rc.Height() - height) / 2;
	rc.bottom = rc.top + height;

	const int stride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, width);
	std::vector<unsigned char> image(static_cast<size_t>(stride) * height);
	for (ptrdiff_t iy = 0; iy < height; iy++) {
		unsigned char *pixel = image.data() + iy * stride;
		RGBAImage::BGRAFromRGBA(pixel, pixelsImage, width);
		pixelsImage += RGBAImage::bytesPerPixel * width;
	}
	cairo_surface_t *img = cairo_image_surface_create_for_data(image.data(), CAIRO_FORMAT_ARGB32, width, height, stride);
	cairo_set_source_surface(context, img, rc.left, rc.top);
	CairoRectangle(rc);
	cairo_fill(context);
	cairo_surface_destroy(img);
}

void SurfaceOT::Stadium(PRectangle rc, FillStroke fillStroke, Ends ends) {
	if (!context)
		return;
	const XYPOSITION midLine = rc.Centre().y;
	const XYPOSITION halfStroke = fillStroke.stroke.width / 2.0f;
	const XYPOSITION radius = rc.Height() / 2.0f - halfStroke;
	PRectangle rcInner = rc;
	rcInner.left += radius;
	rcInner.right -= radius;

	cairo_new_sub_path(context);
	const Ends leftSide = static_cast<Ends>(static_cast<int>(ends) & 0xf);
	const Ends rightSide = static_cast<Ends>(static_cast<int>(ends) & 0xf0);
	switch (leftSide) {
	case Ends::leftFlat:
		cairo_move_to(context, rc.left + halfStroke, rc.top + halfStroke);
		cairo_line_to(context, rc.left + halfStroke, rc.bottom - halfStroke);
		break;
	case Ends::leftAngle:
		cairo_move_to(context, rcInner.left + halfStroke, rc.top + halfStroke);
		cairo_line_to(context, rc.left + halfStroke, rc.Centre().y);
		cairo_line_to(context, rcInner.left + halfStroke, rc.bottom - halfStroke);
		break;
	default:
		cairo_move_to(context, rcInner.left + halfStroke, rc.top + halfStroke);
		cairo_arc_negative(context, rcInner.left + halfStroke, midLine, radius, 270 * degrees, 90 * degrees);
		break;
	}
	switch (rightSide) {
	case Ends::rightFlat:
		cairo_line_to(context, rc.right - halfStroke, rc.bottom - halfStroke);
		cairo_line_to(context, rc.right - halfStroke, rc.top + halfStroke);
		break;
	case Ends::rightAngle:
		cairo_line_to(context, rcInner.right - halfStroke, rc.bottom - halfStroke);
		cairo_line_to(context, rc.right - halfStroke, rc.Centre().y);
		cairo_line_to(context, rcInner.right - halfStroke, rc.top + halfStroke);
		break;
	default:
		cairo_line_to(context, rcInner.right - halfStroke, rc.bottom - halfStroke);
		cairo_arc_negative(context, rcInner.right - halfStroke, midLine, radius, 90 * degrees, 270 * degrees);
		break;
	}
	cairo_close_path(context);
	PenColourAlpha(fillStroke.fill.colour);
	cairo_fill_preserve(context);
	PenColourAlpha(fillStroke.stroke.colour);
	cairo_set_line_width(context, fillStroke.stroke.width);
	cairo_stroke(context);
}

std::unique_ptr<Surface> Surface::Allocate(Technology) {
	return std::make_unique<SurfaceOT>();
}

// ---- Window: the editor's ---------------------------------------------------------

namespace {
void *AsView(WindowID wid) noexcept {
	return wid;
}
}

Window::~Window() noexcept = default;

void Window::Destroy() noexcept {
	wid = nullptr;
}

PRectangle Window::GetPosition() const {
	return GetClientPosition();
}

void Window::SetPosition(PRectangle) {}

void Window::SetPositionRelative(PRectangle, const Window *) {}

PRectangle Window::GetClientPosition() const {
	if (!wid)
		return PRectangle(0, 0, 0, 0);
	double w = 0, h = 0;
	otplat_client_size(AsView(wid), &w, &h);
	return PRectangle(0, 0, w, h);
}

void Window::Show(bool) {}

// noted, and drawn when the editor's work is done (ScintillaOT.cxx, Flush)
void Window::InvalidateAll() {
	if (wid)
		otplat_invalidate(AsView(wid));
}

void Window::InvalidateRectangle(PRectangle rc) {
	if (wid)
		otplat_invalidate_rect(AsView(wid), rc.left, rc.top, rc.right, rc.bottom);
}

void Window::SetCursor(Cursor curs) {
	cursorLast = curs;
}

PRectangle Window::GetMonitorRect(Point) {
	return PRectangle(0, 0, 4096, 4096);
}

// ---- ListBox: autocompletion's, which NOTEPAD.PRG does not use ------------------------

namespace {

class ListBoxOT : public ListBox {
	std::vector<std::string> items;
	int selection = -1;
	int visibleRows = 5;
	IListBoxDelegate *delegate = nullptr;
public:
	void SetFont(const Font *) override {}
	void Create(Window &, int, Point, int, bool, Technology) override {}
	void SetAverageCharWidth(int) override {}
	void SetVisibleRows(int rows) override {
		visibleRows = rows;
	}
	int GetVisibleRows() const override {
		return visibleRows;
	}
	PRectangle GetDesiredRect() override {
		return PRectangle(0, 0, 100, 100);
	}
	int CaretFromEdge() override {
		return 0;
	}
	void Clear() noexcept override {
		items.clear();
		selection = -1;
	}
	void Append(char *s, int) override {
		items.emplace_back(s);
	}
	int Length() override {
		return static_cast<int>(items.size());
	}
	void Select(int n) override {
		selection = n;
	}
	int GetSelection() override {
		return selection;
	}
	int Find(const char *prefix) override {
		const size_t n = std::strlen(prefix);
		for (size_t i = 0; i < items.size(); i++)
			if (items[i].compare(0, n, prefix) == 0)
				return static_cast<int>(i);
		return -1;
	}
	std::string GetValue(int n) override {
		return (n >= 0 && n < Length()) ? items[n] : std::string();
	}
	void RegisterImage(int, const char *) override {}
	void RegisterRGBAImage(int, int, int, const unsigned char *) override {}
	void ClearRegisteredImages() override {}
	void SetDelegate(IListBoxDelegate *lbDelegate) override {
		delegate = lbDelegate;
	}
	void SetList(const char *list, char separator, char typesep) override {
		Clear();
		std::string item;
		for (const char *p = list;; p++) {
			if (*p == separator || *p == '\0') {
				const size_t t = item.find(typesep);
				if (t != std::string::npos)
					item.resize(t);
				items.push_back(item);
				item.clear();
				if (*p == '\0')
					break;
			} else {
				item.push_back(*p);
			}
		}
	}
	void SetOptions(ListOptions) override {}
};

}

ListBox::ListBox() noexcept = default;

ListBox::~ListBox() noexcept = default;

std::unique_ptr<ListBox> ListBox::Allocate() {
	return std::make_unique<ListBoxOT>();
}

// ---- Menu: the context menu's, which NOTEPAD.PRG does not use (SCI_USEPOPUP 0) -----

Menu::Menu() noexcept : mid(nullptr) {}

void Menu::CreatePopUp() {}

void Menu::Destroy() noexcept {
	mid = nullptr;
}

void Menu::Show(Point, const Window &) {}

// ---- Platform -----------------------------------------------------------------------

ColourRGBA Platform::Chrome() {
	return ColourRGBA(0xE0, 0xE0, 0xE0);
}

ColourRGBA Platform::ChromeHighlight() {
	return ColourRGBA(0xFF, 0xFF, 0xFF);
}

const char *Platform::DefaultFont() {
	return "Fira Code";
}

int Platform::DefaultFontSize() {
	return 10;
}

unsigned int Platform::DoubleClickTime() {
	return 450;                                 // (GEM's double click)
}

void Platform::DebugDisplay(const char *s) noexcept {
	std::fputs(s, stderr);
}

void Platform::DebugPrintf(const char *format, ...) noexcept {
	(void)format;
}

bool Platform::ShowAssertionPopUps(bool) noexcept {
	return false;
}

void Platform::Assert(const char *c, const char *file, int line) noexcept {
	std::fprintf(stderr, "Assertion [%s] failed at %s %d\n", c, file, line);
	std::abort();
}

}
