package org.mechcommander.redux;

import android.content.Context;
import java.io.IOException;

/** Keep app errors as resource IDs until displayed, including across a language change. */
final class UiFailure extends IOException {
    private final int messageId;

    UiFailure(int messageId) {
        this(messageId, null);
    }

    UiFailure(int messageId, Throwable cause) {
        super(cause);
        this.messageId = messageId;
    }

    static String describe(Context context, Throwable error) {
        if (error instanceof UiFailure) {
            return context.getString(((UiFailure) error).messageId);
        }
        String detail = error.getMessage();
        return detail == null ? error.toString() : detail;
    }
}
