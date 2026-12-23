package com.glowingcat.aichat;

import java.awt.Font;
import java.awt.Shape;
import java.awt.font.GlyphVector;
import java.awt.geom.PathIterator;
import java.lang.reflect.Method;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import java.util.function.Supplier;

/**
 * Golden fixture generator for DiffApplier, EmojiReplacer and SymbolReplacer.
 * Lives in the original package so it can reach package-private/private members.
 * Usage: TextGolden <outDir>
 */
public class TextGolden {

    // ---- tiny JSON writer -------------------------------------------------------------
    static String q(String s) {
        StringBuilder b = new StringBuilder("\"");
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            switch (c) {
                case '"': b.append("\\\""); break;
                case '\\': b.append("\\\\"); break;
                case '\n': b.append("\\n"); break;
                case '\r': b.append("\\r"); break;
                case '\t': b.append("\\t"); break;
                default:
                    boolean pairHi = Character.isHighSurrogate(c) && i + 1 < s.length() && Character.isLowSurrogate(s.charAt(i + 1));
                    boolean pairLo = Character.isLowSurrogate(c) && i > 0 && Character.isHighSurrogate(s.charAt(i - 1));
                    if (c < 0x20 || (Character.isSurrogate(c) && !pairHi && !pairLo))
                        b.append(String.format("\\u%04x", (int) c));
                    else b.append(c);
            }
        }
        return b.append('"').toString();
    }

    static String result(Supplier<String> f) {
        try {
            return "{\"ok\":" + q(f.get()) + "}";
        } catch (Throwable t) {
            return "{\"error\":" + q(t.getClass().getSimpleName()) + ",\"message\":" + q(String.valueOf(t.getMessage())) + "}";
        }
    }

    // ---- diff cases -------------------------------------------------------------------
    static final List<String[]> DIFFS = new ArrayList<>();
    static void d(String name, String orig, String diff) { DIFFS.add(new String[] {name, orig, diff}); }

    static void diffCases() {
        String abc = "line1\nline2\nline3\nline4\nline5\n";
        d("replace_middle", abc, "@@ -2,1 +2,1 @@\n-line2\n+LINE2\n");
        d("replace_middle_with_context", abc, "@@ -1,3 +1,3 @@\n line1\n-line2\n+LINE2\n line3\n");
        d("add_at_start", abc, "@@ -1,1 +1,2 @@\n+first\n line1\n");
        d("add_at_end", abc, "@@ -5,2 +5,3 @@\n line5\n \n+tail\n");
        d("add_after_last_line_no_nl", "a\nb", "@@ -2,1 +2,2 @@\n b\n+c\n");
        d("delete_all", "a\nb\nc\n", "@@ -1,3 +0,0 @@\n-a\n-b\n-c\n");
        d("delete_all_no_trailing_nl", "a\nb\nc", "@@ -1,3 +0,0 @@\n-a\n-b\n-c");
        d("multiple_hunks", "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n", "@@ -2,1 +2,1 @@\n-2\n+two\n@@ -8,1 +8,1 @@\n-8\n+eight\n");
        d("multiple_hunks_reverse_order", "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n", "@@ -8,1 +8,2 @@\n-8\n+eight\n+eight-b\n@@ -2,1 +2,1 @@\n-2\n+two\n");
        d("hunks_line_shift", "1\n2\n3\n4\n5\n6\n", "@@ -1,1 +1,3 @@\n-1\n+a\n+b\n+c\n@@ -5,1 +7,1 @@\n-5\n+five\n");
        d("wrong_line_number_context_found", abc, "@@ -1,2 +1,2 @@\n line4\n-line5\n+FIVE\n");
        d("wrong_context_fallback_position", abc, "@@ -2,1 +2,1 @@\n-nomatch\n+X\n");
        d("wrong_context_context_lines", abc, "@@ -1,3 +1,3 @@\n zzz\n-yyy\n+www\n xxx\n");
        d("offset_search_forward", "a\nb\nc\nd\ne\nf\ng\nh\n", "@@ -1,1 +1,1 @@\n-g\n+G\n");
        d("offset_search_backward", "a\nb\nc\nd\ne\nf\ng\nh\n", "@@ -8,1 +8,1 @@\n-b\n+B\n");
        d("offset_search_beyond_50", numbered(120), "@@ -1,1 +1,1 @@\n-n100\n+changed\n");
        d("offset_search_within_50", numbered(120), "@@ -60,1 +60,1 @@\n-n100\n+changed\n");
        d("trailing_whitespace_tolerant", "a  \nb\t\nc\n", "@@ -1,2 +1,2 @@\n-a\n+A\n-b\n+B\n");
        d("bad_hunk_header", abc, "@@ -x,1 +1,1 @@\n-line2\n+LINE2\n");
        d("bad_hunk_header_freeform", abc, "@@ nonsense @@\n-line2\n+LINE2\n");
        d("hunk_header_no_counts", abc, "@@ -2 +2 @@\n-line2\n+LINE2\n");
        d("hunk_header_extra_text", abc, "@@ -2,1 +2,1 @@ void foo()\n-line2\n+LINE2\n");
        d("hunk_header_zero_start", "a\nb\n", "@@ -0,0 +1,1 @@\n+new\n");
        d("hunk_header_start_beyond_end", "a\nb\n", "@@ -50,0 +50,1 @@\n+new\n");
        d("hunk_header_int_overflow", abc, "@@ -99999999999,1 +1,1 @@\n-line2\n+LINE2\n");
        d("file_headers_skipped", abc, "--- a/file.txt\n+++ b/file.txt\n@@ -2,1 +2,1 @@\n-line2\n+LINE2\n");
        d("multi_file_diff_stops", abc, "@@ -2,1 +2,1 @@\n-line2\n+LINE2\n--- a/other\n+++ b/other\n@@ -4,1 +4,1 @@\n-line4\n+LINE4\n");
        d("removed_line_starting_with_dashes", "a\n--b\nc\n", "@@ -2,1 +2,1 @@\n---b\n+B\n");
        d("freeform_diff", abc, "-line2\n+LINE2\n");
        d("freeform_with_context", abc, " line1\n-line2\n+LINE2\n line3\n");
        d("freeform_context_without_space", abc, "line1\n-line2\n+LINE2\nline3\n");
        d("freeform_empty_lines_ignored", abc, "\n-line2\n\n+LINE2\n");
        d("freeform_no_changes", abc, " line1\n line2\n");
        d("empty_diff", abc, "");
        d("only_newlines_diff", abc, "\n\n\n");
        d("empty_original_add", "", "@@ -0,0 +1,2 @@\n+x\n+y\n");
        d("empty_original_freeform", "", "+x\n+y\n");
        d("hunk_empty_line_is_context", "a\n\nb\n", "@@ -1,3 +1,3 @@\n a\n\n-b\n+B\n");
        d("hunk_unprefixed_line_is_context", "a\nb\nc\n", "@@ -1,3 +1,3 @@\na\n-b\n+B\nc\n");
        d("crlf_original_lf_diff", "a\r\nb\r\nc\r\n", "@@ -2,1 +2,1 @@\n-b\n+B\n");
        d("crlf_diff", "a\r\nb\r\nc\r\n", "@@ -2,1 +2,1 @@\r\n-b\r\n+B\r\n");
        d("crlf_diff_context", "a\r\nb\r\nc\r\n", "@@ -1,3 +1,3 @@\r\n a\r\n-b\r\n+B\r\n c\r\n");
        d("cr_only_original", "a\rb\rc", "@@ -1,1 +1,1 @@\n-a\n+A\n");
        d("no_trailing_newline_diff", abc, "@@ -2,1 +2,1 @@\n-line2\n+LINE2");
        d("no_newline_marker", "a\nb", "@@ -2,1 +2,1 @@\n-b\n\\ No newline at end of file\n+B\n\\ No newline at end of file\n");
        d("add_only_no_context", "a\nb\n", "@@ -2,0 +3,1 @@\n+c\n");
        d("remove_beyond_end", "a\n", "@@ -1,5 +1,0 @@\n-a\n-b\n-c\n");
        d("unicode_content", "héllo\n日本語\n😀 smile\n", "@@ -2,1 +2,1 @@\n-日本語\n+にほんご\n");
        d("nbsp_trailing_not_stripped", "a\u00a0\nb\n", "@@ -1,1 +1,1 @@\n-a\n+A\n");
        d("unicode_space_trailing", "a\u2003\nb\n", "@@ -1,1 +1,1 @@\n-a\n+A\n");
        d("same_start_two_hunks_stable", "a\nb\nc\n", "@@ -2,1 +2,1 @@\n-b\n+B1\n@@ -2,1 +2,1 @@\n-c\n+C1\n");
        d("noop_hunk_context_only", abc, "@@ -1,2 +1,2 @@\n line1\n line2\n@@ -4,1 +4,1 @@\n-line4\n+L4\n");
        d("preview_multi_added", abc, "@@ -2,2 +2,4 @@\n line2\n-line3\n+x\n+y\n+z\n");
        d("tab_between_header_parts", abc, "@@\t-2,1\t+2,1\t@@\n-line2\n+LINE2\n");
        d("three_line_match_window", "x\ny\nz\nx\ny\nw\n", "@@ -1,4 +1,4 @@\n x\n y\n-w\n+W\n");
        d("only_header_no_body", abc, "@@ -2,1 +2,1 @@");
    }

    static String numbered(int n) {
        StringBuilder b = new StringBuilder();
        for (int i = 1; i <= n; i++) b.append('n').append(i).append('\n');
        return b.toString();
    }

    // ---- emoji / symbol strings -------------------------------------------------------
    static List<String> emojiInputs() {
        List<String> l = new ArrayList<>();
        String[] base = {
            "", "plain text", "Hello 😀 world", "😀😃😄", "<p>🎉 party</p>", "Thumbs 👍🏽 up", "👨‍👩‍👧‍👦 family",
            "🇺🇸 flag 🇯🇵", "1️⃣ keycap", "#️⃣ hash keycap", "✔ bare check", "✔️ emoji check", "✅ done", "⭐ star", "⚡ zap", "☕ coffee",
            "© bare copyright", "©️ emoji copyright", "™ tm", "™️ tm emoji", "⚠ warn", "⚠️ warn emoji", "↔ arrow", "↔️ arrow emoji",
            "⛹️‍♂️ basketball", "🐈‍⬛ black cat", "🐦‍⬛ black bird", "🏴󠁧󠁢󠁥󠁮󠁧󠁿 england flag", "🧑🏿‍🚀 astronaut dark", "❤️‍🔥 heart on fire",
            "\uD83D", "x\uDE00y", "😀\uFE0F", "\uFE0F alone", "\u200D alone", "a\u200D😀", "😀\u200D", "😀\u200Dx",
            "☹️ frown", "✏️ pencil", "✌ victory bare", "✌️ victory", "⬛⬜ squares", "⬛\uFE0F", "▶ play", "▶️ play", "⏩ ff",
            "⌚ watch", "⌚\uFE0E text", "#", "*️⃣", "0️⃣1️⃣2️⃣", "🔟 ten",
            "<img alt=\"😀\">", "`code 😀 span`", "```\n😀 block\n```", "a & b 😀 c < d > e \"q\"",
            "𝄞 music clef", "𠀀 cjk ext B", "🀄 mahjong", "🃏 joker", "🅰️ a button", "🈁", "🌍🌎🌏", "🧬 dna", "🪐 ringed", "🫠 melt", "🫶🏻 hands",
            "🏳️‍🌈 rainbow flag", "🏳️‍⚧️ trans flag", "🇦", "🇦🇧🇨", "🧑‍🤝‍🧑 holding", "👩🏽‍❤️‍💋‍👨🏻 kiss",
            "text ⭐⭐ double", "⭐\u200D⭐", "2️⃣ two", "ℹ️ info", "ℹ info", "Ⓜ️ m", "🔴🟢🔵", "🅿️ parking", "‼️ bang", "⁉️ qbang",
            "〰️ wavy", "〽️ part", "㊗️ congrats", "㊙️ secret",
        };
        for (String s : base) l.add(s);
        // sweep of the emoji code point ranges and BMP sets
        int[] bmp = {0x231A,0x231B,0x23E9,0x23F0,0x25FD,0x2614,0x2648,0x2653,0x267F,0x2693,0x26A1,0x26AA,0x26BD,0x26C4,0x26CE,0x26D4,0x26EA,0x26F2,0x26F5,0x26FA,0x26FD,0x2705,0x270A,0x2728,0x274C,0x274E,0x2753,0x2757,0x2795,0x27B0,0x27BF,0x2B1B,0x2B50,0x2B55,
            0xA9,0xAE,0x203C,0x2049,0x2122,0x2139,0x2194,0x21A9,0x2328,0x23CF,0x23ED,0x24C2,0x25AA,0x25B6,0x25FB,0x2600,0x260E,0x2611,0x2618,0x261D,0x2620,0x262F,0x2639,0x2640,0x265F,0x2660,0x2668,0x267B,0x2692,0x2699,0x26A0,0x26B0,0x26C8,0x26F9,0x2702,0x2708,0x270C,0x2712,0x2714,0x2716,0x271D,0x2733,0x2744,0x2747,0x2763,0x2764,0x27A1,0x2934,0x2B05,0x3030,0x303D,0x3297,0x3299};
        for (int cp : bmp) {
            l.add("a" + new String(Character.toChars(cp)) + "b");
            l.add("a" + new String(Character.toChars(cp)) + "\uFE0F" + "b");
        }
        int[] astral = {0x1F000,0x1F004,0x1F0CF,0x1F170,0x1F1E6,0x1F201,0x1F300,0x1F3FB,0x1F3FF,0x1F400,0x1F4A9,0x1F600,0x1F64F,0x1F680,0x1F6FF,0x1F7E0,0x1F900,0x1F9FF,0x1FA70,0x1FAFF,0x1FB00,0x1FBFF,0x1FC00,0x1FFFD,0x1FFFE,0x10000,0x1D11E,0x20000,0x2FFFF,0xE0020,0x1F3FC};
        for (int cp : astral) {
            String s = new String(Character.toChars(cp));
            l.add("x" + s + "y");
            l.add(s + "\uFE0F");
            l.add(s + "\u200D" + s);
            l.add(s + "\u200D\u2642\uFE0F");
        }
        return l;
    }

    static List<String> symbolInputs() {
        List<String> l = new ArrayList<>();
        String[] base = {
            "", "plain", "⌘C copy", "⌘⇧P palette", "⌥⌃⌘", "<kbd>⌘</kbd>", "<img alt=\"⏏\" src=\"x\"> ⏏", "a < b ⌘ c > d ⌘", "<a href=\"⌘\">⌘</a>",
            "↩ ⏎ ⌫ ⌦ ⎋ ⇥ ⇤", "← ↑ → ↓", "⇞ ⇟ ⊞ ⇪ ⌤ ⏏", "unhandled ↔ ↕ ⌨", "x >⌘< y", "<<⌘>>", "⌘>⌘<⌘", "no tag close < ⌘ ⌘", "emoji 😀 ⌘",
        };
        for (String s : base) l.add(s);
        return l;
    }

    // ---- main -------------------------------------------------------------------------
    public static void main(String[] args) throws Exception {
        Path out = Path.of(args[0]);
        Files.createDirectories(out);
        System.setProperty("java.awt.headless", "true");

        // diff
        diffCases();
        StringBuilder sb = new StringBuilder("[\n");
        for (int i = 0; i < DIFFS.size(); i++) {
            String[] c = DIFFS.get(i);
            sb.append("{\"name\":").append(q(c[0])).append(",\"original\":").append(q(c[1])).append(",\"diff\":").append(q(c[2]));
            sb.append(",\"apply\":").append(result(() -> {
                try { return DiffApplier.apply(c[1], c[2]); } catch (DiffApplier.DiffException e) { throw new RuntimeException(e); }
            }));
            sb.append(",\"preview\":");
            try {
                List<DiffApplier.ChangePreview> ps = DiffApplier.previewReplacements(c[2]);
                sb.append("{\"ok\":[");
                for (int j = 0; j < ps.size(); j++) {
                    DiffApplier.ChangePreview p = ps.get(j);
                    if (j > 0) sb.append(',');
                    sb.append("{\"replacement\":").append(q(p.replacement())).append(",\"added\":").append(p.added()).append(",\"removed\":").append(p.removed()).append(",\"lines\":[");
                    for (int k = 0; k < p.lines().size(); k++) {
                        DiffApplier.PreviewLine pl = p.lines().get(k);
                        if (k > 0) sb.append(',');
                        sb.append("{\"kind\":").append(q(pl.kind().name())).append(",\"text\":").append(q(pl.text())).append('}');
                    }
                    sb.append("]}");
                }
                sb.append("]}");
            } catch (Throwable t) {
                sb.append("{\"error\":").append(q(t.getClass().getSimpleName())).append(",\"message\":").append(q(String.valueOf(t.getMessage()))).append('}');
            }
            sb.append('}').append(i + 1 < DIFFS.size() ? ",\n" : "\n");
        }
        sb.append("]\n");
        Files.writeString(out.resolve("diff_cases.json"), sb.toString(), StandardCharsets.UTF_8);

        // emoji
        List<String> em = emojiInputs();
        sb = new StringBuilder("{\"css\":" + q(EmojiReplacer.emojiCss()) + ",\"script\":" + q(EmojiReplacer.emojiFallbackScript()) + ",\"cases\":[\n");
        for (int i = 0; i < em.size(); i++) {
            sb.append("{\"input\":").append(q(em.get(i))).append(",\"output\":").append(q(EmojiReplacer.replaceEmoji(em.get(i)))).append('}');
            sb.append(i + 1 < em.size() ? ",\n" : "\n");
        }
        sb.append("]}\n");
        Files.writeString(out.resolve("emoji_cases.json"), sb.toString(), StandardCharsets.UTF_8);

        // symbols: dump glyph outlines (as resolved on THIS machine) + the Java SVG, plus whole-string cases
        Method resolveFont = SymbolReplacer.class.getDeclaredMethod("resolveFont", int.class);
        resolveFont.setAccessible(true);
        Method buildSvg = SymbolReplacer.class.getDeclaredMethod("buildSvg", int.class);
        buildSvg.setAccessible(true);
        java.lang.reflect.Field cpf = SymbolReplacer.class.getDeclaredField("SYMBOL_CODE_POINTS");
        cpf.setAccessible(true);
        int[] cps = (int[]) cpf.get(null);
        java.awt.font.FontRenderContext frc = new java.awt.font.FontRenderContext(null, true, true);
        sb = new StringBuilder("{\"css\":" + q(SymbolReplacer.symbolCss()) + ",\"glyphs\":[\n");
        boolean first = true;
        for (int cp : cps) {
            Font f = (Font) resolveFont.invoke(null, cp);
            String svg = (String) buildSvg.invoke(null, cp);
            if (f == null) continue;
            GlyphVector gv = f.createGlyphVector(frc, new String(Character.toChars(cp)));
            Shape o = gv.getOutline();
            if (!first) sb.append(",\n");
            first = false;
            sb.append("{\"cp\":").append(cp).append(",\"emSize\":").append(f.getSize2D()).append(",\"svg\":").append(svg == null ? "null" : q(svg)).append(",\"segments\":[");
            PathIterator it = o.getPathIterator(null);
            double[] c = new double[6];
            boolean fs = true;
            while (!it.isDone()) {
                int t = it.currentSegment(c);
                if (!fs) sb.append(',');
                fs = false;
                int n = t == PathIterator.SEG_MOVETO || t == PathIterator.SEG_LINETO ? 2 : t == PathIterator.SEG_QUADTO ? 4 : t == PathIterator.SEG_CUBICTO ? 6 : 0;
                sb.append("[").append(t);
                for (int k = 0; k < n; k++) sb.append(',').append(c[k]);
                sb.append(']');
                it.next();
            }
            sb.append("]}");
        }
        sb.append("\n],\"cases\":[\n");
        List<String> sy = symbolInputs();
        for (int i = 0; i < sy.size(); i++) {
            sb.append("{\"input\":").append(q(sy.get(i))).append(",\"output\":").append(q(SymbolReplacer.replaceSymbols(sy.get(i)))).append('}');
            sb.append(i + 1 < sy.size() ? ",\n" : "\n");
        }
        sb.append("]}\n");
        Files.writeString(out.resolve("symbol_cases.json"), sb.toString(), StandardCharsets.UTF_8);
        System.out.println("diff=" + DIFFS.size() + " emoji=" + em.size() + " symbols=" + sy.size());
    }
}
