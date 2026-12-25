package javax.microedition.lcdui;
public class TextBox extends Screen {
    private String text; private int max, cons; int last = -1, lastTap; long lastTime;
    public TextBox(String title, String text, int max, int cons) { this.title = title; this.text = text == null ? "" : text; this.max = max; this.cons = cons; }
    public String getString() { return text; } public void setString(String s) { text = s == null ? "" : s; repaintMe(); }
    public int getChars(char[] d) { text.getChars(0, text.length(), d, 0); return text.length(); }
    public void setChars(char[] d, int off, int len) { text = new String(d, off, len); repaintMe(); }
    public void insert(String s, int p) { text = text.substring(0, p) + s + text.substring(p); } public void delete(int o, int l) { text = text.substring(0, o) + text.substring(o + l); }
    public int getMaxSize() { return max; } public int setMaxSize(int m) { max = m; return m; } public int size() { return text.length(); }
    public int getCaretPosition() { return text.length(); } public void setConstraints(int c) { cons = c; } public int getConstraints() { return cons; }
    private static final String[] MAP = { " 0", ".,'?!\"-()@/:_1", "abc2", "def3", "ghi4", "jkl5", "mno6", "pqrs7", "tuv8", "wxyz9" };
    void keyEvent(int code, boolean down) {
        if (softKey(code, down)) return;
        if (!down) return;
        if (code == -8 || code == -3) { if (text.length() > 0) text = text.substring(0, text.length() - 1); last = -1; }
        else if (code >= 48 && code <= 57 && (cons & 0xffff) != 2) {
            int d = code - 48; long now = System.currentTimeMillis();
            String set = MAP[d];
            if (last == d && now - lastTime < 1000 && text.length() > 0) { lastTap = (lastTap + 1) % set.length(); text = text.substring(0, text.length() - 1) + set.charAt(lastTap); }
            else if (text.length() < max) { lastTap = 0; text = text + set.charAt(0); }
            last = d; lastTime = now;
        } else if (code >= 48 && code <= 57 && text.length() < max) { text = text + (char) code; }
        repaintMe();
    }
    void paintTo(Image buf) {
        Graphics g = buf.getGraphics(); drawFrame(g, title); g.setColor(0);
        TextWrap.draw(g, F, text + "_", 4, F.getHeight() + 8, Gfx.lcdW() - 8, Gfx.lcdH() - 3 * F.getHeight());
    }
}
