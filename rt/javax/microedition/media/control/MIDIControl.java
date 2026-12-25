package javax.microedition.media.control;
public interface MIDIControl extends javax.microedition.media.Control { void shortMidiEvent(int t, int d1, int d2); int[] getBankList(boolean c); int getChannelVolume(int ch); void setChannelVolume(int ch, int v); void setProgram(int ch, int b, int p); int longMidiEvent(byte[] d, int o, int l); }
