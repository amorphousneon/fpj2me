package javax.bluetooth;
public interface ServiceRecord { int NOAUTHENTICATE_NOENCRYPT = 0, AUTHENTICATE_NOENCRYPT = 1, AUTHENTICATE_ENCRYPT = 2; DataElement getAttributeValue(int id); RemoteDevice getHostDevice(); String getConnectionURL(int req, boolean master); boolean setAttributeValue(int id, DataElement v); }
