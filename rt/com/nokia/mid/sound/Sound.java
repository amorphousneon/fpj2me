package com.nokia.mid.sound;
/** Silent stand-in: keeps games that use Nokia's Sound API running. */
public class Sound {
    public static final int FORMAT_TONE = 1, FORMAT_WAV = 5, SOUND_PLAYING = 0, SOUND_STOPPED = 1, SOUND_UNINITIALIZED = 3;
    private static final int[] FORMATS = new int[] { FORMAT_TONE };
    private int state = SOUND_STOPPED; private int gain = 127; private SoundListener l;
    public Sound(byte[] data, int type) {}
    public Sound(int freq, long duration) {}
    public static int getConcurrentSoundCount(int type) { return 1; }
    public static int[] getSupportedFormats() { return FORMATS; }
    public int getGain() { return gain; }
    public int getState() { return state; }
    public void init(byte[] data, int type) {}
    public void init(int freq, long duration) {}
    public void play(int loop) { state = SOUND_STOPPED; }
    public void release() {}
    public void resume() {}
    public void setGain(int g) { gain = g; }
    public void setSoundListener(SoundListener s) { l = s; }
    public void stop() { state = SOUND_STOPPED; }
}
