package javax.microedition.lcdui;
public final class Font {
    public static final int FACE_SYSTEM = 0, FACE_MONOSPACE = 32, FACE_PROPORTIONAL = 64;
    public static final int STYLE_PLAIN = 0, STYLE_BOLD = 1, STYLE_ITALIC = 2, STYLE_UNDERLINED = 4;
    public static final int SIZE_SMALL = 8, SIZE_MEDIUM = 0, SIZE_LARGE = 16;
    public static final int FONT_STATIC_TEXT = 0, FONT_INPUT_TEXT = 1;
    private static Font[] cache = new Font[3 * 8 * 3];
    final int face, style, size, idx;
    private Font(int f, int st, int sz) { face = f; style = st; size = sz; idx = ((st & 1) != 0 ? 3 : 0) + (sz == 8 ? 0 : sz == 16 ? 2 : 1); }
    public static Font getFont(int face, int style, int size) {
        if (face != FACE_SYSTEM && face != FACE_MONOSPACE && face != FACE_PROPORTIONAL) throw new IllegalArgumentException();
        if ((style & ~(STYLE_BOLD | STYLE_ITALIC | STYLE_UNDERLINED)) != 0) throw new IllegalArgumentException();
        if (size != 0 && size != 8 && size != 16) throw new IllegalArgumentException();
        int k = ((face >> 5) * 8 + (style & 7)) * 3 + (size == 8 ? 0 : size == 16 ? 2 : 1);
        if (cache[k] == null) cache[k] = new Font(face, style, size);
        return cache[k];
    }
    public static Font getFont(int spec) { return getDefaultFont(); }
    public static Font getDefaultFont() { return getFont(0, 0, 0); }
    public int getStyle() { return style; }
    public int getSize() { return size; }
    public int getFace() { return face; }
    public boolean isPlain() { return style == 0; }
    public boolean isBold() { return (style & 1) != 0; }
    public boolean isItalic() { return (style & 2) != 0; }
    public boolean isUnderlined() { return (style & 4) != 0; }
    public int getHeight() { return Gfx.fontInfo(idx, 0) + 1; }
    public int getBaselinePosition() { return Gfx.fontInfo(idx, 1); }
    public int charWidth(char c) { return Gfx.charWidth(idx, c); }
    public int charsWidth(char[] c, int off, int len) {
        if (off < 0 || len < 0 || len > c.length - off) throw new ArrayIndexOutOfBoundsException();
        int w = 0; for (int i = 0; i < len; i++) w += Gfx.charWidth(idx, c[off + i]); return w;
    }
    public int stringWidth(String s) { return Gfx.stringWidth(idx, s, 0, s.length()); }
    public int substringWidth(String s, int off, int len) {
        if (off < 0 || len < 0 || len > s.length() - off) throw new StringIndexOutOfBoundsException();
        return Gfx.stringWidth(idx, s, off, len);
    }
}
