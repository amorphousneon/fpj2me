package javax.microedition.sensor;
import java.io.IOException;
import javax.microedition.io.Connection;
public interface SensorConnection extends Connection {
    int STATE_OPENED = 1, STATE_LISTENING = 2, STATE_CLOSED = 4;
    ChannelInfo[] getChannelInfos();
    Data[] getData(int bufferSize) throws IOException;
    Data[] getData(int bufferSize, long bufferingPeriod, boolean isTimestampIncluded, boolean isUncertaintyIncluded, boolean isValidityIncluded) throws IOException;
    int[] getErrorCodes();
    String getErrorText(int errorCode);
    SensorInfo getSensorInfo();
    int getState();
    void removeCondition(ChannelInfo channelInfo, Condition condition);
    void removeDataListener();
    void setCondition(ChannelInfo channelInfo, Condition condition, ConditionListener listener);
    Condition[] getConditions(ChannelInfo channelInfo);
    void setDataListener(DataListener listener, int bufferSize);
    void setDataListener(DataListener listener, int bufferSize, long bufferingPeriod, boolean isTimestampIncluded, boolean isUncertaintyIncluded, boolean isValidityIncluded);
}
