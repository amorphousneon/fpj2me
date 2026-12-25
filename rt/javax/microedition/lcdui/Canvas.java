package javax.microedition.lcdui;
public abstract class Canvas extends Displayable {
    public static final int UP = 1, LEFT = 2, RIGHT = 5, DOWN = 6, FIRE = 8, GAME_A = 9, GAME_B = 10, GAME_C = 11, GAME_D = 12;
    public static final int KEY_NUM0 = 48, KEY_NUM1 = 49, KEY_NUM2 = 50, KEY_NUM3 = 51, KEY_NUM4 = 52, KEY_NUM5 = 53, KEY_NUM6 = 54, KEY_NUM7 = 55, KEY_NUM8 = 56, KEY_NUM9 = 57, KEY_STAR = 42, KEY_POUND = 35;
    Image screen; Graphics sg; boolean fullScreen; boolean wasShown;
    protected Canvas() {}
    public boolean isDoubleBuffered() { return true; }
    public boolean hasPointerEvents() { return false; }
    public boolean hasPointerMotionEvents() { return false; }
    public boolean hasRepeatEvents() { return true; }
    public void setFullScreenMode(boolean m) { fullScreen = m; }
    public int getKeyCode(int a) {
        switch (a) { case UP: return -1; case DOWN: return -2; case LEFT: return -3; case RIGHT: return -4; case FIRE: return -5;
            case GAME_A: return 49; case GAME_B: return 51; case GAME_C: return 55; case GAME_D: return 57; }
        throw new IllegalArgumentException();
    }
    public int getGameAction(int k) {
        switch (k) { case -1: case 50: return UP; case -2: case 56: return DOWN; case -3: case 52: return LEFT; case -4: case 54: return RIGHT;
            case -5: case 53: return FIRE; case 49: return GAME_A; case 51: return GAME_B; case 55: return GAME_C; case 57: return GAME_D; }
        if (k >= 48 && k <= 57 || k == 42 || k == 35 || k < 0) return 0;
        throw new IllegalArgumentException();
    }
    public String getKeyName(int k) {
        if (k >= 48 && k <= 57) return "NUM" + (k - 48);
        switch (k) { case 42: return "STAR"; case 35: return "POUND"; case -1: return "UP"; case -2: return "DOWN"; case -3: return "LEFT"; case -4: return "RIGHT"; case -5: return "SELECT"; case -6: return "SOFT1"; case -7: return "SOFT2"; }
        return "KEY" + k;
    }
    protected abstract void paint(Graphics g);
    public final void repaint() { repaintMe(); }
    public final void repaint(int x, int y, int w, int h) { repaintMe(); }
    public final void serviceRepaints() { if (display != null && display.current == this) display.paintNow(); }
    protected void showNotify() {}
    protected void hideNotify() {}
    protected void sizeChanged(int w, int h) {}
    protected void keyPressed(int k) {}
    protected void keyRepeated(int k) {}
    protected void keyReleased(int k) {}
    protected void pointerPressed(int x, int y) {}
    protected void pointerReleased(int x, int y) {}
    protected void pointerDragged(int x, int y) {}
    void shown() { wasShown = true; showNotify(); }
    void hidden() { wasShown = false; hideNotify(); }
    public void fpTrackKey(int code, boolean down) {}
    public boolean fpSuppressKeys() { return false; }
    void keyEvent(int code, boolean down) {
        Gfx.logKey(getClass().getName(), code, down ? 1 : 0, fullScreen ? 1 : 0, commands.size());
        fpTrackKey(code, down);
        if ((code == -6 || code == -7) && !fullScreen && commands.size() > 0) {
            int i = code == -6 ? 0 : 1;
            if (i < commands.size()) {
                if (down) fire((Command) commands.elementAt(i));
                return;
            }
        }
        if (fpSuppressKeys()) return;
        if (down) keyPressed(code); else keyReleased(code);
    }
    void paintTo(Image buf) {
        if (sg == null || sg.pix != buf.pix) sg = buf.getGraphics();
        sg.reset();
        paint(sg);
    }
}
