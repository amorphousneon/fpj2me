package javax.microedition.sensor;
/** The phone has no sensors. One virtual accelerometer is offered (always reads zero) because some games refuse to run without one. */
public class SensorManager {
    private SensorManager() {}
    public static SensorInfo[] findSensors(String quantity, String contextType) {
        if (quantity == null && contextType != null) throw new NullPointerException();
        return Virtual.find(quantity, contextType);
    }
    public static SensorInfo[] findSensors(String url) {
        if (url == null) throw new NullPointerException();
        return Virtual.findUrl(url);
    }
    public static void addSensorListener(SensorListener listener, SensorInfo info) { if (listener == null || info == null) throw new NullPointerException(); }
    public static void addSensorListener(SensorListener listener, String quantity) { if (listener == null || quantity == null) throw new NullPointerException(); }
    public static void removeSensorListener(SensorListener listener) { if (listener == null) throw new NullPointerException(); }
}
