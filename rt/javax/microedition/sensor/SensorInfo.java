package javax.microedition.sensor;
public interface SensorInfo {
    String CONTEXT_TYPE_AMBIENT = "ambient", CONTEXT_TYPE_DEVICE = "device", CONTEXT_TYPE_USER = "user", CONTEXT_TYPE_VEHICLE = "vehicle";
    int CONN_EMBEDDED = 1, CONN_REMOTE = 2, CONN_SHORT_RANGE_WIRELESS = 4, CONN_WIRED = 8;
    ChannelInfo[] getChannelInfos();
    int getConnectionType();
    String getContextType();
    String getDescription();
    int getMaxBufferSize();
    String getModel();
    Object getProperty(String name);
    String[] getPropertyNames();
    String getQuantity();
    String getUrl();
    boolean isAvailabilityPushSupported();
    boolean isAvailable();
    boolean isConditionPushSupported();
}
