package javax.microedition.lcdui;
public class TextField extends Item {
    public static final int ANY = 0, EMAILADDR = 1, NUMERIC = 2, PHONENUMBER = 3, URL = 4, DECIMAL = 5, PASSWORD = 0x10000, UNEDITABLE = 0x20000, SENSITIVE = 0x40000, NON_PREDICTIVE = 0x80000, INITIAL_CAPS_WORD = 0x100000, INITIAL_CAPS_SENTENCE = 0x200000;
    private String text; private int max, cons;
    public TextField(String label, String text, int max, int constraints) { super(label); this.text = text == null ? "" : text; this.max = max; cons = constraints; }
    public String getString() { return text; } public void setString(String s) { text = s == null ? "" : s; }
    public int getChars(char[] d) { text.getChars(0, text.length(), d, 0); return text.length(); }
    public void setChars(char[] d, int off, int len) { text = new String(d, off, len); }
    public void insert(String s, int pos) { text = text.substring(0, pos) + s + text.substring(pos); }
    public void delete(int off, int len) { text = text.substring(0, off) + text.substring(off + len); }
    public int getMaxSize() { return max; } public int setMaxSize(int m) { max = m; return m; }
    public int size() { return text.length(); } public int getCaretPosition() { return text.length(); }
    public void setConstraints(int c) { cons = c; } public int getConstraints() { return cons; }
    private static final String[] MAP = { " 0", ".,'?!\"-()@/:_1", "abc2", "def3", "ghi4", "jkl5", "mno6", "pqrs7", "tuv8", "wxyz9" };
    private int last = -1, lastTap; private long lastTime;
    /** Typing: digits multi-tap (plain digits for numeric fields), -8/-3 delete. Returns true if the text changed. */
    boolean key(int code) {
        if ((cons & UNEDITABLE) != 0) return false;
        String old = text; int kind = cons & 0xffff;
        if (code == -8 || code == -3) { if (text.length() > 0) text = text.substring(0, text.length() - 1); last = -1; }
        else if (code >= 48 && code <= 57) {
            if (kind == NUMERIC || kind == PHONENUMBER || kind == DECIMAL) { if (text.length() < max) text = text + (char) code; last = -1; }
            else {
                int d = code - 48; long now = System.currentTimeMillis(); String set = MAP[d];
                if (last == d && now - lastTime < 1000 && text.length() > 0) { lastTap = (lastTap + 1) % set.length(); text = text.substring(0, text.length() - 1) + set.charAt(lastTap); }
                else if (text.length() < max) { lastTap = 0; text = text + set.charAt(0); }
                last = d; lastTime = now;
            }
        } else if ((code == 42 || code == 35) && kind != NUMERIC && text.length() < max) { text = text + (char) code; last = -1; }
        return !text.equals(old);
    }
    int height(Graphics g, int w) { return (label != null ? Screen.F.getHeight() : 0) + Screen.F.getHeight() + 4; }
    void paintItem(Graphics g, int y, int w, boolean sel) {
        g.setColor(0); if (label != null) { g.drawString(label, 2, y, Graphics.TOP | Graphics.LEFT); y += Screen.F.getHeight(); }
        g.drawRect(2, y, w - 6, Screen.F.getHeight() + 2); String shown = text; if ((cons & PASSWORD) != 0) { StringBuffer b = new StringBuffer(); for (int i = 0; i < text.length(); i++) b.append('*'); shown = b.toString(); }
        if (sel && (cons & UNEDITABLE) == 0) shown = shown + "_";
        g.drawString(shown, 4, y + 1, Graphics.TOP | Graphics.LEFT);
    }
}
