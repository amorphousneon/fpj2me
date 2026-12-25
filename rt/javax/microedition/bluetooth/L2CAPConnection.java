package javax.bluetooth;
public interface L2CAPConnection extends javax.microedition.io.Connection { int DEFAULT_MTU = 672, MINIMUM_MTU = 48; int getTransmitMTU() throws java.io.IOException; int getReceiveMTU() throws java.io.IOException; void send(byte[] d) throws java.io.IOException; int receive(byte[] d) throws java.io.IOException; boolean ready() throws java.io.IOException; }
