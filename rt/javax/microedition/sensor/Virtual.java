package javax.microedition.sensor;
import java.io.IOException;
import javax.microedition.io.Connection;

/** The one virtual sensor: a 3-axis accelerometer ("acceleration", context "user") that always reads zero. */
public final class Virtual implements SensorInfo, SensorConnection, Runnable {
    static final String URL = "sensor:acceleration;contextType=user;model=fpj2me;location=virtual";
    private static final String[] NAMES = { "axis_x", "axis_y", "axis_z" };
    private static Virtual inst;
    private final Chan[] ch = new Chan[3];
    private DataListener listener; private Thread thread; private int state = STATE_OPENED;

    private static final class Chan implements ChannelInfo {
        final String name; Chan(String n) { name = n; }
        public int getAccuracy() { return 0; }
        public int getDataType() { return TYPE_INT; }
        public int getScale() { return 0; }
        public String getName() { return name; }
        public Unit getUnit() { return Unit.getUnit("m/s2"); }
        public MeasurementRange[] getMeasurementRanges() { return new MeasurementRange[] { new MeasurementRange(-20, 20, 1) }; }
    }
    private static final class Val implements Data {
        final ChannelInfo ci; Val(ChannelInfo c) { ci = c; }
        public ChannelInfo getChannelInfo() { return ci; }
        public int[] getIntValues() { return new int[1]; }
        public double[] getDoubleValues() { throw new IllegalStateException(); }
        public Object[] getObjectValues() { throw new IllegalStateException(); }
        public long getTimestamp(int i) { return System.currentTimeMillis(); }
        public float getUncertainty(int i) { return Float.NaN; }
        public boolean isValid(int i) { return true; }
    }
    private Virtual() { for (int i = 0; i < 3; i++) ch[i] = new Chan(NAMES[i]); }
    private static synchronized Virtual get() { if (inst == null) inst = new Virtual(); return inst; }

    public static SensorInfo[] find(String quantity, String contextType) {
        if ((quantity == null || quantity.equals("acceleration")) && (contextType == null || contextType.equals("user")))
            return new SensorInfo[] { get() };
        return new SensorInfo[0];
    }
    public static SensorInfo[] findUrl(String url) { return url.startsWith("sensor:acceleration") ? new SensorInfo[] { get() } : new SensorInfo[0]; }
    public static Connection open(String url) { return url.startsWith("sensor:acceleration") ? get() : null; }

    /* SensorInfo */
    public ChannelInfo[] getChannelInfos() { return (ChannelInfo[]) ch.clone(); }
    public int getConnectionType() { return CONN_EMBEDDED; }
    public String getContextType() { return CONTEXT_TYPE_USER; }
    public String getDescription() { return "Virtual accelerometer"; }
    public int getMaxBufferSize() { return 1; }
    public String getModel() { return "fpj2me"; }
    public Object getProperty(String name) { return null; }
    public String[] getPropertyNames() { return new String[0]; }
    public String getQuantity() { return "acceleration"; }
    public String getUrl() { return URL; }
    public boolean isAvailabilityPushSupported() { return false; }
    public boolean isAvailable() { return true; }
    public boolean isConditionPushSupported() { return false; }

    /* SensorConnection */
    public SensorInfo getSensorInfo() { return this; }
    public int getState() { return state; }
    private Data[] sample() { return new Data[] { new Val(ch[0]), new Val(ch[1]), new Val(ch[2]) }; }
    public Data[] getData(int bufferSize) throws IOException { if (state == STATE_CLOSED) throw new IOException(); return sample(); }
    public Data[] getData(int bufferSize, long period, boolean ts, boolean unc, boolean valid) throws IOException { return getData(bufferSize); }
    public int[] getErrorCodes() { return new int[0]; }
    public String getErrorText(int code) { return null; }
    public void removeCondition(ChannelInfo c, Condition k) {}
    public void setCondition(ChannelInfo c, Condition k, ConditionListener l) {}
    public Condition[] getConditions(ChannelInfo c) { return new Condition[0]; }
    public synchronized void setDataListener(DataListener l, int bufferSize) {
        if (l == null) throw new NullPointerException();
        listener = l; state = STATE_LISTENING;
        if (thread == null) { thread = new Thread(this); thread.start(); }
    }
    public void setDataListener(DataListener l, int bufferSize, long period, boolean ts, boolean unc, boolean valid) { setDataListener(l, bufferSize); }
    public synchronized void removeDataListener() { listener = null; if (state == STATE_LISTENING) state = STATE_OPENED; }
    public synchronized void close() { listener = null; state = STATE_CLOSED; }
    public void run() {
        for (;;) {
            DataListener l; synchronized (this) { l = listener; }
            if (l != null) { try { l.dataReceived(this, sample(), false); } catch (Throwable t) {} }
            try { Thread.sleep(100); } catch (InterruptedException e) {}
        }
    }
}
