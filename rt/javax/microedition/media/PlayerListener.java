package javax.microedition.media;
public interface PlayerListener {
    String STARTED = "started", STOPPED = "stopped", END_OF_MEDIA = "endOfMedia", CLOSED = "closed", ERROR = "error", DEVICE_UNAVAILABLE = "deviceUnavailable", DEVICE_AVAILABLE = "deviceAvailable", VOLUME_CHANGED = "volumeChanged", STOPPED_AT_TIME = "stoppedAtTime", DURATION_UPDATED = "durationUpdated", SIZE_CHANGED = "sizeChanged", RECORD_STARTED = "recordStarted", RECORD_STOPPED = "recordStopped", RECORD_ERROR = "recordError", BUFFERING_STARTED = "bufferingStarted", BUFFERING_STOPPED = "bufferingStopped";
    void playerUpdate(Player p, String event, Object data);
}
