package javax.microedition.io;
public interface HttpConnection extends ContentConnection {
    String GET = "GET", POST = "POST", HEAD = "HEAD"; int HTTP_OK = 200;
    String getURL(); String getProtocol(); String getHost(); String getFile(); int getPort(); String getRequestMethod(); void setRequestMethod(String m) throws java.io.IOException;
    void setRequestProperty(String k, String v) throws java.io.IOException; String getRequestProperty(String k); int getResponseCode() throws java.io.IOException; String getResponseMessage() throws java.io.IOException; String getHeaderField(String n) throws java.io.IOException;
}
