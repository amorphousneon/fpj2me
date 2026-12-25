package com.nokia.mid.ui;
public abstract class FullCanvas extends javax.microedition.lcdui.Canvas {
    public static final int KEY_UP = -1, KEY_DOWN = -2, KEY_LEFT = -3, KEY_RIGHT = -4, KEY_SOFTKEY1 = -6, KEY_SOFTKEY2 = -7, KEY_SOFTKEY3 = -5, KEY_SEND = -10, KEY_END = -11, KEY_STAR = 42, KEY_POUND = 35;
    protected FullCanvas() { setFullScreenMode(true); }
}
