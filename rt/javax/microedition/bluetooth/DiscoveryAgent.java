package javax.bluetooth;
public class DiscoveryAgent { public static final int NOT_DISCOVERABLE = 0, GIAC = 0x9E8B33, LIAC = 0x9E8B00, CACHED = 0, PREKNOWN = 1;
    DiscoveryAgent() {} public boolean startInquiry(int a, DiscoveryListener l) throws BluetoothStateException { throw new BluetoothStateException("no bluetooth"); } public boolean cancelInquiry(DiscoveryListener l) { return false; }
    public int searchServices(int[] a, UUID[] u, RemoteDevice d, DiscoveryListener l) throws BluetoothStateException { throw new BluetoothStateException("no bluetooth"); } public boolean cancelServiceSearch(int t) { return false; }
    public RemoteDevice[] retrieveDevices(int o) { return null; } public String selectService(UUID u, int s, boolean m) throws BluetoothStateException { throw new BluetoothStateException("no bluetooth"); } }
