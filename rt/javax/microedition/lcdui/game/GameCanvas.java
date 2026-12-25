package javax.microedition.lcdui.game;
import javax.microedition.lcdui.*;
public abstract class GameCanvas extends Canvas {
    public static final int UP_PRESSED = 1 << 1, DOWN_PRESSED = 1 << 6, LEFT_PRESSED = 1 << 2, RIGHT_PRESSED = 1 << 5, FIRE_PRESSED = 1 << 8, GAME_A_PRESSED = 1 << 9, GAME_B_PRESSED = 1 << 10, GAME_C_PRESSED = 1 << 11, GAME_D_PRESSED = 1 << 12;
    private Image buf; private Graphics bg; private boolean suppress; private int down, latched;
    private final Object keyLock = new Object();
    protected GameCanvas(boolean suppressKeyEvents) { suppress = suppressKeyEvents; buf = Image.createImage(Display.fpScreenW(), Display.fpScreenH()); bg = buf.getGraphics(); }
    protected Graphics getGraphics() { return bg; }
    public void flushGraphics() { flushGraphics(0, 0, getWidth(), getHeight()); }
    public void flushGraphics(int x, int y, int w, int h) { if (isShown()) Display.fpPresent(buf); }
    public int getKeyStates() { synchronized (keyLock) { int r = down | latched; latched = 0; return r; } }
    public void paint(Graphics g) { g.drawImage(buf, 0, 0, Graphics.TOP | Graphics.LEFT); }
    public void fpTrackKey(int code, boolean d) {
        int a = getGameAction0(code); if (a == 0) return;
        int bit = 1 << a;
        synchronized (keyLock) { if (d) { down |= bit; latched |= bit; } else down &= ~bit; }
    }
    private int getGameAction0(int k) { try { return getGameAction(k); } catch (IllegalArgumentException e) { return 0; } }
    public boolean fpSuppressKeys() { return suppress; }
}
