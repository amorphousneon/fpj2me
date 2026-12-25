package javax.microedition.media.control;
public interface VideoControl extends javax.microedition.media.Control { int USE_DIRECT_VIDEO = 1; Object initDisplayMode(int m, Object a); void setDisplaySize(int w, int h); void setDisplayLocation(int x, int y); void setVisible(boolean v); byte[] getSnapshot(String t); int getDisplayWidth(); int getDisplayHeight(); }
